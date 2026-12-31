# O simulador de STM32 do PiscaLab

O **STM32F103C8**, o chip da placa Blue Pill, roda num simulador escrito para este
projeto, em `src/stm32`. Ele fica dentro do próprio app: não baixa nada e não abre
outro programa. Foi feito a partir dos manuais (o do ARMv7-M, o do Cortex-M3, o
RM0008 e o datasheet do chip), sem copiar nem traduzir código de outro simulador.

## Usar o seu programa

| Você programa em | Faça | Arquivo |
|---|---|---|
| STM32CubeIDE | projeto para o **STM32F103C8**, compilar | `Debug/<projeto>.elf` |
| IDE do Arduino (pacote "STM32 MCU based boards") | placa "Generic STM32F1 series", modelo "BluePill F103C8", e **Rascunho → Exportar binário compilado** | `.bin` ou `.hex` |
| arm-none-eabi-gcc, PlatformIO, Keil | compilar para o endereço 0x08000000 | `.elf`, `.hex` ou `.bin` |

Clique na placa e escolha o arquivo em **Propriedades**. Se o app recusar, ele diz
por quê: programa de outro chip, grande demais, ou feito para trabalhar com um
bootloader (nesse caso, compile de novo sem bootloader).

Sem nenhuma dessas ferramentas, `tools/stm32/compilar.sh` compila um `.c` feito com
a HAL. É como os exemplos foram feitos.

## O que é simulado

| Parte | O que faz |
|---|---|
| Processador | todas as instruções do Cortex-M3, interrupções com prioridade, SysTick, HardFault |
| Relógio (RCC) | HSI, cristal de 8 MHz, PLL, divisores: o tempo segue o que o programa escolher, até 72 MHz |
| Pinos | todos os modos, pull-up e pull-down, dreno aberto, AFIO (trocar a função de lugar), EXTI |
| Timers 1 a 4 | contar, PWM, saídas complementares com tempo morto, captura, encoder, pulso único, um timer comandando outro |
| ADC 1 e 2 | sequência de canais, contínuo, disparo por timer, DMA, temperatura (fixa em 25 °C) e referência interna |
| Serial 1 a 3 | todas as velocidades; os bits saem no pino TX. O log mostra as três juntas |
| I²C 1 e 2 | mestre, por espera, interrupção ou DMA; conversa com os displays do circuito |
| SPI 1 e 2 | mestre, com clock e dados nos pinos |
| DMA 1 | os 7 canais |
| Flash | o programa pode apagar e gravar; as páginas depois do programa ficam guardadas de um **Rodar** para o outro |
| RTC, backup, IWDG, WWDG, CRC | sim |
| Dormir, STOP e STANDBY | sim |

## O que ainda não faz

- **USB e CAN**: o programa roda, mas nada chega do outro lado. No Arduino, use a
  serial nos pinos PA9 e PA10, e não a serial pela USB.
- SPI e I²C como escravo, e I²C com endereço de 10 bits.
- O pino RX não lê forma de onda: os bytes chegam prontos.
- O que o programa grava por cima dele mesmo (atualização) some ao parar.
- O pino BOOT0 está sempre em 0 e o VBAT não alimenta nada.
- A flash não tem o atraso de leitura do chip real: um laço que conta instruções
  para esperar pode terminar antes. `HAL_Delay`, `delay` e os timers estão certos.
- Outros STM32. O G474RE usa um Cortex-M4F, com periféricos diferentes: o
  processador foi escrito pensando nele, mas falta fazer.

## Detalhes do chip real que o simulador respeita

- Periférico **sem clock ligado** no RCC não obedece e lê zero.
- **PA13, PA14, PA15, PB3 e PB4** começam presos ao gravador (SWD e JTAG). Para usar
  PA15, PB3 e PB4 o programa tem de desligar o JTAG, como a HAL faz com
  `__HAL_AFIO_REMAP_SWJ_NOJTAG()`.
- PC13 acende o LED da placa em **0**.
- PA0 a PA7, PB0, PB1, PB5 e PC13 a PC15 só aguentam 3,3 V. Os outros aceitam 5 V.
  O app avisa quando um pino recebe tensão demais.
- Se o programa cair num HardFault e ficar preso lá, o app diz que o
  microcontrolador parou.

## Como funciona

1. **Ler o programa.** O arquivo vira uma cópia da memória flash. Cada instrução é
   decodificada uma vez só.
2. **Rodar.** O processador executa uma instrução por vez e soma os ciclos que ela
   gasta. Os ciclos divididos pela frequência do momento dão o tempo.
3. **Periféricos por hora marcada.** Um timer calcula em que ciclo vai acontecer
   alguma coisa e só é chamado nesse instante.
4. **Pular esperas.** Um laço que só espera (`HAL_Delay`, `WFI`, "aguarde a flag")
   não muda nada até o próximo acontecimento, então o simulador pula direto para lá.
   Por isso a maioria dos programas gasta muito menos que o tempo real.
5. **Pinos.** Cada mudança é avisada na hora, com o instante exato, e a
   co-simulação ([co-simulacao.md](co-simulacao.md)) leva ao circuito.

## Como foi conferido

- **Processador:** 60 mil instruções sorteadas rodam aqui e no QEMU, e cada uma tem
  de deixar os mesmos registradores e flags. Foram quatro sorteios, sem nenhuma
  diferença. Para repetir: `tools/stm32/comparar-qemu.sh [semente]`. O QEMU entra só
  aí, como programa de fora.
- **Periféricos:** `test_stm32` roda programas feitos com a HAL e com o FreeRTOS
  (fontes em `tests/stm32`) e confere os números com as fórmulas do manual.
- **Arduino:** um programa com `Serial`, `Wire`, `SPI`, `Servo`, `tone`, `pulseIn`,
  `analogRead` e `attachInterrupt`, compilado com o pacote STM32 2.12.0, foi rodado
  à mão. Ele não está no repositório.
- Não foi comparado com uma placa real.

## Onde está no código

- `src/stm32`: `Cpu` e `Exceptions` (processador), `Machine` (memória, pinos,
  relógio), `Gpio`, `Timers`, `Serial`, `I2c`, `Analog`, `Dma`, `System`. Sem Qt.
- `src/stm32/src/ChipData.cpp`: o que muda de um chip para outro (memórias,
  periféricos, pinos e funções).
- `src/mcu/.../Stm32Backend.h`: liga o chip ao app. O que ele tem em comum com o AVR
  (média do PWM, I²C, serial) está em `PortBackend`.
- `src/core/src/BoxPart.cpp`: o desenho e os limites elétricos do chip e da placa.

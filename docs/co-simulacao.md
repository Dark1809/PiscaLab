# Co-simulação: microcontrolador (simavr) + circuito (ngspice)

> O ESP32 usa o mesmo mecanismo, com o QEMU no lugar do simavr. As
> diferenças estão em [esp32-qemu.md](esp32-qemu.md).

Fase 8. O ATmega328P roda o programa do usuário (`.hex` ou `.elf`) no
**simavr**, e o circuito em volta roda no **ngspice**. Os dois andam juntos,
em passos fixos de tempo, trocando informação nos pinos.

## Núcleos que o app oferece (conferido, não suposto)

A libsimavr 1.6 (Ubuntu 24.04) tem 46 núcleos AVR, todos de chips da
Microchip. O app oferece estes, cada um com o desenho do encapsulamento e o
mapa de pinos da página "Pin Configurations" do datasheet:

| Chip | Encapsulamento | Clock | Pinos de I/O | ADC | Exemplo pisca |
|---|---|---|---|---|---|
| ATmega328P, ATmega328, ATmega168P, ATmega88P | PDIP-28 | 16 MHz | PB0–PB5, PC0–PC5, PD0–PD7 | PC0–PC5 = ADC0–5 | PB5 (pino 19) |
| ATmega8 | PDIP-28 | 16 MHz | igual ao 328P | PC0–PC5 | PB5 (pino 19) |
| ATmega16, ATmega32, ATmega644P, ATmega1284P | PDIP-40 | 16 MHz | PA, PB, PC, PD (32) | PA0–PA7 = ADC0–7 | PB0 (pino 1) |
| ATmega2560 | TQFP-100 | 16 MHz | PA–PL (86) | PF0–7 = ADC0–7, PK0–7 = ADC8–15 | PB7 (pino 26) |
| ATtiny85 | PDIP-8 | 8 MHz | PB0–PB4 | PB2, PB4, PB3 = ADC1–3 | PB0 (pino 5) |
| ATtiny84 | PDIP-14 | 8 MHz | PA0–PA7, PB0–PB2 | PA0–PA7 = ADC0–7 | PB2 (pino 5) |
| ATtiny2313 | PDIP-20 | 8 MHz | PA0–PA1, PB0–PB7, PD0–PD6 | não tem | PB0 (pino 12) |

O ATmega328 roda no mesmo código do 328P (`sim_mega328.c`, assinatura
diferente). **Não existe** `atmega328pb`: pedir esse nome falha. O
`test_phase8` carrega o exemplo de cada chip no simavr e faz cada um piscar
um LED no circuito, a cada build. Nos ATtiny, os pinos de cristal e o AREF
são pinos de I/O comuns (oscilador interno, o uso normal); o RESET fica como
reset. O ATtiny85 e o ATtiny84 não têm UART, então não há serial. PIC não
entra: o simavr só simula AVR.

## O passo de sincronização (Δt)

Padrão: **50 µs** (parâmetro "Passo de sincronização" do microcontrolador,
de 1 µs a 1 ms). A cada passo, em t = k·Δt:

1. **Lê o circuito.** As tensões do último ponto aceito pelo ngspice em
   t ≤ k·Δt: alimentação (VCC − GND), RESET, AREF e cada pino de entrada.
   - Entrada digital: nível 1 acima de 0,6·VCC, 0 abaixo de 0,3·VCC; no
     meio, fica como estava (entrada Schmitt, como no datasheet).
   - Quando o programa liga o **pull-up** de um pino, o circuito só o recebe no
     passo seguinte. Até lá a tensão lida ainda é a de antes (0 V num botão
     aberto) e é ignorada: o pino vale 1, como o simavr já supõe. A primeira
     tensão válida só acerta o nível, sem pedir interrupção (PCINT ou INT). Sem
     isso, ligar o pull-up parecia um botão apertado.
   - Os pinos de ADC do chip (tabela acima) vão também para o ADC, em milivolts.
   - VCC abaixo de 1,8 V ou RESET abaixo de 0,3·VCC: o chip fica parado em
     reset (todos os pinos viram entrada). Quando volta, recomeça do zero.
2. **Roda o chip** de k·Δt até (k+1)·Δt (16 MHz × 50 µs = 800 ciclos). A
   contagem de ciclos é exata, sem acumular erro.
3. **Aplica as saídas** no passo seguinte, com uma rampa de Δt/10 para o
   ngspice não ver um degrau. A mudança acontece no mesmo ponto do
   passo em que o programa (ou o timer) mexeu no pino, então toda borda
   chega exatamente Δt atrasada e a **largura dos pulsos** fica certa muito
   abaixo de Δt (um servo depende disso). Se o pino mudou mais de uma vez no
   passo (PWM rápido), o circuito recebe a média.

Consequência: uma saída chega no circuito no máximo **Δt** depois da
instrução que a mudou, e uma entrada chega no programa no máximo **Δt**
depois de mudar no circuito. Com 50 µs isso serve para LEDs, botões, PWM
do Arduino (490 Hz e 980 Hz) e leituras do ADC. Para sinais mais rápidos,
diminua o passo (fica mais lento).

O ngspice **nunca passa por cima** de um instante de sincronização em que
um pino muda: o app controla o tamanho do passo dele (callback
`GetSyncData`) e o obriga a parar exatamente no começo e no fim da rampa.
Onde nada muda, ele pode dar passos maiores (até 20·Δt).

## Como um pino vira circuito

Cada pino de E/S ligado no circuito vira duas "chaves" feitas com fontes
comportamentais do SPICE, uma para VCC e outra para GND:

```
VU1_PB5F u1_pb5f 0 dc 0 external        * nível alvo f (1 = VCC, 0 = GND)
VU1_PB5G u1_pb5g 0 dc 1e-9 external     * condutância g (S)
BU1_PB5H <vcc> <pino> I=V(u1_pb5f)*V(u1_pb5g)*(V(<vcc>)-V(<pino>))
BU1_PB5L <pino> <gnd> I=(1-V(u1_pb5f))*V(u1_pb5g)*(V(<pino>)-V(<gnd>))
```

| Estado do pino no programa | f | g |
|---|---|---|
| saída em 1 | 1 | 1/25 Ω (o driver do AVR tem ~25 Ω) |
| saída em 0 | 0 | 1/25 Ω |
| entrada com pull-up | 1 | 1/35 kΩ |
| entrada | 0 | 1 nS (praticamente aberto) |

As fontes `external` são uma função da libngspice: a cada passo o ngspice
pergunta o valor ao app (callback `GetVSRCData`). A corrente da saída sai do
pino VCC do chip, então um chip sem alimentação não acende nada, como na
bancada. O chip consome uns 5 mA (1 kΩ entre VCC e GND).

Pinos **sem nada ligado** não entram na netlist (um 328P com 20 pinos soltos
deixava o ngspice umas 6 vezes mais lento). Um pino com ponta de prova conta
como ligado. AREF, AVCC e RESET podem ficar soltos sem aviso; VCC e GND
avisam.

## Botão, chave e potenciômetro com o chip rodando

No modo interativo, clicar numa chave ou botão, ou girar um potenciômetro,
**não reinicia** a simulação (o programa continua de onde estava). Essas
peças também viram fontes `external` (`vlive_s1`, por exemplo) e o valor
novo entra no próximo instante de sincronização, com a mesma rampa. Chave
lógica e chave comutadora ainda reiniciam a simulação.

## Modo interativo e modo SPICE

- **Interativo:** roda em tempo real (nunca mais rápido que o relógio) até
  **Parar** ou até 60 s de simulação. Os LEDs do circuito e o LED L da placa
  acendem e apagam ao vivo (umas 25 vezes por segundo).
- **SPICE:** roda o tempo total escolhido o mais rápido possível e depois
  mostra as curvas, como qualquer transitório. O que o programa mandou pela
  serial aparece no log ("Serial de U1").

## O que ainda não faz (melhorias conhecidas)

- A serial (UART) não aparece no pino TX como forma de onda: o simavr entrega
  os bytes, e o app mostra no log. O I²C chega aos
  displays ([displays.md](displays.md)), sem forma de onda; o SPI é só
  registradores.
- Não há monitor serial interativo ainda (digitar para o chip enquanto roda).
- Chave lógica e chave comutadora reiniciam a simulação quando mudam com o
  chip rodando.
- O modo interativo guarda as formas de onda até 60 s de simulação. Sem ponta de
  prova o passo do ngspice sobe para o de sincronização; com ponta de prova, só
  o bastante para 60 s caberem em `kMaxStored` (30 milhões de valores).
- Circuito só digital (sem chip e sem fonte que oscila) sincroniza a cada 10 ms.

## Onde está no código

- `src/core/.../BoxPart.h`: a peça em caixa (chip, placa ou `.subckt`), as
  linhas da netlist dos pinos, as verificações (`checkBox`).
- `src/sim-analog/.../McuCoSim.h`: o passo de sincronização, o histórico dos
  pinos por intervalo, as rampas.
- `src/sim-analog/.../NgspiceEngine.h`: a interface `CoSimulation` e os
  callbacks da libngspice (`ngSpice_Init_Sync`).
- `src/mcu/.../SimavrBackend.h`: o simavr (carrega `.hex`/`.elf`, pinos,
  entradas, ADC, alimentação).
- Testes: `tests/test_phase8.cpp` (núcleo) e os casos `[phase8]` de
  `tests/test_editor.cpp` (tela).

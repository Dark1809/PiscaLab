# O simulador de AVR do PiscaLab

O ATmega328P e os outros AVR rodam num simulador escrito para este projeto, em
`src/avr`. Foi feito a partir do
"AVR Instruction Set Manual" e dos datasheets, sem copiar nem traduzir código de
outro simulador.

## Como funciona

1. **Ler o programa.** O `.hex` ou `.elf` vira uma cópia da memória flash. Cada
   instrução é decodificada uma vez só, antes de rodar.
2. **Rodar.** O processador executa uma instrução por vez e soma os ciclos de
   clock que ela gasta no chip real. O tempo da simulação é essa contagem.
3. **Periféricos por hora marcada.** Um timer não é atualizado a cada ciclo. Ele
   calcula em que ciclo vai acontecer alguma coisa (estouro, comparação, troca
   do pino) e só é chamado nesse instante. Por isso é rápido.
4. **Interrupções.** Quando uma flag e a sua permissão estão ligadas, o chip
   termina a instrução, guarda o endereço de volta e pula para a rotina. Se
   houver duas, vai primeiro a de número menor, como no chip.
5. **Pinos.** Cada mudança de um pino é avisada na hora, com o ciclo exato. O
   resto do app (circuito, displays) recebe isso pelo `McuBackend`.

## O que é simulado

| Parte | O que faz |
|---|---|
| Processador | todas as instruções, com as flags e os ciclos do manual |
| Portas | DDR, PORT, PIN, pull-up, PUD; escrever 1 em PIN inverte a saída (menos nos ATmega8/16/32, que não têm isso) |
| Timers | todos os modos de 8 e 16 bits, prescaler, captura, clock externo, cristal de 32 kHz, Timer1 do ATtiny85 com PLL e saída invertida |
| Interrupções | INT (borda e nível), PCINT e as de cada periférico |
| Serial (USART) | todas as velocidades e formatos; os bits saem no pino TX e entram pelo RX (FE, DOR, UPE, nono bit e modo de vários chips) |
| SPI | mestre, com clock e dados nos pinos, e escravo; o que o escravo responde não aparece como onda no MISO |
| I²C (TWI) | mestre e escravo, com os códigos de estado do datasheet; o escravo pode segurar o clock |
| USI (ATtiny) | registrador de deslocamento e contador |
| ADC | referências, tempo de conversão, disparo por timer, entradas diferenciais (menos no ATtiny84), 1,1 V interno |
| Comparador analógico | inclusive captura do Timer1 |
| EEPROM | 3,4 ms por escrita; fica guardada no reset e de um **Rodar** para o outro |
| Watchdog e modos de dormir | reset, interrupção, acordar |
| Clock | oscilador interno, cristal e sinal externo, escolhidos pelo fuse baixo; divisor CKDIV8 e registrador CLKPR |

## O que ainda não faz

- Gravar a flash pelo próprio programa (bootloader) e PRR.
- Clock: o ajuste fino do oscilador interno (OSCCAL), a saída CKOUT, o tempo de
  partida (SUT) e o oscilador com resistor e capacitor dos ATmega8/16/32.
- SPI: um mestre feito por programa ("software SPI") com um escravo de verdade.
- I²C: dois mestres que começam no mesmo instante (disputa do fio), e o USI do
  ATtiny como escravo.
- A USART no modo síncrono não recebe pelo fio.
- Os valores iniciais de EEPROM de um `.elf` só valem enquanto o programa não
  gravou nada. Depois vale o que está guardado (**Apagar dados** volta ao início).
- ICR1 aceita ser escrito antes de escolher o modo do timer. O datasheet manda
  escolher o modo antes; faça assim no chip real.

## De onde vem o clock

O fuse baixo (`lfuse`) escolhe a fonte, como no capítulo "System Clock and Clock
Options" de cada datasheet. A tabela por chip está em `src/core/src/AvrClock.cpp`.

| Fonte | ATmega88P a 1284P e 2560 | ATmega8, 16 e 32 | ATtiny85 | ATtiny84 | ATtiny2313 |
|---|---|---|---|---|---|
| Interno | 8 MHz, 128 kHz | 1, 2, 4 e 8 MHz | 8 MHz, PLL de 16 MHz, 1,6 MHz, 128 kHz | 8 MHz, 128 kHz | 8 MHz, 4 MHz, 128 kHz |
| Cristal | 0,4 a 16 MHz, e "full swing" até 20 MHz (16 no 2560) | 0,4 a 16 MHz | 0,4 a 20 MHz | 0,4 a 20 MHz | 0,4 a 20 MHz |
| Cristal de 32,768 kHz | sim | sim | sim | sim | não |
| Sinal em XTAL1 | sim | sim | sim | sim | sim |
| Divisor (CKDIV8 e CLKPR) | sim | não | sim | sim | sim |
| De fábrica | 1 MHz (8 ÷ 8) | 1 MHz | 1 MHz (8 ÷ 8) | 1 MHz (8 ÷ 8) | 1 MHz (8 ÷ 8) |

- `CLKPR` só aceita o divisor na sequência do datasheet: `CLKPCE` sozinho e, em até
  quatro ciclos, o valor. É o que `clock_prescale_set()` da avr-libc faz.
- Quando o clock muda no meio, o tempo do circuito não muda. O que tem relógio
  próprio (watchdog, escrita da EEPROM, cristal de 32 kHz do Timer2, PLL) segue igual.
- A peça Cristal é opcional. Sem ela (ou sem sinal em XTAL1), o chip roda no campo
  Clock, levado para dentro da faixa que os fuses escolhem.
- Nos ATmega8/16/32, cristal acima de 8 MHz pede também o fuse `CKOPT`, que fica no
  fuse alto e não é conferido aqui.
- Os fuses escritos no código (`FUSES = {...}` da avr-libc) vêm no `.elf`, no endereço
  0x820000. O `.hex` normal não os leva.
- A frequência é exata. O oscilador interno real erra até 10% (de fábrica), e por
  isso a serial pode falhar nele.

## Um chip é uma lista de dados

O código não tem um caso para cada chip. `ChipData` diz o tamanho das memórias,
o endereço de cada registrador, o número de cada interrupção e o pino de cada
função (`OC1A` = `PB1`). Cada periférico olha essa lista e aparece se o chip o
tiver. É a base para, mais tarde, o usuário descrever o próprio AVR.

- Os endereços ficam em `src/avr/src/ChipRegisters.inc`, gerado por
  `tools/avr/gerar-registradores.py` a partir dos cabeçalhos da avr-libc (só
  nomes e números; licença BSD, ver `THIRD_PARTY.md`).
- Os pinos ficam em `src/avr/src/ChipData.cpp`, tirados dos datasheets.

**Para acrescentar um AVR parecido com os atuais:** o nome no script, os pinos em
`ChipData.cpp`, o desenho em `BoxPart.cpp` e a pasta na biblioteca básica.

## Como foi conferido

- `test_avr`: somas e subtrações com todos os pares de bytes, tempo das
  instruções, frequência e largura do PWM em cada modo, serial, SPI, I²C, ADC,
  EEPROM e watchdog. Os valores esperados vêm das fórmulas do datasheet.
- `test_phase8`, `test_displays` e `test_editor`: os 13 chips no circuito, os
  displays e a tela.

## Onde está no código

- `src/avr`: `Machine` (memória, pinos, interrupções), `Cpu` (instruções),
  `Timers`, `PinInterrupts`, `Serial`, `Analog`, `System`. Sem Qt e sem saber do
  resto do app.
- `src/mcu/.../AvrBackend.h`: liga o chip ao `McuBackend` (média do PWM, I²C por
  software, displays). `Firmware.h`: lê `.hex` e `.elf`.

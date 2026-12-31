# Co-simulação: microcontrolador (AVR) + circuito (ngspice)

> O STM32 usa o mesmo mecanismo, com `src/stm32` no lugar de `src/avr` ([stm32.md](stm32.md)).
>
> O ESP32 usa o mesmo mecanismo, com o QEMU no lugar do nosso simulador de AVR. As
> diferenças estão em [esp32-qemu.md](esp32-qemu.md).

Fase 8. O ATmega328P roda o programa do usuário (`.hex` ou `.elf`) no
simulador de AVR do PiscaLab ([avr.md](avr.md)), e o circuito em volta roda no
**ngspice**. Os dois andam juntos, em passos fixos de tempo, trocando informação
nos pinos.

## Núcleos que o app oferece (conferido, não suposto)

O simulador conhece estes 13 chips da Microchip, cada um com o desenho do encapsulamento e o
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

O ATmega328 é igual ao 328P, com outra assinatura. O ATmega328PB tem outros
periféricos e **não existe** no app: pedir esse nome falha. O
`test_phase8` carrega o exemplo de cada chip e faz cada um piscar
um LED no circuito, a cada build. Nos ATtiny, os pinos de cristal e o AREF
são pinos de I/O comuns (oscilador interno, o uso normal); o RESET fica como
reset. O ATtiny85 e o ATtiny84 não têm UART, então não há serial. PIC não
entra: o simulador é só de AVR.

## O passo de sincronização (Δt)

Padrão: **50 µs** (parâmetro "Passo de sincronização" do microcontrolador,
de 1 µs a 1 ms). A cada passo, em t = k·Δt:

1. **Lê o circuito.** As tensões do último ponto aceito pelo ngspice em
   t ≤ k·Δt: alimentação (VCC − GND), RESET, AREF e cada pino de entrada.
   - Entrada digital: nível 1 acima de 0,6·VCC, 0 abaixo de 0,3·VCC; no
     meio, fica como estava (entrada Schmitt, como no datasheet).
   - Quando o programa liga o **pull-up** de um pino, o circuito só o recebe no
     passo seguinte. Até lá a tensão lida ainda é a de antes (0 V num botão
     aberto) e é ignorada: o pino vale 1, como o simulador já supõe. A primeira
     tensão válida só acerta o nível, sem pedir interrupção (PCINT ou INT). Sem
     isso, ligar o pull-up parecia um botão apertado.
   - Os pinos de ADC do chip (tabela acima) vão também para o ADC.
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

**Entradas no meio do passo.** Quando o app calcula o passo de k·Δt até
(k+1)·Δt do chip, o ngspice já resolveu quase todo esse trecho. Se um pino de
entrada cruza o nível 1 ou 0 num desses pontos, o chip roda o passo em pedaços
e recebe a mudança no instante em que ela aconteceu. O que muda depois do
último ponto resolvido entra no começo do passo seguinte.

Consequência: uma saída chega no circuito **Δt** depois da instrução que a
mudou, e uma entrada chega no programa no máximo **Δt** depois de mudar no
circuito. Com 50 µs isso serve para LEDs, botões, PWM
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
  **Parar**. Para os gráficos ficam só os últimos 60 s. Os LEDs do circuito e o LED L da placa
  acendem e apagam ao vivo (umas 25 vezes por segundo).
- **SPICE:** roda o tempo total escolhido o mais rápido possível e depois
  mostra as curvas, como qualquer transitório. O que o programa mandou pela
  serial aparece no Monitor serial e no log ("Serial de U1").

## Simulação sem hora para acabar

O ngspice guarda todos os pontos de uma análise até o fim dela e não tem como
esquecer os antigos. Por isso, no modo interativo:

- `CoSimulation::window()` diz quantos segundos guardar: 60 com
  microcontrolador, 3600 no circuito só digital, 0 (tudo) no modo SPICE.
- Com janela, a netlist ganha `.save none`: o ngspice guarda só o ponto atual. Os
  pontos vão para `NgspiceEngine::Recorder`, em blocos de 1024. Quando um bloco
  novo começa, os que ficaram fora da janela são reaproveitados. Se um clock
  rápido faz pontos demais, vale o limite de `kMaxValues` (290 MB) e o trecho
  guardado fica menor.
- O ngspice não sai mais desse modo depois da primeira vez (é uma variável
  estática dele, da versão 36 à 45). Daí em diante todas as análises do programa
  passam pelo `Recorder`, com janela 0.
- Os nós de lógica têm uma lista própria no ngspice. `esave none` faz ele
  guardar só a última mudança, e o app lê as novas a cada ponto aceito.
- O ngspice 36 (Mint 21, Ubuntu 22.04) não tem `esave`, e a memória cresce
  quando há portas lógicas junto. Só nesse caso a simulação ainda termina sozinha,
  depois de 36 milhões de valores (`NgspiceEngine::full`).
- O texto da serial que vai para o log também guarda só o fim (de 1 a 2 MB por
  chip).
- O ngspice precisa de um tempo final: são 24 horas de simulação.

Se o computador se atrasa mais de meio segundo, a simulação segue daquele ponto
em vez de correr para alcançar o relógio.

Medido: 24 horas simuladas de um contador, com a memória parada em 101 MB, e
110 s de um ATmega328P com duas portas lógicas, parada em 264 MB. Os testes estão
em `tests/test_window.cpp`; `test_editor "[long]"` passa de um minuto na janela
de verdade.

## Monitor serial com o chip rodando

`McuCoSim::sendSerial` guarda o que a pessoa digitou, e o texto entra no chip no
próximo passo de sincronização em que ele estiver rodando (sem energia ou em
RESET, espera). Na volta, `setSerialCallback` entrega o que o programa escreveu
umas 25 vezes por segundo, em pedaços. Cada pedaço acaba no passo que terminou
uma linha, e por isso o gráfico sabe a hora de cada valor, em tempo de simulação.

## Fios entre dois chips

Cada chip anda um passo (Δt) à frente do circuito, e um pino rápido chega ao
ngspice só como média. Isso não serve para uma conversa, então os pinos de dois
chips no mesmo nó (ou com um resistor de até 22 kΩ entre eles, e com o mesmo
GND) trocam as bordas direto:

- `connectLinks` monta a lista no começo.
- Os chips ligados rodam juntos (`runLinked`), em fatias de 2 µs (`kSlice`). Uma
  borda chega ao outro com atraso de uma fatia, igual para os dois lados.
- O QEMU do ESP32 roda um passo de 50 µs de uma vez (`wholeSteps`). Por isso, no
  fio de um ESP32, as bordas chegam um passo depois, todas com a mesma distância
  entre si: os bits ficam certos, e só a resposta demora 50 µs a mais.
- Enquanto o fio se mexe, e por mais três passos, o pino ligado ignora a tensão
  do circuito, que está atrasada. Parado o fio, volta a valer a tensão. Por isso
  um botão no mesmo fio continua funcionando.
- Um nível alto de um chip em tensão menor só passa se alcançar o limite de
  entrada do outro.

O **I²C** entre dois AVR vai por outro caminho, porque ali os dois lados puxam os
mesmos fios. O simulador passa bytes prontos do TWI de um para o TWI do outro
(`TwiBus` e `TwiSlave` em `src/avr/.../Machine.h`), no tempo que eles levariam no
fio. O escravo que demora segura o mestre, como no chip. Sem pull-up nos dois
fios ninguém responde. Os módulos de I²C ([modulos.md](modulos.md)) respondem do
mesmo jeito, por `mcu::I2cResponder`.

No **SPI** a resposta volta nas mesmas bordas de clock, então nem os 2 µs de
atraso servem. O mestre entrega o byte inteiro (`SpiBus` e `SpiSlave`): no começo
do byte o simulador roda o escravo até aquele instante (`McuCoSim::meet`) e pega o
que ele tem para mandar, e no fim entrega o que chegou. O SS é lido no pino do
mestre, na hora. Modo ou ordem dos bits diferentes nos dois lados estragam os
bytes, e um clock acima de um quarto do escravo não chega, como no chip. O cartão
SD responde do mesmo jeito, por `mcu::SpiResponder`.

O **ESP32** é mestre nos dois: o QEMU para no meio do passo, pergunta ao app e
espera (`QemuBackend::answerI2c` e `answerSpi`). O app leva o AVR até aquele
instante e devolve a resposta. As mensagens estão em
[esp32-qemu.md](esp32-qemu.md).

Não há limite de chips. Medido no computador de desenvolvimento, sem a tela: um
ATmega328P a 16 MHz usa 25 % do tempo real, quatro ligados entre si usam 98 % e
oito levam 1,7 s para cada segundo simulado.

Os testes estão em `tests/test_wires.cpp`, `tests/test_bus.cpp` e
`tests/test_card.cpp`; os do ESP32, em `tests/test_esp32_buses.cpp`.

## O que ainda não faz (melhorias conhecidas)

- A serial sai no pino TX como forma de onda e também no log. O RX do AVR
  e o do ESP32 leem o fio (veja "Fios entre dois chips"); o do STM32, não. O I²C chega aos
  displays ([displays.md](displays.md)), sem forma de onda no hardware TWI.
- O Monitor serial entrega o texto direto na serial do chip, na velocidade que o
  programa escolheu. Por isso não há velocidade para escolher, e uma errada não
  vira letras trocadas como na placa de verdade.
- Chave lógica e chave comutadora reiniciam a simulação quando mudam com o
  chip rodando.
- O modo interativo guarda só o fim das formas de onda (veja "Simulação sem hora
  para acabar"). Sem ponta de prova o passo do ngspice sobe para o de
  sincronização; com ponta de prova, só o bastante para 60 s caberem em
  `NgspiceEngine::kMaxValues` (36 milhões de valores).
- Circuito só digital (sem chip e sem fonte que oscila) sincroniza a cada 10 ms.

## Onde está no código

- `src/core/.../BoxPart.h`: a peça em caixa (chip, placa ou `.subckt`), as
  linhas da netlist dos pinos, as verificações (`checkBox`).
- `src/sim-analog/.../McuCoSim.h`: o passo de sincronização, o histórico dos
  pinos por intervalo, as rampas.
- `src/sim-analog/.../NgspiceEngine.h`: a interface `CoSimulation` e os
  callbacks da libngspice (`ngSpice_Init_Sync`).
- `src/mcu/.../AvrBackend.h` e `src/avr`: o simulador de AVR (carrega `.hex`/`.elf`, pinos,
  entradas, ADC, alimentação).
- Testes: `tests/test_phase8.cpp` (núcleo) e os casos `[phase8]` de
  `tests/test_editor.cpp` (tela).

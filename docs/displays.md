# Displays

Como cada display funciona no PiscaLab, o que ele aceita e o que ainda falta.
O passo a passo de uso está no [guia das fases](guia-das-fases.md), seção
"Displays".

## As peças

Todas ficam na **Biblioteca → Displays**. São genéricas: foram feitas a partir
de como esse tipo de display funciona, sem arquivo nem desenho de fabricante.

| Peça | Fios | Propriedades |
|---|---|---|
| Display de 7 segmentos (1 dígito) | a, b, c, d, e, f, g, dp e o comum | comum no catodo ou no anodo, cor |
| Display de 7 segmentos (4 dígitos) | os mesmos segmentos e D1 a D4 | comum no catodo ou no anodo, cor |
| LCD de texto 16x2 e 20x4 | VSS, VDD, V0, RS, RW, E, D0 a D7, A, K | cor da tela |
| LCD de texto 16x2 e 20x4 com I²C | GND, VCC, SDA, SCL | endereço 0x27 ou 0x3F, cor da tela |
| Display OLED 128x64 I²C | GND, VCC, SCL, SDA | endereço 0x3C ou 0x3D, cor da tela |

## 7 segmentos

Cada segmento é um LED de verdade no circuito do ngspice, então ele precisa de
resistor como na bancada. O brilho no desenho vem da corrente do LED.

No de 4 dígitos, os segmentos são compartilhados e o programa acende um dígito
por vez. O app faz a média da corrente em cerca de 40 ms, como o olho faz, e
por isso os quatro dígitos aparecem acesos juntos. Se o programa trocar de
dígito devagar demais, a tela pisca, como no real.

## LCD de texto

- Entende os comandos do controlador HD44780: limpar, posicionar, cursor,
  rolar, 8 letras criadas pelo programa, com 4 ou 8 fios de dados.
- O app olha o fio **E**. A cada descida dele, lê RS, RW e D0 a D7.

| Pino | O que faz |
|---|---|
| VSS, VDD | alimentação; sem ela a tela fica apagada |
| V0 | contraste: perto do GND o texto aparece, perto de VDD ele some |
| RS | 0 = comando, 1 = letra |
| RW | 0 = escrever, 1 = ler. Solto ele fica em 1, e o LCD não escreve nada |
| E | o pulso que manda o LCD pegar (ou mostrar) os dados |
| D0 a D3 | só com 8 fios de dados. Com 4 fios ficam soltos, e isso é normal |
| D4 a D7 | dados, com 4 ou 8 fios |
| A, K | LED de fundo |

**Ler o LCD:** com RW e E em 1, é o LCD que põe os níveis em D0 a D7 (com 4
fios, em D4 a D7, metade de cada vez). Com RS em 0 ele mostra em D7 se está
ocupado e nos outros a posição do cursor; com RS em 1, a letra guardada ali. O
tempo de ocupado é o do chip real: 37 µs por comando e 1,52 ms para limpar. A
diferença para o real: um comando que chega cedo demais ainda é aceito.

**Sem chip:** chaves e botões nos pinos também comandam o LCD, no modo
interativo.


### Com I²C

Atrás do LCD há um adaptador que recebe um byte e o põe em 8 fios:

| Bit | 0 | 1 | 2 | 3 | 4 a 7 |
|---|---|---|---|---|---|
| Vai para | RS | RW | E | luz de fundo | D4 a D7 |

É a ligação mais comum, a mesma que a biblioteca LiquidCrystal_I2C espera. O
contraste já vem ajustado.

## OLED

Tem uma memória de 128 x 64 pontos, um bit por ponto, e entende os comandos do
SSD1306: ligar e desligar, janela de escrita, contraste, inverter, espelhar e
rolar a linha inicial. Funciona de 3,3 V a 5 V.

## Bibliotecas do Arduino testadas

| Biblioteca | ATmega328P | ESP32, C3 e S3 |
|---|---|---|
| LiquidCrystal | sim | sim |
| LiquidCrystal_I2C | sim | sim |
| Adafruit_SSD1306 | sim | sim |
| U8g2 | sim | não testada |

## Como o sinal chega ao display

O circuito anda em passos de 50 µs, mas um LCD ou um I²C troca de nível muito
mais rápido que isso. Por isso esses sinais têm um caminho próprio:

1. Ao começar, o app vê quais pinos do chip estão no mesmo fio que os pinos do
   display.
2. O simulador do chip anota cada mudança desses pinos (LCD), ou cada byte e
   endereço (I²C), na ordem em que aconteceu.
3. O app entrega essas anotações ao display na ordem em que aconteceram.
4. Quando o programa lê o LCD, o simulador do chip para naquela instrução,
   pergunta os níveis ao display e só então continua.
5. A alimentação, o contraste, a luz de fundo e os 7 segmentos continuam vindo
   das tensões do ngspice.

O endereço faz parte do teste: um display só responde no endereço dele. Se o
programa chama outro, ele recebe "ninguém respondeu", como na bancada.

## Avisos

Nenhum aviso impede de simular.

| O que está errado | O que o app diz |
|---|---|
| Sem alimentação | onde ligar VCC e GND |
| RW do LCD em 1 ou solto | ligar o RW no GND, ou no chip se o programa o usa |
| V0 solto ou alto demais | como ligar o potenciômetro do contraste |
| Alimentado, mas o programa não o ligou | conferir os pinos e o `begin` |
| Endereço diferente | qual o programa procura e qual é o do display |
| SDA e SCL trocados | inverter os dois |
| Simulador do ESP32 antigo | rodar `make esp32` de novo |

## Limites

- **SPI:** displays SPI, incluindo as telas TFT coloridas, ainda não existem.
- **O fio tem de ser direto.** Se houver um resistor em série entre o chip e
  SDA, SCL ou os pinos do LCD, o display não recebe os dados. Resistor de
  pull-up (do fio para o VCC) pode.
- **Osciloscópio:** os bits do I²C e do LCD não aparecem na forma de onda.
- **ESP32:** só o I²C do próprio chip (`Wire`). O I²C feito por programa
  ("software I²C") funciona só nos AVR.
- **ESP32 com display de 5 V:** o pino do ESP32 é de 3,3 V, e o app avisa se
  receber mais. Alimente o display pelo 3V3 ou use um conversor de nível.
- **Passo da simulação:** no modo interativo, com um display e sem nenhuma
  ponta de prova, o passo sobe para 50 µs, para o relógio não atrasar. Com
  ponta de prova vale o número de amostras escolhido, e um display de 4
  dígitos pode andar mais devagar que o relógio.
- **Ler um LCD pelo adaptador I²C** dá sempre "pronto", não a letra guardada.

## Onde está no código

- `src/core/.../Displays.h`: as peças, os pinos, o circuito de cada uma.
- `src/displays`: o que cada display faz com o que recebe (`CharLcd`,
  `OledPanel`, `Display`) e as letras (`Font5x8`).
- `src/mcu/.../McuBackend.h`: `watchPins`, `setI2cDevices` e o que o chip mandou.
- `src/sim-analog/.../McuCoSim.h`: liga os displays aos chips.
- `tools/qemu-esp32/simcircuito.patch`: o I²C dos ESP32 no QEMU.
- `tests/test_displays.cpp`: os testes.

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
| Display OLED 128x64 SPI | GND, VCC, D0, D1, RES, DC, CS | cor da tela |
| Display colorido TFT 240x320 (ILI9341) | VCC, GND, CS, RST, DC, MOSI, SCK, LED, MISO | nenhuma |
| Display colorido TFT 128x160 (ST7735) | LED, SCK, SDA, A0, RST, CS, GND, VCC | nenhuma |
| Display colorido IPS 240x240 (ST7789) | GND, VCC, SCL, SDA, RES, DC, BLK | nenhuma |
| Matriz de LED 8x8 e 32x8 (MAX7219) | VCC, GND, DIN, CS, CLK | cor dos LEDs |

## 7 segmentos

Cada segmento é um LED de verdade no circuito do ngspice, então ele precisa de
resistor como na bancada. O brilho no desenho vem da corrente do LED.

O nome da peça (DS1) e o tipo (catodo ou anodo comum) ficam escritos dentro do
corpo do display, também com ele girado. Cada segmento traz a própria letra (a até
g, e dp no ponto), igual à do pino que o acende, aceso ou apagado.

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

## Peças em SPI

O SPI manda um bit de cada vez por um fio de dados, e outro fio (o clock) diz
quando pegar cada um. É bem mais rápido que o I²C, e por isso as telas
coloridas usam SPI. Não há endereço: quem escolhe o display é o fio **CS**.

Cada fabricante de módulo escreve um nome diferente no mesmo pino:

| Nomes no módulo | O que é | ATmega328P | ESP32 | ESP32-S3 | ESP32-C3 | Blue Pill |
|---|---|---|---|---|---|---|
| SCK, SCL, CLK, D0 | clock | PB5 (D13) | 18 | 12 | 4 | PA5 |
| MOSI, SDA, DIN, D1 | dados | PB3 (D11) | 23 | 11 | 6 | PA7 |
| CS | 0 = é com este display | qualquer | 5 ou outro | 10 ou outro | 7 ou outro | PA4 ou outro |
| DC, A0 | 0 = comando, 1 = desenho | qualquer | qualquer | qualquer | qualquer | qualquer |
| RST, RES | 0 = reinicia | qualquer | qualquer | qualquer | qualquer | qualquer |
| LED, BLK | luz de fundo | alimentação, ou um pino com PWM | | | | |

Os pinos dos ESP32 são os que o Arduino usa por padrão. O programa pode trocar.

### Telas coloridas

- Têm memória própria: cada ponto tem 16 bits (5 de vermelho, 6 de verde e 5 de
  azul) ou 18 bits. O programa escolhe uma janela e manda os pontos dela.
- Entendem os comandos usados pelas bibliotecas: acordar, dormir, ligar, janela,
  desenhar, formato da cor, girar e espelhar, inverter e rolar.
- **Antes de o programa ligar a tela**, a de TFT fica branca e a de IPS fica
  preta, com a luz acesa. Se o programa liga a tela sem desenhar nada, aparecem
  pontos coloridos ao acaso: é o que sobra na memória, como na bancada.
- **Os sinais são de 3,3 V.** Num ATmega328P em 5 V o app avisa e continua
  funcionando; no módulo de verdade o display pode queimar. Use o chip em 3,3 V
  a 8 MHz, ou dois resistores em cada fio (1 kΩ do chip até o display e 2 kΩ
  do display até o GND).
- **A luz:** o pino LED precisa de tensão. Sem ela a tela fica apagada, mesmo
  com o desenho certo. O BLK do IPS pode ficar solto: a luz fica acesa. Nos dois,
  um pino com PWM controla o brilho.
- O IPS 240x240 desta biblioteca não tem CS, como o módulo mais comum. Ele fica
  sozinho no SPI, e nas bibliotecas prontas se usa CS = -1 e o modo 3.

### Matriz de LED com MAX7219

- Cada MAX7219 guarda 8 linhas de 8 LEDs e recebe 16 bits por vez: o número da
  linha e os LEDs dela. O desenho muda quando o CS sobe.
- Na de 32x8 os quatro ficam em fila, e os primeiros bits vão parar no módulo da
  esquerda. Na biblioteca MD_MAX72XX, use `FC16_HW` e 4 módulos.
- Entende brilho (0 a 15), teste, desligar, número de linhas e a tabela de
  algarismos.

## Bibliotecas do Arduino testadas

| Biblioteca | ATmega328P | ESP32, C3 e S3 |
|---|---|---|
| LiquidCrystal | sim | sim |
| LiquidCrystal_I2C | sim | sim |
| Adafruit_SSD1306 | sim | sim |
| U8g2 | sim | não testada |
| Adafruit_ILI9341 e Adafruit_ST7735 | não testadas | ESP32 |
| MD_MAX72XX | não testada | ESP32 |
| `spi_master` do ESP-IDF, com DMA | não existe | sim |

## Como o sinal chega ao display

O circuito anda em passos de 50 µs, mas um LCD ou um I²C troca de nível muito
mais rápido que isso. Por isso esses sinais têm um caminho próprio:

1. Ao começar, o app vê quais pinos do chip estão no mesmo fio que os pinos do
   display.
2. O simulador do chip anota cada mudança desses pinos (LCD e SPI), ou cada byte
   e endereço (I²C), na ordem em que aconteceu. Nos ESP32, o SPI chega em blocos
   de bits, depois do tempo que levaria no clock escolhido pelo programa.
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
| Sinal de 5 V num display de 3,3 V | usar 3,3 V no chip, ou dois resistores em cada fio |
| Simulador do ESP32 antigo | rodar `make esp32` de novo |

## Limites

- **Ler por SPI:** o que o programa lê (MISO) é sempre zero. Por isso ainda não
  há cartão SD, tela de toque nem leitor RFID.
- **Modo do SPI:** o app não confere. No real, um programa no modo errado (1 ou 2)
  não funciona com estes displays.
- **Velocidade máxima:** também não é conferida. O ILI9341, por exemplo, tem no
  datasheet um limite menor que os 40 MHz que as bibliotecas usam.
- **MAX7219 com chip de 3,3 V:** funciona aqui, e costuma funcionar na bancada,
  mas o datasheet pede 3,5 V ou mais nos sinais quando ele está em 5 V.
- **Consumo e brilho** dos módulos coloridos são aproximados: variam de
  fabricante para fabricante.
- **Do chip até o display** pode haver no máximo um resistor em cada fio, até
  22 kΩ (o do divisor de tensão, por exemplo). Com outro circuito no meio, como
  um conversor de nível, o display não recebe os dados. No I²C o fio tem de ser
  direto; o resistor de pull-up pode.
- **Osciloscópio:** os bits do I²C, do SPI e do LCD não aparecem na forma de onda.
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
  `OledPanel`, `ColourPanel`, `LedMatrix`, `Display`) e as letras (`Font5x8`).
- `src/mcu/.../McuBackend.h`: `watchPins`, `setI2cDevices` e o que o chip mandou.
- `src/sim-analog/.../McuCoSim.h`: liga os displays aos chips.
- `tools/qemu-esp32/simcircuito.patch`: o I²C e o SPI dos ESP32 no QEMU.
- `tests/test_displays.cpp` e `tests/test_spi.cpp`: os testes. Para tentar um
  programa seu com outra biblioteca:
  `SIMC_SPI_PROGRAM=programa.bin SIMC_SHOTS=/tmp build/bin/test_spi "An outside program"`
  grava a imagem de cada display em `/tmp`.

# Módulos: teclado, sensores, relógio, memória e cartão SD

Como o teclado 4x4, o HC-SR04, o DHT11 e os módulos I²C funcionam no PiscaLab e o que ainda
falta. O passo a passo de uso está no [guia das fases](guia-das-fases.md), seção
"Módulos".

## As peças

| Peça | Onde fica | Fios | Durante a simulação |
|---|---|---|---|
| Teclado 4x4 | Biblioteca → Chaves | R1 a R4 (linhas), C1 a C4 (colunas) | segure uma tecla com o mouse |
| Sensor de distância HC-SR04 | Biblioteca → Sensores | VCC, TRIG, ECHO, GND | arraste a distância, de 2 a 400 cm |
| Sensor DHT11 | Biblioteca → Sensores | VCC, DATA, GND | arraste a temperatura (0 a 50 °C) e a umidade (20 a 90 %) |

| Pressão e temperatura BMP280 | Biblioteca → Sensores | VCC, GND, SCL, SDA | arraste a temperatura e a pressão |
| Acelerômetro e giroscópio MPU6050 | Biblioteca → Sensores | VCC, GND, SCL, SDA | arraste a inclinação em X e em Y |
| Sensor de luz BH1750 | Biblioteca → Sensores | VCC, GND, SCL, SDA | arraste a luz |
| Relógio DS3231 | Biblioteca → Sensores | VCC, GND, SCL, SDA | anda sozinho |
| Memória EEPROM 24C32 | Biblioteca → Memória | VCC, GND, SCL, SDA | guarda o que o programa grava |
| Cartão SD de 64 MB | Biblioteca → Memória | GND, VCC, MISO, MOSI, SCK, CS | grava arquivos |

São peças genéricas, com desenho nosso. A roda do mouse sobre um sensor muda o
valor de 1 em 1.

## HC-SR04

1. O programa põe o TRIG em 1 por 10 µs ou mais.
2. 450 µs depois do fim desse pulso, o ECHO sobe.
3. O ECHO fica em 1 por **58 µs para cada centímetro** e desce.

| Número | Valor | De onde veio |
|---|---|---|
| Pulso no TRIG | 10 µs | manual do HC-SR04 |
| Largura do ECHO | 58 µs/cm | manual do HC-SR04 |
| Alimentação | 4,5 a 5,5 V, 15 mA | manual do HC-SR04 |
| Espera até o ECHO | 450 µs | medida em módulos reais, publicada no fórum do Arduino (varia de um módulo para outro) |
| ECHO sem nada na frente | 38 ms | valor citado em manuais; nos módulos reais varia bastante |

Com menos de 4,5 V ele não responde, e o app avisa. O ECHO sai com 5 V: num
ESP32, use dois resistores (1 kΩ e 2 kΩ) para baixar a tensão. Sem eles o app
avisa que o pino recebeu mais do que aguenta.

## DHT11

1. O programa põe o DATA em 0 por 18 ms (o sensor aceita a partir de 10 ms) e solta.
2. O sensor responde com 83 µs em 0 e 87 µs em 1.
3. Ele manda 40 bits. Cada um tem 54 µs em 0 e depois fica em 1: 24 µs é um 0, 71 µs é um 1.

Os tempos são os típicos do datasheet do DHT11 (Aosong, 2018). Os 5 bytes são
umidade, 0, temperatura, 0 e a soma dos quatro. Como o real, ele só acorda 1 s
depois de ligado e mede no máximo uma vez por segundo. O resistor de pull-up
(4,7 kΩ) já está dentro da peça.

## Teclado

São 16 contatos de 100 Ω, um em cada cruzamento de linha com coluna. Ele não
precisa de alimentação: quem faz o trabalho é o programa, que põe uma linha em 0
e olha as colunas.

## Módulos I²C

Cada um responde no seu endereço com os registradores do datasheet, então o
programa ou a biblioteca do Arduino não percebe a diferença.

| Módulo | Endereço | O que responde | Datasheet |
|---|---|---|---|
| BMP280 | 0x76 ou 0x77 | calibração, medidas de 16 a 20 bits, modos dormir, uma medida e contínuo, com os tempos de cada um | Bosch, BST-BMP280-DS001 |
| MPU6050 | 0x68 ou 0x69 | aceleração, giro e temperatura nas quatro escalas; começa dormindo, como o real | InvenSense, RM-MPU-6000A |
| BH1750 | 0x23 ou 0x5C | modos contínuo e de uma medida, alta e baixa resolução | ROHM, BH1750FVI |
| DS3231 | 0x68 | data, hora em 12 h ou 24 h, dois alarmes (nos registradores) e termômetro | Maxim, DS3231 |
| 24C32 | 0x50 a 0x57 | 4096 bytes, páginas de 32 bytes, 5 ms ocupada depois de gravar | onsemi, CAT24C32 |

- O endereço é escolhido nas propriedades. Dois módulos iguais no mesmo fio
  precisam de endereços diferentes; o MPU6050 e o DS3231 usam o mesmo 0x68, então
  ponha o MPU6050 em 0x69.
- Os resistores de pull-up (4,7 kΩ) já estão dentro dos módulos, como nas
  plaquinhas vendidas.
- Trabalham de 3 a 5,5 V, porque o módulo traz o regulador.
- O DS3231 começa com a hora do computador. Se o programa acertar o relógio, ele
  passa a andar a partir daí, mesmo entre um **Rodar** e outro.
- O DS3231 e o 24C32 guardam os dados no projeto. Para apagar, pare a simulação,
  clique no módulo e use o botão nas propriedades.

## Cartão SD

É o módulo com regulador e conversor de nível, para 5 V, com um cartão de 64 MB
(capacidade padrão, SDSC) já formatado em FAT16.

- Fala o modo SPI da especificação simplificada da SD Association: começo (CMD0,
  CMD8, ACMD41), ler e gravar um bloco ou vários, apagar, e as conferências (CRC).
- Os tempos são escolha nossa, dentro do que a especificação permite: 20 ms para
  começar, 0,3 ms para achar um bloco e 1,5 ms para gravar.
- O app lê o FAT16 do cartão para mostrar os arquivos nas propriedades. O que o
  programa grava fica no projeto, e só os blocos usados ocupam espaço.
- Se o programa formatar o cartão em outro sistema, o cartão funciona, mas o app
  não mostra os arquivos.
- O `fsck.fat` do Linux não achou erro nos cartões gravados pela biblioteca SD e
  pelo nosso exemplo.

## O que acontece por dentro

O chip e o circuito conversam a cada 50 µs ([co-simulacao.md](co-simulacao.md)),
e os três módulos trabalham com tempos menores que isso. A solução:

- **Pulsos com instante exato.** O sensor planeja cada subida e descida, e o
  ngspice é obrigado a parar nesses instantes. Quando um pino de entrada muda no
  meio do passo, o chip roda o passo em pedaços e vê a mudança na hora certa.
  Isso vale para qualquer sinal, não só para os módulos.
- **DHT11.** Ele responde 13 µs depois que o programa solta o fio. O app olha o
  fio a cada 10 µs enquanto o programa chama o sensor e entrega a resposta ao
  chip no tempo do próprio chip. No circuito tudo aparece 50 µs depois.
- **Teclado.** Os programas mudam uma linha e leem a coluna na instrução
  seguinte. O app diz ao simulador do chip quais teclas estão apertadas, e os
  pinos ligados no teclado acompanham uns aos outros na hora.

## Limites

- **O fio do DHT11 e o do TRIG têm de ir direto no chip.** Com um resistor em
  série no caminho, a resposta chega tarde ou o pulso se perde. O ECHO pode passar
  por resistores.
- **O teclado também vai direto no chip.** Outra peça que puxe o mesmo fio para o
  GND não é vista enquanto o pull-up do chip estiver ligado.
- **ESP32:** o teclado, os módulos I²C e o cartão SD precisam do simulador novo.
  Rode `make esp32` outra vez (o app avisa). O HC-SR04 e o DHT11 funcionam com o
  antigo.
- **I²C vai direto no chip**, sem resistor em série nem conversor de nível. Os bits
  não aparecem na forma de onda.
- **Cartão SD:** nos ESP32 e nos AVR que têm SPI, como o ATmega328P e o
  ATmega2560, e só com o SPI do próprio chip. Os ATtiny e o STM32 ainda não o leem,
  e o app avisa. O que volta pelo MISO não aparece como onda no osciloscópio.
- **MPU6050:** sem DMP, FIFO e pino INT. **BMP280:** o filtro IIR não atrasa a
  medida. **DS3231:** sem os pinos SQW e 32K, então o alarme só aparece no
  registrador. As medidas não têm ruído.
- **Uma tecla de cada vez**, porque o mouse é um só. O contato não treme, ao
  contrário do real.
- **Modo SPICE:** os sensores respondem com o valor que estava no desenho; não dá
  para arrastar.
- O HC-SR04 mede um alvo ideal: não há ângulo, eco perdido nem mudança da
  velocidade do som com a temperatura.

## Programas testados

Os exemplos da biblioteca, e as bibliotecas do Arduino **DHT sensor library**
(Adafruit) e **Keypad** num ESP32. No
ATmega328P, com a `Wire` original: **Adafruit BMP280**, **Adafruit MPU6050**,
**BH1750** (claws), **RTClib** (hora, acerto e alarme) e **extEEPROM**, **SD** (arduino-libraries) e
**SdFat** (Greiman), esta com o SPI a 8 MHz. No ESP32: **Adafruit BMP280**,
**Adafruit MPU6050**, **BH1750**, **RTClib**, a **SD** do próprio pacote e o driver
de cartão do ESP-IDF, com DMA.

## Onde está no código

- `src/core/.../Modules.h`: as peças, os pinos e o circuito de cada uma.
- `src/sim-analog/.../Sensor.h`: os pulsos do HC-SR04 e do DHT11.
- `src/sim-analog/.../BusModule.h`: os cinco módulos I²C.
- `src/sim-analog/.../SdCard.h`: o cartão SD; `src/core/.../CardDisk.h`: o que há nele.
- `src/sim-analog/.../McuCoSim.h`: `addSensor`, `addKeypad` e o passo em pedaços.
- `src/mcu/.../McuBackend.h`: `setContacts`.
- `tests/test_modules.cpp`, `tests/test_bus.cpp` e `tests/test_card.cpp`: os testes.

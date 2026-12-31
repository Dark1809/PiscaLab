# ESP32: como o QEMU roda dentro do circuito

O ESP32, o ESP32-C3 e o ESP32-S3 são simulados pelo **QEMU**, um programa separado que o app
abre quando você aperta Rodar. Para usar, veja a seção do ESP32 em
[guia-das-fases.md](guia-das-fases.md). Este arquivo é para quem quer mexer.

## Por que um programa separado

O QEMU é GPL-2.0 e tem arquivos "só versão 2", que não podem ser ligados num
app GPLv3. Por isso ele nunca entra no executável do PiscaLab: roda em
outro processo, e os dois trocam linhas de texto por um socket. É também uma
proteção: se o simulador do chip travar, o app avisa e continua aberto.

## Compilar: `make esp32`

`tools/qemu-esp32/build.sh`:

1. baixa **uma versão exata** (commit fixo) do fork do QEMU feito para o
   PICSimLab, `github.com/lcgamboa/qemu`, ramo `picsimlab-esp32` (QEMU 9.2.2);
2. aplica a nossa alteração, `tools/qemu-esp32/simcircuito.patch`
   (GPL-2.0 ou posterior);
3. compila só o que os chips precisam e deixa o resultado em
   `build-esp32/dist`: dois programas (`qemu-system-xtensa` para o ESP32 e o
   S3, `qemu-system-riscv32` para o C3), as ROMs, a licença e o patch.

São uns 50 MB para baixar. A compilação acontece em
`~/.cache/simcircuito/qemu-esp32`, porque o QEMU não compila numa pasta com
espaço no nome; ela ocupa uns 600 MB e pode ser apagada depois. Rodar de novo não faz nada se nada mudou. É o único comando
do projeto que baixa algo: `make`, `make test` e `make ci` não precisam de
internet, e sem o simulador os testes do ESP32 aparecem como "Skipped".

O app procura o simulador, nesta ordem: na pasta da variável
`SIMC_QEMU_ESP32`, em `../lib/simcircuito/qemu-esp32` a partir do executável
(é onde `make install` põe) e em `build-esp32/dist`.

## A conversa entre os dois

O app abre o QEMU com um socket (`simcircuito-fd=3`). Tudo é texto, uma
mensagem por linha. O tempo do chip só anda quando o app manda.

| Do app para o QEMU | Significado |
|---|---|
| `adc <gpio> <mV>` | tensão num pino analógico |
| `uart <n> <hex>` | bytes que chegam na serial `n` |
| `watch <pinos em hex>` | avisar cada mudança desses pinos |
| `read clear` / `read <rw> <e>` | esquecer os LCDs / com esses dois pinos em 1, o programa está lendo um |
| `contact clear` / `contact <a> <b>` | esquecer o teclado / uma tecla liga esses dois pinos (com a = b, só um pino que está no teclado). Esses pinos acompanham uns aos outros no meio do passo |
| `i2c clear` / `i2c <sda> <scl> <endereço> <resposta>` | esquecer os displays / há um display nesses pinos |
| `chips <sda> <scl>` | há outro chip nesses dois fios de I²C: cada chamada pergunta ao app |
| `talk <sda> <scl> <endereço>` | há um módulo que responde nesse endereço |
| `swap <máscara> <máscara>` | que GPIOs MISO têm um cartão SD, e quais têm outro chip |
| `at <gpio> <0/1> <ns>` | borda que outro chip fez nesse fio, no instante exato dentro do passo |
| `run <ns> <entradas em hex>` | nível de cada pino de entrada (um bit por GPIO); rode por esse tempo |

| Do QEMU para o app | Significado |
|---|---|
| `simcircuito 7 esp32` | primeira linha: versão do protocolo e chip (`esp32`, `esp32c3`, `esp32s3`) |
| `uart <n> <hex>` | bytes que o programa mandou |
| `level <gpio> <ppm>` | nível médio no passo, quando o pino mudou mais de uma vez (PWM rápido) ou é DAC |
| `edge <gpio> <ns>` | o pino mudou uma vez só, este tempo depois do começo do passo (a largura de um pulso de servo sai daqui) |
| `ask` | no meio do passo: o programa está lendo um LCD, e o QEMU espera `in <entradas em hex>` |
| `pin <gpio> <0/1> <ns>` | um pino vigiado mudou (na ordem em que aconteceu; é como o LCD recebe os dados) |
| `i2c <n> <s ou c> <hex>` | bytes que o programa mandou ao display `n` (`s` começa uma conversa, `c` continua) |
| `spi <clock> <dados> <bits> <hex>` | bits que um controlador SPI mandou por esses dois GPIOs, em ordem com as linhas `pin` (o CS automático também vem como `pin`) |
| `call <n> <endereço> <leitura> <ns>`, `give <n> <byte> <ns>`, `take <n> <ack> <ns>`, `hold <n> <ns>` | I²C: chamar, mandar um byte, pedir um byte e perguntar se o outro ainda segura o fio. O QEMU espera `in <resposta>` |
| `end <n> <ns>` | I²C: fim da conversa |
| `swap <clock> <dados> <resposta> <bits> <descida> <níveis> <ns> <hex>` | SPI com um cartão: os bytes de ida; o app devolve os de volta em `in <hex>` |
| `first …` / `last <byte> <ns>` | SPI com outro chip: começo do byte (o app devolve a resposta) e fim dele |
| `nack <sda> <scl> <endereço>` | o programa chamou um endereço que ninguém tem |
| `rgb <gpio> <rrggbb>` | cor mandada a um LED WS2812 pelo periférico RMT (C3 e S3) |
| `radio` | o programa ligou um rádio que não existe (S3): vai parar ali |
| `pins <ns> <saídas> <altos> <pull-ups> <pull-downs>` | fim do passo: tempo do chip e estado dos pinos |

O relógio do chip é contado em instruções (`-icount shift=4`: uma instrução
vale 16 ns), não no relógio do computador. O programa dá o mesmo resultado
num computador rápido ou lento, a menos de um passo (50 µs) na partida.

## O que a nossa alteração muda no QEMU

- `hw/misc/simcircuito_link.c` (novo): a conversa acima, os resistores
  internos de pull-up e pull-down, dreno aberto e a média do PWM.
- Um arquivo por chip com o que muda entre eles:
  `hw/xtensa/simcircuito_esp32.c`, `hw/xtensa/simcircuito_esp32s3.c` e
  `hw/riscv/simcircuito_esp32c3.c` (mapa dos pinos, ADC, DAC).
- `hw/misc/simcircuito_c3s3.c` (novo): o que o C3 e o S3 têm em comum e o fork
  não tinha: PWM (LEDC), serial pela USB, RMT e a curva do ADC.
- `hw/ssi/esp32_spi.c` (ESP32) e `simcircuito_c3s3.c` (C3 e S3): o SPI dos
  programas vai para o circuito, com registradores ou DMA. O controlador fica
  ocupado pelo tempo que os bits levam no clock escolhido, e só então avisa ou
  chama a interrupção.
- `hw/char/esp32_uart.c`, `esp32c3_uart.c` e `esp32s3_uart.c`: cada byte leva no
  pino TX o tempo que leva na placa, com as bordas de verdade, e o RX lê os bits do
  pino que o programa escolheu. `Serial.flush()` espera o último bit sair.
- `hw/i2c/esp32_i2c.c`: os comandos do controlador rodam um a um e podem parar no
  meio para esperar a resposta do circuito. Sem resposta, o programa recebe o erro.
- No S3, a matriz de interrupções guarda o nível de cada fonte. Antes, uma
  interrupção que já estava ativa quando o programa a ligava se perdia.
- No S3: calibração do PLL, termômetro (sempre 25 °C), eFuses e a parte dos
  pinos acima do 31.
- ADC em milivolts, com a atenuação escolhida pelo programa.
- Flash do tipo que as placas usam (com QIO), para o bootloader comum abrir.
- Leitura da flash pelo programa em modo QIO: o QEMU perdia os 4 primeiros bytes
  de cada leitura no ESP32 e 3 no C3 e no S3. O programa gravava em
  `Preferences` e lia zeros de volta.
- Partida mais rápida: a leitura dos eFuses levava 100 ms cada.
- Relógio virtual andando na própria thread do chip e espera ativa no
  socket: um passo de 50 µs caiu de uns 50 µs para uns 8 µs de trabalho.

## No circuito

Igual aos AVR ([co-simulacao.md](co-simulacao.md)), com os números de cada chip
(`ChipInfo` em `BoxPart.cpp`). O C3 roda a partir de 2,51 V e gasta uns 25 mA;
o S3, a partir de 2,44 V; o resto é como no ESP32:

| | ESP32 | AVR |
|---|---|---|
| Alimentação | 3,3 V (roda a partir de 2,43 V) | 5 V (a partir de 1,8 V) |
| Entrada vale 1 acima de / 0 abaixo de | 0,75 / 0,25 · VCC | 0,6 / 0,3 · VCC |
| Pull-up e pull-down | 45 kΩ | 35 kΩ (só pull-up) |
| Consumo do chip | uns 50 mA | uns 5 mA |
| Aviso de tensão demais | VCC acima de 3,6 V; pino acima de VCC + 0,3 V | não confere |

O EN tem um pull-up fraco dentro da peça, então o chip liga mesmo com o EN
solto. No módulo de verdade, ponha um resistor de 10 kΩ do EN para o 3,3 V.

## Arquivos de programa aceitos

- `.merged.bin` da IDE do Arduino: a memória inteira, num arquivo só.
- `.bin` só do programa (`firmware.bin`, `rascunho.ino.bin`): o app junta com
  o bootloader e a tabela de partições que ficam na mesma pasta (Arduino,
  PlatformIO e ESP-IDF).
- `.elf`: usa o `.bin` de mesmo nome ao lado.

No ESP32 o bootloader fica em 0x1000; no C3 e no S3, no começo da memória. O
app sabe qual é qual (`EspChip`) e recusa o programa de outro chip, dizendo
para qual foi compilado e que placa escolher na IDE. O arquivo do usuário nunca é alterado: o chip grava numa cópia
temporária, apagada no fim.

O que o programa salva na flash (`Preferences`, `EEPROM`, arquivos em SPIFFS,
LittleFS ou FATFS) **fica** para o próximo Rodar. O app lê da cópia os setores de
4 KB das partições de dados que mudaram, guarda junto com a peça e põe de volta
na próxima cópia. Como na placa, gravar outro programa não apaga esses dados. As
partições `otadata`, `coredump` e `efuse` ficam de fora: um programa recebido por
OTA não é guardado. O botão **Apagar dados**, nas propriedades do chip, limpa
tudo. Precisa do protocolo 6; com um simulador mais antigo o app avisa.

## O que ainda não faz

- **Outros chips:** S2, C6, H2, C5 e P4 não têm máquina no fork do QEMU usado.
- **Wi-Fi:** o rádio liga e o programa continua rodando, mas não encontra
  nenhuma rede (é de propósito: nada sai para a rede do computador). No S3 não
  há rádio: `WiFi.begin()` para o programa, e o app avisa.
- **Bluetooth e sensor de toque:** não simulados. No S3, `touchRead()` trava o
  programa.
- **PSRAM:** não simulada.
- **`ledcFade`:** vai direto ao valor final.
- **I²C:** o ESP32 é sempre o mestre: `Wire.begin(endereço)` (escravo) não
  funciona. Os bits não aparecem na forma de onda, e só vale o I²C do próprio chip
  (`Wire`), não o feito por programa.
- **SPI:** o ESP32 também é sempre o mestre, e o modo de 2 ou 4 fios de dados não
  existe. A resposta no MISO não aparece como onda.
- **Dois ESP32** conversam pela serial. Por I²C e SPI ainda não, porque um deles
  teria de ser o escravo.
- **RMT:** só é entendido como cor de um LED RGB, e só no C3 e no S3.
- **Serial:** anda pelos fios e aparece no Monitor serial, e o que você digita
  chega na UART0. No C3 e no S3, a serial pela USB só escreve: o que
  você digita não chega a um programa compilado para usá-la.
- **PWM:** acima de uns 10 kHz o circuito vê a média, não cada pulso.
- **Velocidade:** programas com `delay()` acompanham o relógio. Um `loop()`
  sem pausa, ou PWM ligado o tempo todo, pode andar mais devagar que o
  relógio (o tempo do circuito continua certo). Na máquina de testes o
  exemplo do potenciômetro andou a uns 75% do tempo real.

## Onde está no código

- `src/mcu/src/QemuBackend.cpp`: abre o QEMU e conversa com ele.
- `src/mcu/src/Esp32Image.cpp`: monta a memória flash a partir do arquivo e tem
  a tabela dos chips (`EspChip`: programa e máquina do QEMU, ROM, pinos).
- `boardDefinition()` em `src/core/src/BoxPart.cpp`: as placas.
- `src/mcu/src/BackendFactory.cpp`: escolhe o simulador de AVR ou o QEMU pelo chip.
- `tests/test_esp32_buses.cpp`: o que responde nos fios (o programa é o
  `tests/data/fala.ino`), nos três chips.
- `tests/test_esp32.cpp` e os casos `[esp32]` de `tests/test_editor.cpp`.

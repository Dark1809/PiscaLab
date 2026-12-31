<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="data/marca/piscalab-nome-escuro.svg">
    <img src="data/marca/piscalab-nome-claro.svg" alt="PiscaLab" width="400">
  </picture>
</p>

<p align="center"><a href="README.md">Português</a> · <b>English</b> · <a href="README.zh-TW.md">繁體中文</a></p>

<p align="center"><b>A free simulator for electronic and embedded circuits, for Linux.</b></p>

Draw the circuit with the mouse, press **F5** and watch it work: the LED lights up, the
text shows on the LCD and the oscilloscope draws the waves. Your ATmega328P, STM32
or ESP32 program runs together with the resistors, transistors and logic gates around it.
Then turn the same circuit into a board.

The **[user manual (PDF)](docs/manual/PiscaLab-manual-en.pdf)** shows everything step by step, with pictures.

![16x2 LCD connected to an ATmega328P, with the program running](docs/imagens/en/atmega328p-lcd.png)

## What you can do

- **Analog circuits**, using the ngspice engine: transient, operating point, frequency
  response (AC) and DC sweep.
- **Digital circuits:** gates, flip-flops, counters, decoders and memories, with a logic
  analyzer. There is a fast mode and an accurate mode.
- **Microcontrollers running your program** (`.hex` or `.elf` on AVR, `.bin` on ESP32,
  any of the three on STM32) inside the circuit. The **Serial monitor** shows what the chip
  writes, plots it and sends what you type.
- **Touch it while it runs:** click buttons and switches, turn potentiometers, drag a
  joystick, press the keys of a 4x4 keypad and change the distance and the temperature of
  the sensors (HC-SR04 and DHT11).
- **Instruments** that behave like real ones: 2-channel oscilloscope, multimeter,
  voltmeter and ammeter. Connect them the wrong way and they tell you.
- **Displays:** 7 segments, 16x2 and 20x4 LCD (data wires or I²C), 128x64 OLED, TFT
  color screens and LED matrix.
- **Signal generator:** sine, square, PWM, triangle, sawtooth, pulse, AM, FM, noise and
  others.
- **Make your own components** without writing SPICE: from datasheet numbers, by opening
  the datasheet PDF or by importing the manufacturer's model.
- **Printed circuit board (PCB)** from the circuit, with automatic tracks, a 3D view, Gerber
  files for the factory and G-code to mill it at home on a CNC.
- **Sheets to print**, with a frame, a title block and your logo, as PDF from A4 to A0. One
  project can have several sheets.
- **191 ready-made components**, several projects in tabs, five themes and three languages.

| | |
|---|---|
| ![Start screen](docs/imagens/en/tela-inicial.png) | ![Joystick and two servos](docs/imagens/en/joystick-servos.png) |
| Start screen, with ready-made examples | Joystick moving two servos |
| ![0 to 99 counter](docs/imagens/en/contador-0-99.png) | ![Oscilloscope](docs/imagens/en/osciloscopio-rc.png) |
| Digital counter from 0 to 99 | A capacitor charging and discharging |
| ![Board with its tracks](docs/imagens/en/placa.png) | ![Board in 3D](docs/imagens/en/placa-3d.png) |
| The board of the circuit, with automatic tracks | The same board in 3D |

## Microcontrollers

| Family | Chips and boards | Simulated by |
|---|---|---|
| AVR | ATmega328P, 328, 168P, 88P, 8, 16, 32, 644P, 1284P and 2560; ATtiny85, 84 and 2313 | our own simulator, written from scratch |
| STM32 | STM32F103C8: the chip and the Blue Pill board | our own simulator, written from scratch |
| ESP32 | ESP32, ESP32-C3 and ESP32-S3 modules, and five boards | [QEMU](https://github.com/lcgamboa/qemu), as a separate program |

You build the program outside PiscaLab, with the tool you already use (Arduino IDE,
PlatformIO, avr-gcc, STM32CubeIDE, ESP-IDF). Then choose the file in the **Properties** panel
of the chip. When you build it again, PiscaLab reloads the program.

## Install

It works on Linux distributions from 2022 onwards, on 64-bit computers (Intel or AMD):
Ubuntu, Linux Mint, Debian, Fedora, Arch, openSUSE and others. There are two files on the
**Releases** page of this repository. You only need one.

### On any Linux: `PiscaLab.AppImage`

It is a single file with everything inside. No installation and no password needed.

1. Download `PiscaLab.AppImage`.
2. Right-click it, open **Properties → Permissions** and tick the option that **allows
   running it as a program**.
3. Double-click it.

In a terminal: `chmod +x PiscaLab.AppImage && ./PiscaLab.AppImage`

### On Linux Mint 22 and Ubuntu 24.04: `PiscaLab.deb`

It installs with a double click and puts the **PiscaLab** icon in the menu and on the desktop.

### Building the code

`make all` installs the packages by itself on Linux Mint 22 and Ubuntu 24.04. On other
distributions, see [what to install first](docs/instalar.md#compilar-em-outra-distribuição) (in Portuguese).

Download the code (**Code** button on this page), open a terminal in the folder and run:

```sh
make all     # installs what is missing, builds and tests
make run     # opens PiscaLab
```

The first time takes several minutes, because the ESP32 simulator is built too. The system
asks for your password only to install missing packages. After that, the command redoes
only what changed.

<details>
<summary>Other commands</summary>

| Command | What it does |
|---|---|
| `make` | builds only the application |
| `make deps` | installs the system packages |
| `make esp32` | downloads and builds the ESP32 simulator (optional) |
| `make test` | runs the tests |
| `make ci` | builds from scratch in another folder and tests everything |
| `make deb` | makes `PiscaLab.deb` (needs Docker) |
| `make appimage` | makes `PiscaLab.AppImage` (needs Docker) |
| `make install` | installs into `/usr/local` |
| `make sem-atalho` | removes the icon from the menu and the desktop |
| `make help` | lists them all |

The `Makefile` only calls CMake, so these work too:

```sh
cmake -B build
cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/bin/simcircuito
```

</details>

## First steps

1. On the start screen, open the **ATmega328P with a button** example.
2. Press **F5** (Run).
3. Hold the button in the drawing: the LED lights up while the program runs.
4. Press **Stop** to edit again. **A** opens the library, **W** draws wires and **F1** shows
   all the shortcuts.

To make your own, click **New project**. Circuits are saved as `.simc` files, which are text.

## What it does not do yet

- Boards: one or two sides, with no cutouts inside. No board made with PiscaLab has been
  manufactured yet. Open the files in a Gerber viewer and check the sizes of the parts before
  ordering.
- STM32: only the F103 for now, without USB or CAN.
- ESP32: no Bluetooth and no real Wi-Fi network. On I²C and SPI it is always the master.
- The SD card and two chips talking to each other work on AVR and ESP32, not on STM32.
- On ESP32-C3 and ESP32-S3 boards, a program built to use serial over USB writes to the Serial
  monitor, but does not receive what you type.
- The interactive simulation runs until you press Stop, but the graph keeps only the last minute.
- Making a model from the datasheet chart works only for diodes.

This is a new project: check the results before relying on them for anything important.

## Documentation

Start with the [user manual](docs/manual/PiscaLab-manual-en.pdf). It also exists in
[Portuguese](docs/manual/PiscaLab-manual-pt.pdf) and in
[Traditional Chinese](docs/manual/PiscaLab-manual-zh-TW.pdf).

The technical documents in [`docs/`](docs) are in Portuguese: for example, the
[architecture](docs/arquitetura.md), the [library format](docs/formato-biblioteca.md) and
the [`.simc` file format](docs/formato-esquema.md).

## Code layout

Written in C++17 with Qt 6. The core does not depend on Qt and is tested without a screen.

```
src/core          circuit, nodes, netlist, units
src/sim-analog    ngspice, and the chip running together with the circuit
src/sim-digital   digital simulation
src/instruments   multimeter, oscilloscope, logic analyzer
src/displays      7 segments, LCD and OLED
src/library       component libraries
src/modelgen      models from datasheets
src/importer      importing manufacturer models
src/avr           AVR simulator, no dependencies
src/stm32         STM32 simulator, no dependencies
src/mcu           connects the microcontrollers (AVR, STM32 and QEMU) to the app
src/pcb           board: footprints, automatic tracks, checks and Gerber
src/ui            application
data/             basic library, examples, translations, logo
docs/             documentation and PDF manual
tests/            automated tests
tools/            helper scripts
```

## Come and build it with us

PiscaLab was started by one person, and one person cannot do everything. All help counts,
with or without programming: testing, reporting bugs, translating, making components and
examples, teaching.

Where the code needs the most help:

- transistor curves from the datasheet;
- more chips, such as other STM32 and ESP32 models;
- chips talking to each other on STM32, and the ESP32 as a slave on I²C and SPI;
- trying a real board: have one made, or mill it, and tell us how it came out.

Open an *issue* saying what you would like to do, so that two people do not do the same
thing, and start with something small.

- **Found a bug?** In PiscaLab, open **Help → Report a bug**. It puts the circuit, the
  chip program and the version in a `.zip`, and sends nothing by itself. Then attach the
  `.zip` to a [new issue](../../issues/new/choose). The form comes in three languages.
- **Want to send code?** Run `make ci` first. Code and comments are in English; the
  documentation and the texts on the screen are in Portuguese, and then translated.
- **Translations:** see [docs/traducao.md](docs/traducao.md) (in Portuguese).

## License

The code is under the **GPL-3.0 or later** ([LICENSE](LICENSE)). The libraries it uses and
third-party data, with their licenses, are listed in [THIRD_PARTY.md](THIRD_PARTY.md).

LTspice, Proteus, Arduino, AVR, ESP32, STM32 and the other names mentioned are trademarks of their
owners. PiscaLab is not connected with them and does not use files from those programs.

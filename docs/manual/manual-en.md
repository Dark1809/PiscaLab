# User manual

Version 0.2.1 · Linux

## Install and open

PiscaLab works on 64-bit Linux distributions from 2022 onwards: Ubuntu, Linux Mint, Debian, Fedora, Arch, openSUSE and others. The project's **Releases** page has two files. You only need one.

### On any Linux: PiscaLab.AppImage

1. Download `PiscaLab.AppImage`. It is a single file with everything inside, and there is nothing to install.
2. Right-click it, open **Properties → Permissions** and tick the option that allows running it as a program.
3. Double-click it.

To update, download the new file in place of the old one. To remove it, delete the file.

### On Linux Mint 22 and Ubuntu 24.04: PiscaLab.deb

1. Download `PiscaLab.deb`, double-click it, click **Install** and type your password.
2. Open it with the **PiscaLab** icon, in the system menu or on the desktop.

To update, repeat these steps with the new file. To remove it, open **Uninstall PiscaLab** in the system menu.

Either way, your circuits stay where they are when you update or remove it.

This manual comes with it. In PiscaLab, open **Help → User manual (PDF)**: it appears in the language of the app.

If you would rather build the code, the commands are in `README.en.md`.

## See it working in one minute

1. On the start screen, under **Ready-made examples**, click **ATmega328P with a button**.
2. Press **F5** or click **Run (F5)**.
3. Hold the button in the drawing with the mouse: the LED lights up. Release it and the LED goes off. The program in the chip decides that.
4. Click **Stop** to go back to editing.

![The start screen: projects on the left and ready-made examples on the right](imagens/en/tela-inicial.png)

Examples open as a copy. You can change anything without spoiling the original.

## The editor screen

![The editor with the RC circuit open and the resistor selected](imagens/en/editor.png)

| Where | What is there |
|---|---|
| Top, tabs | **Home** and one tab for each circuit. The **+** opens another one |
| Top bar | simulation mode, analysis, total time, **Run**, **Stop** and **Board (PCB)** |
| Left | the **Library (A)** button, the list of what is in the circuit and the **History** |
| Vertical box over the drawing | tools: select, wire, label, move, rotate, mirror, delete, undo, probes, snap, library, waveforms and multimeter |
| Horizontal box over the drawing | basic parts, placed with one click |
| Right | **Properties** of the selected component |
| Below the drawing | the sheets of the project, as tabs |
| Bottom bar | warnings about the circuit |

- Hold the mouse over an icon to see its name and key.
- Both boxes can be dragged by their dots. The last button of each one turns it vertical or horizontal.
- For more room, hide the panels with **Ctrl+1** to **Ctrl+6** (see [Shortcuts](#shortcuts)).

## Projects and tabs

![The New project window](imagens/en/novo-projeto.png)

A project is **a folder of yours** with the circuit inside, in a `.simc` file. You can keep the chip program, datasheets and notes in the same folder.

1. Click **New project** (or **Ctrl+N**).
2. Type the **Name** and check the folder in **Save in**.
3. Under **Start with**, choose **Blank** or an example.
4. Click **Create project**. After that, **Ctrl+S** saves.

- **Quick circuit** opens an empty editor without creating a folder. You choose the place when you save.
- Under **Recent projects**, the **×** on a card takes the project off the list but does not delete the file.
- **Ctrl+Tab** goes to the next circuit and **Ctrl+W** closes the tab.
- To take parts from one project to another: select them, **Ctrl+C**, change tabs, **Ctrl+V**.

## Build a circuit

### Place components

The most used ones are in the basic parts box: voltage, generator, ground, resistor, capacitor and inductor. Click the part and then the drawing.

The others are in the library. Press **A**, type part of the name and press **Enter**.

![The library, searching for "diode"](imagens/en/biblioteca.png)

The component follows the mouse. Each click places a copy, **R** rotates, **X** mirrors and **Esc** finishes.

### Connect with wires

1. Press **W** and click a pin.
2. Each click bends the wire. The **Space** key changes the direction of the bend.
3. Click another pin, or another wire, to finish. **Esc** cancels.

Near a pin the wire snaps to it and shows its name. To adjust a finished wire, drag the middle of a segment or one of its ends.

### Connect without a wire, using labels

Press **L**, click a wire or pin and give it a name. Points with the **same name** are connected, even far apart. Double-click a label to rename it.

### Change the values

Click the component and change the fields in **Properties**. Short forms work:

| Letter | Means | Example |
|---|---|---|
| `M` | million (mega) | `2.2M` |
| `k` | thousand | `10k` or `4k7` |
| `m` | thousandth (milli) | `100m` |
| `u` | millionth (micro) | `10u` |
| `n`, `p` | nano, pico | `100n`, `22p` |

> **Careful:** `M` is mega and `m` is milli. Both the point and the comma are decimal separators, so `10,000` means 10. For ten thousand, type `10k`.

### Exercise: your first circuit

A capacitor charging and discharging.

1. Create a blank project.
2. From the basic parts box, place a **Generator**, a **Resistor**, a **Capacitor** (press **R** first, so that it stands upright) and a **Ground**.
3. With **W**, connect the generator to the resistor, the resistor to the capacitor and the capacitor to ground.
4. Click the generator. Under **Waveform** choose **PWM**, with low level `0`, high level `5`, frequency `20` and duty cycle `50`.
5. Set the resistor to `1k` and the capacitor to `10u`.
6. Press **P** and click the wire on each side of the resistor. These are channels CH1 and CH2.
7. Press **F5**. The oscilloscope window opens with both waves.

![The exercise circuit, with probes CH1 and CH2](imagens/en/primeiro-circuito.png)

CH1 is the square wave from the generator. CH2 is the capacitor voltage, which rises to about 4.6 V and falls again.

## Sheets, texts and printing

![A circuit on its sheet, with a frame and title block](imagens/en/folha.png)

- **Sheet:** in **File → Schematic sheet…** choose the paper (A4 to A0) and fill in the title, company, author and logo. Double-click the title block to change them.
- **Rectangles (Q)** and **texts (T)** separate the parts of the drawing and hold your notes. They do not change the simulation.
- **Several sheets:** the **+** below the drawing makes another one. Each sheet is a separate circuit. To make two of them work as one, click **Link sheets** and put labels (**L**) with the same name on the wires that go from one to the other.
- **Printing:** **Ctrl+P** makes one PDF with all the sheets, at paper size, in color or black and white. Print it at 100 %.

## Simulate

### The two modes

Choose one on the left of the top bar.

| | **Interactive mode** | **SPICE mode** |
|---|---|---|
| What for | touch it and see it happen | analyze the curves |
| When you press F5 | the drawing locks and the circuit works | it runs once, for the **Total time** |
| Buttons, switches, potentiometers | respond to the mouse | stay still |
| To see a signal | use a probe (**P** or **I**) | click a wire (voltage) or a component (current) |
| To edit again | **Stop** | just edit |

In interactive mode:

- **Switch:** one click turns it on or off.
- **Potentiometer:** click its left or right half, or use the mouse wheel.
- **Joystick:** drag the stick.

### The analyses

| Analysis | What it shows |
|---|---|
| **Transient** | the signals over time. The most used one |
| **Operating point** | the steady (DC) voltages and currents |
| **Frequency response (AC)** | how the circuit responds to each frequency |
| **DC sweep** | what happens when the value of a source varies |

### Warnings

PiscaLab warns you when a pin is unconnected or ground is missing. The warning appears in the drawing and in the bottom bar, and it **never stops you** from simulating. Analog circuits need a **Ground**.

### How long the simulation runs

In interactive mode it runs until you click **Stop**. The plot keeps the last minute. To see the beginning, stop before that or use SPICE mode.

## Instruments

### Oscilloscope

Press **P** and click a wire to measure voltage, or **I** and click a component to measure current. Each probe becomes a channel. The window opens with **Ctrl+3** or by double-clicking a probe.

![The oscilloscope, in interactive mode](imagens/en/osciloscopio.png)

- **Autoset** chooses the scales by itself. Try this button first.
- **V/div**, **Position**, **Time/div** and **Level** are knobs: drag them or use the mouse wheel.
- **Auto** shows the latest sweep and **Single** shows the first trigger.
- **Lines:** with **Time** on, click the plot to place line A and **Shift+click** for line B. The app shows the difference between them.
- The table gives maximum, minimum, average, RMS, peak to peak and frequency.

In SPICE mode the same window becomes an ordinary plot, with the list of signals beside it.

![The plot in SPICE mode](imagens/en/osciloscopio-rc.png)

### Voltmeter and ammeter

They are in the **Instruments** group of the library and are wired as on a real bench: the voltmeter in **parallel** and the ammeter in **series**.

![Voltmeter and ammeter connected the right way](imagens/en/voltimetro-amperimetro.png)

Connected the wrong way, they tell you:

| Warning | What to do |
|---|---|
| Ammeter in parallel | open the circuit and put the ammeter in the path of the current |
| Source shorted, fuse blown | take the ammeter off the terminals of the source |
| 500 mA fuse blown | the current went over the limit of the meter; reduce it |
| Voltmeter in series | connect one lead to each side of the part |
| Reversed polarity | not an error; swap the leads if you want a positive reading |

### Multimeter

Open it with **Ctrl+4**. Click **Probe +** and the point to measure, then **Probe −** and the reference, usually ground.

![The multimeter measuring the capacitor voltage](imagens/en/multimetro.png)

- **V DC** and **V AC** measure voltage. **V DC** shows the value at line A of the oscilloscope, or at the end of the simulation.
- **A DC** and **A AC** need a current probe (**I**) in the circuit.
- **Ω** and **Diode** measure with the sources off, as on a real bench.

## Digital circuits

The library has gates, flip-flops, counters, registers, decoders, adders and memories. For inputs, use the **Logic switch (0/1)** and the **Clock generator**. For outputs, the **Logic LED** and the displays.

![0 to 99 counter running in interactive mode](imagens/en/contador-0-99.png)

In interactive mode each pin shows a dot: **red** for 0, **green** for 1 and **gray** when floating or in conflict.

The **Digital** choice appears in the top bar:

- **Fast** simulates only the logic. Good for large circuits.
- **Accurate** uses real voltages and lets you mix in resistors, LEDs and transistors.

### Logic analyzer

Use **SPICE mode**, press **F5** and open the **Logic analyzer** tab. Signals with numbered labels, such as Q0, Q1, Q2 and Q3, also appear together, in hexadecimal.

![The logic analyzer with the 4-bit counter, clock set to 200 Hz](imagens/en/analisador-logico.png)

> **Tip:** the clock in the example is slow. To fit more on the screen, raise the clock frequency or the **Total time**.

## Signal generator

The **Generator** has a single pin: touch a wire with it and that point receives the signal, relative to ground. It starts as a steady voltage. Click it and choose the **Waveform**: sine, cosine, square, PWM, triangle, sawtooth, pulse, step, exponential, AM, FM or noise.

![The generator with a PWM signal. The small graph shows the signal](imagens/en/gerador.png)

## Microcontrollers

The chip runs **your own program**, the same one you would load onto the board. You build it with your usual tool and choose the file in PiscaLab.

### ATmega328P and other AVR chips

1. Place the **ATmega328P**, from the **Microcontrollers** group. The pins are in the same places as on the real chip.
2. Connect **VCC** to 5 V and **GND** to ground. The chip does not run without power.
3. Click the chip and, in **Properties**, click **Program…** and choose the `.hex` or `.elf` file.
4. Check the **Clock**. It must match the one the program was built for (16 MHz on the Arduino Uno). You do not need to draw the crystal.
5. Choose **Interactive mode** and press **F5**.

![The chip selected, with its program in Properties](imagens/en/atmega328p-programa.png)

**Where does the `.hex` come from?** In Arduino IDE 2, use **Sketch → Export Compiled Binary**. The file appears in a `build` folder inside your sketch folder. Use the one **without** `with_bootloader` in its name.

| Arduino Uno pin | ATmega328P pin |
|---|---|
| D0 to D7 | PD0 to PD7 |
| D8 to D13 | PB0 to PB5 |
| A0 to A5 | PC0 to PC5 |

Also ready to use: ATmega328, 168P, 88P, 8, 16, 32, 644P, 1284P and 2560; ATtiny85, 84 and 2313.

The AVR simulator is our own, written from scratch from the datasheets, and comes inside the app.

**Do you want to simulate the clock too?** In **Properties → Clock source**, choose the internal oscillator, the crystal or an external signal, or type the low fuse you write to the chip. A new ATmega328P, with the fuse `0x62`, runs at 1 MHz, and so it does here. See the **ATmega328P with a crystal** example.

### ESP32

There are modules (powered with **3.3 V**) and boards (with **5 V** on the 5V pin) for the ESP32, ESP32-C3 and ESP32-S3. The program file is the `.bin`: in the Arduino IDE, the same **Export Compiled Binary**; in ESP-IDF, `build/<project name>.bin`, left inside the `build` folder.

> If you installed `PiscaLab.deb`, the ESP32 simulator is already there. If you built the code, run `make esp32` once.

| | ESP32 | ESP32-C3 | ESP32-S3 |
|---|---|---|---|
| Pins, PWM, analog reading, serial | yes | yes | yes |
| I²C displays and SPI screens | yes | yes | yes |
| HC-SR04, DHT11 and 4x4 keypad | yes | yes | yes |
| RGB LED on the board | no | yes | yes |
| Wi-Fi | turns on, finds no network | turns on, finds no network | the program stops |
| I²C modules and SD card | yes | yes | yes |
| Talking to another ESP32 or to an AVR | yes | yes | yes |
| Bluetooth | no | no | no |

### STM32 (Blue Pill)

The **Blue Pill board** takes **5 V** on its 5V pin, and the **STM32F103C8** chip by itself takes **3.3 V**. The program can be an `.elf`, `.hex` or `.bin`, from STM32CubeIDE or the Arduino IDE. USB, CAN and the other STM32 chips do not work yet.

### Serial monitor

Press **Ctrl+6** or double-click the chip. You read what the program writes, type to it and, in **Graph**, see the numbers as curves.

![The serial monitor with the graph](imagens/en/monitor-serial.png)

To name the curves, the program writes lines such as `pot:512,limit:300`. The **Serial monitor with the ATmega328P** example shows it all working.

### Built it again?

While the simulation runs in interactive mode, PiscaLab notices the new file and starts again with it in about 1 second. In the Arduino IDE, use **Export Compiled Binary** after each change.

What the program writes to the EEPROM of an AVR, or with `Preferences` on an ESP32, is still there the next time you **Run**. Save the project to keep this data. **Erase data**, in the chip properties, makes the memory like new.

### Two chips talking

Between AVR chips all three connections work, as on a real bench:

| Connection | How to wire the ATmega328P | Example |
|---|---|---|
| Serial | TX of one to RX of the other (PD1 to PD0) | **Two ATmega328P talking** |
| I²C | SDA to SDA (PC4), SCL to SCL (PC5) and a 4.7 kΩ resistor from each wire to 5 V | **Two ATmega328P on one I²C bus** |
| SPI | MOSI, MISO and SCK to the pins of the same name, and SS to an output of the master | **Two ATmega328P on SPI** |

Connect the **GND** of both to the same point as well. You can use more than two chips.

The **ESP32** talks over the wires too:

- **To another ESP32:** over serial. The **Two ESP32 boards talking** example shows how, with `Serial2` (RX on 16 and TX on 17).
- **To an AVR:** over serial, I²C or SPI. On I²C and SPI the ESP32 is always the master.
- **Voltage:** the ESP32 works at 3.3 V. On a real board, lower the 5 V TX of an Arduino with two resistors, 1 kΩ and 2 kΩ. The app warns you, but runs.

## Displays, joystick and motors

The ready-made examples show the wiring. The quickest way is to open one and change the program.

![16x2 LCD connected to an ATmega328P](imagens/en/atmega328p-lcd.png)

- **16x2 and 20x4 LCD:** with data wires or I²C. On the LCD with data wires, connect **RW** to ground and use a potentiometer on **V0** for the contrast.
- **128x64 OLED:** I²C or SPI, at 3.3 V or 5 V.
- **Color screens (TFT):** ILI9341, ST7735 and ST7789, over SPI at **3.3 V**. Connect the **LED** pin too: it is the backlight.
- **LED matrix:** 8x8 and 32x8, with the MAX7219, at 5 V.
- **7 segments:** 1 or 4 digits. Use resistors, as on a real bench.
- **I²C address:** it must be the same in the program and in the display properties. If it is not, the app tells you.

![Joystick moving two servos](imagens/en/joystick-servos.png)

Drag the joystick while the simulation is running. In **Properties → When released** you choose whether it returns to the center.

![ESP32 with a color screen](imagens/en/tela-colorida.png)

## Sensors, keypad and SD card

The program is the same one you use on the real board, Arduino libraries included. Run it and **drag the value on the drawing** of the sensor.

![Clock and weather station: two modules and the LCD on the same two wires](imagens/en/estacao-do-tempo.png)

| Part | What it does | Works with |
|---|---|---|
| HC-SR04 | distance | AVR and ESP32 |
| DHT11 | temperature and humidity | AVR and ESP32 |
| 4x4 keypad | hold a key with the mouse | AVR and ESP32 |
| BMP280, MPU6050, BH1750 | pressure, tilt and light, over I²C | AVR, STM32 and ESP32 |
| DS3231, 24C32 | clock and memory, over I²C | AVR, STM32 and ESP32 |
| SD card | the program writes and reads files, over SPI | AVR with SPI and ESP32 |

- The I²C modules already have their resistors. Connect SDA and SCL directly.
- On the ESP32, the ECHO pin of the HC-SR04 needs a divider: 1 kΩ in series and 2 kΩ to ground.
- **SD card:** after **Stop**, click the card to see the files, save them to your computer or add one of yours. The **ESP32 with BMP280 and SD card** example writes the temperature to a file.

## Printed circuit board (PCB)

The circuit becomes a board, in the same project file.

![The board of the blinking LED, finished](imagens/en/placa.png)

### Make your first board

1. Open the **ATmega328P blinking an LED** example and press **F6** (or click **Board (PCB)**). The yellow lines are the connections still missing.
2. Click **Make the board**. The app places the parts, draws the tracks and adjusts the size.
3. Look at the **Warnings** tab. Warnings never stop you from saving or exporting.
4. Press **F7** to see it in 3D. **F6** goes back to the circuit.

Did you change the circuit? Open the board again: the app says what came in and what went away.

### Do it by hand

| Action | How |
|---|---|
| Move, rotate, change side | drag, **R**, **F** |
| Draw a track | **W**, click a pin, the corners and the other pin |
| Change side in the middle of a track | **V** |
| Let the app finish the rest | **Route → Route what is missing** |

In the **Rules** tab you choose tracks on one side or both, the largest size, the shape of the board and the ground plane. The **Outline** button draws the edge with lines, arcs and circles, using the mouse or typed measurements.

### Match the real part

The holes have to match the part you bought.

- **Choose in 3D…**, in the properties, shows the shapes that part is sold in.
- If yours is not there, open the list of packages and use **Create or import…**, with the datasheet measurements or a `.kicad_mod` file from KiCad.
- Before having it made, print the board at real size and place the parts on the paper.

![The same board in 3D](imagens/en/placa-3d.png)

### Track width

In the **Current** tab, **Measure in the simulation** works out the width of each connection from the IPC-2221 standard, with a margin you choose. If a motor or another load will be connected outside the board, type its current.

### Export

| In **Export** | What for |
|---|---|
| **For the factory (Gerber, .zip)…** | uploading to the site of a board factory |
| **To make at home (PDF at real size)…** | transferring to the copper and etching |
| **To mill on a CNC (G-code)…** | machines with a GRBL controller, one file per tool |
| **Parts list (.csv)…** | buying the components |

To make it at home or mill it, first choose **At home** in the **Rules** tab: the tracks become wider.

> **Careful:** this is the first version with boards. The files were checked by programs, but not yet on a board that was manufactured or milled. Look at the drawing on the factory's site before you pay, and make a test board before ordering many.

### Connectors

The library has pin headers, a screw terminal, JST, ICSP, a DC jack, USB-C (power only) and an audio jack. The DC jack and the USB-C also **power the simulation**. On a real USB-C, put a 5.1 kΩ resistor from each CC pin to ground. The **Power supply board** example shows how to use them.

## Make your own components

What you create is kept in **My library**, only on your computer. Updating or removing PiscaLab does not touch it.

### Keep an adjusted part

Change the values of a component in the circuit and click **Save to my library…** in the panel.

### A diode or transistor from datasheet numbers

Open **File → Edit semiconductor model…** and choose a similar part. Type the datasheet values and watch the curve change. If the datasheet does not give a number, leave the field empty: the app uses the default and tells you.

![The semiconductor editor](imagens/en/semicondutor.png)

Finish with **Save as my component**. If the same part comes from another manufacturer or in another package, use **New variant**.

### From the datasheet PDF

1. Open **File → Read PDF datasheet…** and click **Open PDF…** to choose the file.
2. In the **1 · Table values** tab, check the type and part number, and tick the rows you want to use. Clicking a row shows where the number came from.
3. For a diode, in the **2 · Chart points** tab, mark the axes and click 3 or more points on the curve.
4. Click **Save to My library…** and give it a name.

The app only suggests: check the numbers before using them.

### A model from the manufacturer

**File → Import manufacturer model…** opens `.lib`, `.model`, `.cir` and `.txt` files downloaded from the manufacturer's site. Check which node each pin goes to. The polarity test warns you if a diode or bipolar transistor has its pins swapped.

### A whole chip or board

**File → Create component…** makes a part with any pins you like.

![The Create component window, with an ATmega328P board](imagens/en/criar-componente.png)

1. Give it a name.
2. Fill in the pin table. **Fill in…** brings the pins of the chip or of a board.
3. Choose how the part works: **Microcontroller**, **SPICE model**, **Digital** or **Circuit of other components**.
4. Look at the **Check** list. It only warns, it never blocks you.
5. Click **Save component**. **Export package (.zip)** makes a file to send to someone else.

### Organize the libraries

**File → Component libraries…** creates, imports, exports and turns libraries on or off. When the same part is in two of them, the one higher in the list is used.

## Theme and language

Choose them at the bottom left of the start screen, or in the **Preferences** menu. There are five themes (Dark, Light, Paper, Violet and High contrast) and three languages (Portuguese, English and Traditional Chinese). The change is immediate and does not affect the circuit.

## New version

The top right corner has the **Report a bug** button and the version you are using. When a new version comes out, the **Update to…** button appears there. It opens the page with what changed and the installer. Nothing is installed by itself, and your circuits and components stay where they are.

To know this, PiscaLab asks GitHub, once a day, which version is the latest. No data about you or the circuit goes with it. To turn it off, untick **Help → Tell me when there is a new version**.

## When something does not work

| What happens | What to check |
|---|---|
| The LED does not blink | The top bar is set to **SPICE mode**. Change it to **Interactive mode** |
| The chip does not run | VCC, GND or the program is missing. The app says which, in the drawing |
| The program runs too fast or too slow | The **Clock** is not the one the program was built for, or the fuse divides it by 8 |
| The LCD is dark or shows no text | **RW** to ground, contrast on **V0**, and the pins in the program |
| The I²C display shows nothing | Different address, or SDA and SCL swapped |
| The color screen is black or white | Black: no voltage on the **LED** pin. White: CS, DC, RST, clock or data on the wrong pin |
| The serial monitor shows wrong letters | The two sides use different speeds, or the clock is wrong |
| The ESP32 does not start | A module needs 3.3 V. If you built the code, run `make esp32` |
| I cannot move or delete parts | The simulation is running. Click **Stop** |
| The resistor got the wrong value | `M` is mega and `m` is milli; `10,000` means 10 |
| The simulation is slow | Lower the **Samples**, or use **Digital: Fast** if it is only logic |
| Signals show as X | Floating input, or a flip-flop that has not been reset yet |

## What it does not do yet

- **Board:** one or two sides, no cutouts in the middle and no DXF import.
- **Between chips:** serial, I²C and SPI work between AVR and ESP32, not on STM32. Two ESP32 talk only over serial.
- **ESP32:** no Bluetooth, no Wi-Fi network. On I²C and SPI it is always the master.
- **STM32:** only the F103, without USB or CAN.
- **AVR:** the bootloader does not run. Use the `.hex` without it.
- Making a curve from the datasheet chart works only for diodes.

PiscaLab is a new project. Check the results before relying on them for anything important.

## Shortcuts

| Action | Key |
|---|---|
| Run | F5 |
| Add component | A |
| Wire | W |
| Label | L |
| Rectangle · text | Q · T |
| Voltage probe · current probe | P · I |
| Move | M or drag |
| Rotate · mirror | R · X |
| Delete | Del |
| Copy · paste | Ctrl+C · Ctrl+V |
| Undo · redo | Ctrl+Z · Ctrl+Shift+Z |
| Select all | Ctrl+A |
| Cancel · back to select | Esc |
| Zoom · pan the view | mouse wheel · middle button |
| Fit to screen | F |
| New project · open · save | Ctrl+N · Ctrl+O · Ctrl+S |
| Export the schematic to PDF | Ctrl+P |
| Board (PCB) · 3D view | F6 · F7 |
| Next circuit · close the tab | Ctrl+Tab · Ctrl+W |
| Sidebar | Ctrl+1 |
| Properties | Ctrl+2 |
| Results | Ctrl+3 |
| Multimeter | Ctrl+4 |
| Basic parts | Ctrl+5 |
| Serial monitor | Ctrl+6 |
| List of shortcuts | F1 |

## Help make PiscaLab {.page}

PiscaLab was started by one person, and one person cannot do everything. If you like it, come and build it together with us. You do not need to be an expert.

### Without programming

- **Use it and tell us what happened.** A well-described bug already helps a lot.
- **Test it against your board.** Build the same circuit on the bench and in PiscaLab, and tell us if they differ.
- **Improve the texts.** Fix the translation or the manual, or start a new language.
- **Make components and examples** and share them with everyone.
- **Teach.** A video or a class using PiscaLab brings more people.

### Programming

The code is C++17 with Qt 6. These are the parts that need the most help:

| What is missing | For people who like |
|---|---|
| Chips talking to each other on STM32, and the ESP32 as a slave on I²C and SPI | embedded systems |
| Testing the Gerber and G-code files on a real board | making boards |
| Transistor curves from the datasheet | analog electronics |
| More chips, such as other STM32 and ESP32 models | microcontrollers, emulators |
| Board cutouts and outlines from DXF | algorithms, interfaces |

### How to start

1. On the project's GitHub page, open the **Issues** tab and say what you would like to do. This way two people do not do the same thing.
2. Copy the project to your account with **Fork**, download it and run `make all`.
3. Start with something small. Run `make ci` and send it with a **Pull request**.


## License and help {.page}

PiscaLab is free software, under the GPL-3.0 or later.

### Found a bug?

1. With the circuit open, go to **Help → Report a bug…** and tell us what happened and what you expected.
2. Untick what you do not want to show and click **Save package**. PiscaLab makes a `.zip` with the circuit, the chip program, the log and the version.
3. On the project's GitHub page, open **Issues → New issue**, pick the form in your language and drag the `.zip` into it. You need a GitHub account, which is free.

PiscaLab sends nothing by itself. Whatever you attach on GitHub is public, so do not send a program that has to stay secret.

Arduino, AVR, ESP32, STM32 and the other names mentioned are trademarks of their owners. PiscaLab is not connected with them.

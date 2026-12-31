// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#pragma once

#include "simc/core/Schematic.h"

namespace simc::ui {

// Built-in example circuits.
struct Examples {
    // RC circuit of telas/Imagem 1 and 9: 0-5 V / 20 Hz pulse, 1 kOhm, 10 uF,
    // with CH1 on Vin and CH2 on Vout.
    static Schematic rc();
    // 4-bit counter of telas/Imagem 4: 300 Hz clock, counter Q0..Q3,
    // Y = Q2·Q3 (AND gate) driving a LED. CLR comes from a switch at 0.
    static Schematic counter();
    // Supply board: 9 V from a DC jack, a 5 V regulator, an LED, and the 5 V
    // out on a pin header and on a screw terminal.
    static Schematic supplyBoard();
    // Digital blocks: logic switches in, LEDs and digits out.
    static Schematic adder();
    static Schematic decoder();
    static Schematic counter99();
    static Schematic bcdDisplay();
    // Series circuit of telas/Imagem 2: 9 V, R1 = 1 kOhm, R2 = 2 kOhm, an
    // ammeter in series (AM1) and a voltmeter across R2 (VM1).
    static Schematic meters();
    // Phase 8: ATmega328P with a 5 V supply and an LED (220 Ω) on PB5,
    // running `program` (the pisca-led.hex of the basic library).
    static Schematic blink(const std::string& program);
    // Same chip with a push button from PD2 (D2) to ground, running
    // botao-led.hex: the LED lights while the button is held.
    static Schematic button(const std::string& program);
    // The chip with its crystal and the two capacitors, and a button.
    static Schematic crystal(const std::string& program);
    // Same chip with a potentiometer on PC0 (A0), running monitor-serial.hex:
    // it writes the reading, and the number typed is when the LED lights.
    static Schematic serialMonitor(const std::string& program);
    // Two ATmega328P with TX and RX crossed: U1 sends its potentiometer
    // (conversa-envia.hex), U2 sets an LED and answers (conversa-recebe.hex).
    static Schematic twoChipsSerial(const std::string& sender, const std::string& receiver);
    // Two ATmega328P on one I2C bus: U1 sends its potentiometer to U2, which
    // sets an LED, and reads the button of U2 (i2c-mestre and i2c-escravo.hex).
    static Schematic twoChipsI2c(const std::string& master, const std::string& slave);
    // The same over SPI (spi-mestre and spi-escravo.hex).
    static Schematic twoChipsSpi(const std::string& master, const std::string& slave);
    // A potentiometer written to an SD card (registrador-sd.hex).
    static Schematic dataLogger(const std::string& program);
    // Clock, pressure and LCD on one I2C bus (estacao-i2c.hex).
    static Schematic weatherStation(const std::string& program);
    // Accelerometer and OLED on one I2C bus (nivel-mpu.hex).
    static Schematic bubbleLevel(const std::string& program);
    // Joystick on PC0 (X), PC1 (Y) and PD2 (button) setting two servos, on
    // PB1 (X) and PB2 (Y), running joystick-servos.hex.
    static Schematic joystickServos(const std::string& program);
    // ATtiny85 blinking an LED on PB0, powered by a +5V power terminal.
    // 4 digits of 7 segments, one resistor per segment (contador-7seg.hex).
    static Schematic sevenSegments(const std::string& program);
    // Text LCD on the pins, with a potentiometer for the contrast (lcd-paralelo.hex).
    static Schematic lcdParallel(const std::string& program);
    // All 16 pins in use: 8 data wires, and RW on the chip (lcd-16-pinos.hex).
    static Schematic lcdAllPins(const std::string& program);
    // The same LCD with the I2C adapter: two wires (lcd-i2c.hex).
    static Schematic lcdI2c(const std::string& program);
    // OLED on an ATmega328P (oled-i2c.hex) and on an ESP32 board (oled-i2c.bin).
    static Schematic oled(const std::string& program);
    static Schematic esp32Oled(const std::string& program);
    // LED matrix (matriz-texto.hex) and colour screen (tft-bola.hex) on an
    // ATmega328P, and a bigger screen on an ESP32 board (tft-medidor.bin).
    static Schematic ledMatrix(const std::string& program);
    static Schematic colourScreen(const std::string& program);
    static Schematic esp32Screen(const std::string& program);
    static Schematic tiny85(const std::string& program);
    // ESP32-WROOM-32 module blinking an LED on GPIO2, on 3,3 V.
    static Schematic esp32(const std::string& program);
    // ESP32 board on 5 V with an LED on GPIO2.
    static Schematic esp32Led(const std::string& program);
    // The same with a potentiometer on GPIO34.
    static Schematic esp32Pot(const std::string& program);
    // Modules: an HC-SR04 with an LED, a DHT11 with an I2C LCD and a keypad
    // with a password on the ATmega328P; both sensors on the ESP32 board.
    static Schematic distance(const std::string& program);
    static Schematic climate(const std::string& program);
    static Schematic keypad(const std::string& program);
    static Schematic esp32Sensors(const std::string& program);
    // Two boards that send each other the state of their button (the same program).
    static Schematic twoEsp32Serial(const std::string& program);
    // BMP280 (I2C) and SD card (SPI): a line per second in dados.csv.
    static Schematic esp32Logger(const std::string& program);
    // ESP32-C3 board: a button changes the colour of the RGB LED on it.
    static Schematic esp32c3Button(const std::string& program);
    // Small ESP32-C3 board blinking its own LED: only the supply is wired.
    static Schematic esp32c3Mini(const std::string& program);
    // ESP32-S3 board: a potentiometer chooses the colour of its RGB LED.
    static Schematic esp32s3Pot(const std::string& program);
    // Blue Pill (STM32F103C8): its own LED, a potentiometer that sets the
    // brightness of an LED, and an OLED.
    static Schematic bluePill(const std::string& program);
    static Schematic bluePillPot(const std::string& program);
    static Schematic bluePillOled(const std::string& program);
};

} // namespace simc::ui

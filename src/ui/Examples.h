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
    static Schematic tiny85(const std::string& program);
    // ESP32-WROOM-32 module blinking an LED on GPIO2, on 3,3 V.
    static Schematic esp32(const std::string& program);
    // ESP32 board on 5 V: a potentiometer sets the brightness of the LED.
    static Schematic esp32Pot(const std::string& program);
    // ESP32-C3 board: a button changes the colour of the RGB LED on it.
    static Schematic esp32c3Button(const std::string& program);
    // Small ESP32-C3 board blinking its own LED: only the supply is wired.
    static Schematic esp32c3Mini(const std::string& program);
    // ESP32-S3 board: a potentiometer chooses the colour of its RGB LED.
    static Schematic esp32s3Pot(const std::string& program);
};

} // namespace simc::ui

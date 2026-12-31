// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "Examples.h"

#include "simc/core/AvrClock.h"
#include "simc/core/BoxPart.h"
#include "simc/core/ComponentFactory.h"

#include <algorithm>

namespace simc::ui {

Schematic Examples::rc() {
    Schematic s;
    s.addPart(ComponentFactory::create("vpulse", "V1"), {{0, 0}});
    s.addPart(ComponentFactory::create("resistor", "R1"), {{10, -10}});
    s.addPart(ComponentFactory::create("capacitor", "C1"), {{20, 0}, 1});
    s.addPart(ComponentFactory::create("ground", "GND"), {{10, 10}});
    s.addWire({{0, -4}, {0, -10}, {7, -10}});
    s.addWire({{13, -10}, {20, -10}, {20, -3}});
    s.addWire({{20, 3}, {20, 10}, {0, 10}, {0, 4}});
    s.addLabel({4, -10}, "Vin");
    s.addLabel({17, -10}, "Vout");
    s.addProbe({0, ProbeKind::Voltage, {0, -7}, {}});
    s.addProbe({0, ProbeKind::Voltage, {20, -6}, {}});
    return s;
}

namespace {
// Reset button as on a bench: it brings +5 V to `node` while pressed, and a
// 10 kΩ resistor to ground keeps `node` at 0 the rest of the time. The button
// goes to the left of the node; the resistor is up to the caller.
void addResetButton(Schematic& s, GridPoint node) {
    const int x = node.x - 6;
    s.addPart(ComponentFactory::create("button", "RESET"), {{x, node.y}}); // (x-3, y) (x+3, y)
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{x - 6, node.y - 2}});
    s.addWire({{x - 6, node.y - 2}, {x - 6, node.y}, {x - 3, node.y}});
    s.addWire({{x + 3, node.y}, node});
}
std::unique_ptr<Component> resistor(const std::string& reference, double ohms) {
    auto r = ComponentFactory::create("resistor", reference);
    r->setParameter("value", ohms);
    return r;
}
} // namespace

Schematic Examples::supplyBoard() {
    Schematic s;
    s.addPart(ComponentFactory::create("conn-dc", "J1"), {{0, 0}});      // + (4,-2) SW (4,0) - (4,2)
    auto input = ComponentFactory::create("ecap", "C1");                 // + on top once turned
    s.addPart(std::move(input), {{10, 3}, 1});                           // (10,0) (10,6)
    s.addPart(ComponentFactory::create("regulator", "U1"), {{18, -2}}); // IN (14,-2) GND (18,1) OUT (22,-2)
    auto output = ComponentFactory::create("ecap", "C2");
    output->setParameter("value", 10e-6);
    s.addPart(std::move(output), {{25, 3}, 1});                          // (25,0) (25,6)
    s.addPart(resistor("R1", 330.0), {{31, 1}, 1});                      // (31,-2) (31,4)
    s.addPart(ComponentFactory::create("led", "D1"), {{31, 9}, 1});      // A (31,6) K (31,12)
    auto pins = ComponentFactory::create("conn-header", "J2");
    pins->setParameter("pins", 4.0);
    s.addPart(std::move(pins), {{41, -2}});                              // (39,-2) (39,0) (39,2) (39,4)
    s.addPart(ComponentFactory::create("conn-screw", "J3"), {{41, 10}}); // (39,10) (39,12)
    s.addPart(ComponentFactory::create("ground", "GND"), {{18, 16}});
    s.addWire({{4, -2}, {10, -2}});
    s.addWire({{10, -2}, {14, -2}});
    s.addWire({{10, -2}, {10, 0}});
    s.addWire({{4, 2}, {6, 2}, {6, 14}, {10, 14}});
    s.addWire({{10, 6}, {10, 14}});
    s.addWire({{10, 14}, {18, 14}});
    s.addWire({{18, 1}, {18, 14}});
    s.addWire({{18, 14}, {18, 16}});
    s.addWire({{18, 14}, {25, 14}});
    s.addWire({{25, 6}, {25, 14}});
    s.addWire({{25, 14}, {31, 14}});
    s.addWire({{31, 12}, {31, 14}});
    s.addWire({{31, 4}, {31, 6}});
    // 5 V: pins 1 and 2 of the header, and the upper screw.
    s.addWire({{22, -2}, {25, -2}});
    s.addWire({{25, -2}, {25, 0}});
    s.addWire({{25, -2}, {31, -2}});
    s.addWire({{31, -2}, {39, -2}});
    s.addWire({{39, -2}, {41, -2}});
    s.addWire({{39, -2}, {39, 0}});
    s.addWire({{39, 0}, {41, 0}});
    s.addWire({{39, 0}, {39, 10}, {41, 10}});
    // Ground: the other two.
    s.addWire({{31, 14}, {37, 14}});
    s.addWire({{37, 14}, {37, 12}});
    s.addWire({{37, 12}, {41, 12}});
    s.addWire({{37, 12}, {37, 4}});
    s.addWire({{37, 4}, {41, 4}});
    s.addWire({{37, 4}, {37, 2}, {41, 2}});
    s.addLabel({8, -2}, "Vin");
    s.addLabel({28, -2}, "Vout");
    s.addProbe({0, ProbeKind::Voltage, {11, -2}, {}});
    s.addProbe({0, ProbeKind::Voltage, {36, -2}, {}});
    return s;
}

Schematic Examples::counter() {
    Schematic s;
    auto clk = ComponentFactory::create("clock", "CLK1");
    clk->setParameter("frequency", 2.0);
    s.addPart(std::move(clk), {{0, 0}});                                  // out (4,0)
    s.addPart(ComponentFactory::create("counter4", "U1"), {{12, 2}});     // CLK (7,0) CLR (7,4) Q0..Q3 (17,-1..5)
    addResetButton(s, {3, 10});
    s.addPart(resistor("R1", 10e3), {{3, 14}, 1});                        // (3,11) (3,17)
    s.addPart(ComponentFactory::create("ground", "GND"), {{3, 18}});
    s.addPart(ComponentFactory::create("and2", "U2"), {{26, 4}});         // A (22,3) B (22,5) Y (30,4)
    s.addPart(resistor("R2", 330.0), {{35, 4}});                          // (32,4) (38,4)
    s.addPart(ComponentFactory::create("led", "D1"), {{43, 4}});          // A (40,4) K (46,4)
    s.addPart(ComponentFactory::create("ground", "GND"), {{48, 7}});
    s.addWire({{4, 0}, {7, 0}});
    s.addWire({{3, 10}, {3, 4}, {7, 4}});
    s.addWire({{3, 10}, {3, 11}});
    s.addWire({{3, 17}, {3, 18}});
    s.addWire({{17, -1}, {20, -1}});
    s.addWire({{17, 1}, {20, 1}});
    s.addWire({{17, 3}, {22, 3}});
    s.addWire({{17, 5}, {22, 5}});
    s.addWire({{30, 4}, {32, 4}});
    s.addWire({{38, 4}, {40, 4}});
    s.addWire({{46, 4}, {48, 4}, {48, 7}});
    s.addLabel({5, 0}, "CLK");
    s.addLabel({4, 4}, "CLR");
    s.addLabel({20, -1}, "Q0");
    s.addLabel({20, 1}, "Q1");
    s.addLabel({19, 3}, "Q2");
    s.addLabel({19, 5}, "Q3");
    s.addLabel({31, 4}, "Y");
    return s;
}

namespace {
// Switches 4 apart in a column at x = -20, each one wired to its pin of a
// block at (0,0) whose left pins are at x = -5, 2 apart. `first`: height of the
// first pin. Wires bend closer to the block the further they come from.
void addInputs(Schematic& s, const std::vector<std::string>& names, int value, int first) {
    const int count = int(names.size()), middle = (count - 1) / 2;
    for (int i = 0; i < count; ++i) {
        const int pin = first + 2 * i, at = first + 2 * middle + 4 * (i - middle);
        auto sw = ComponentFactory::create("lswitch", "SW" + std::to_string(i + 1));
        sw->setParameter("state", (value >> i) & 1);
        s.addPart(std::move(sw), {{-20, at}}); // out (-17, at)
        const int bend = -6 - 2 * (1 + (i < middle ? i : count - 1 - i));
        if (at == pin) s.addWire({{-17, at}, {-5, pin}});
        else s.addWire({{-17, at}, {bend, at}, {bend, pin}, {-5, pin}});
        s.addLabel({-15, at}, names[size_t(i)]);
    }
}

// Logic digit with its pins (Q0 to Q3) on the wires that leave x = 5 at the
// heights y, y + 2, y + 4 and y + 6; x is the pin of Q0, below the digit.
void addDigit(Schematic& s, const std::string& ref, int x, int y, int pinsAt) {
    s.addPart(ComponentFactory::create("lhex", ref), {{x + 3, pinsAt - 6}});
    for (int i = 0; i < 4; ++i) s.addWire({{5, y + 2 * i}, {x + 2 * i, y + 2 * i}, {x + 2 * i, pinsAt}});
}
} // namespace

Schematic Examples::adder() {
    Schematic s;
    s.addPart(ComponentFactory::create("add4", "U1"), {{0, 0}}); // A0..B3 (-5,-8..6), S0..S3 (5,-4..2), CO (5,4)
    addInputs(s, {"A0", "A1", "A2", "A3", "B0", "B1", "B2", "B3"}, 5 | 3 << 4, -8);
    s.addPart(ComponentFactory::create("ground", "GND"), {{-5, 10}}); // no carry comes in: CI (-5,8) at 0
    s.addWire({{-5, 8}, {-5, 10}});
    addDigit(s, "DS1", 12, -4, -8);
    s.addPart(ComponentFactory::create("lled", "LED1"), {{25, 4}});
    s.addWire({{5, 4}, {22, 4}});
    for (int i = 0; i < 4; ++i) s.addLabel({7, -4 + 2 * i}, "S" + std::to_string(i));
    s.addLabel({7, 4}, "CO");
    return s;
}

Schematic Examples::decoder() {
    Schematic s;
    s.addPart(ComponentFactory::create("dec3to8", "U1"), {{0, 0}}); // Y0..Y7 (5,-7..7)
    addInputs(s, {"A0", "A1", "A2", "E"}, 5, -3);
    for (int i = 0; i < 8; ++i) {
        const int pin = -7 + 2 * i, at = -14 + 4 * i, bend = 8 + 2 * std::min(i, 7 - i);
        s.addPart(ComponentFactory::create("lled", "LED" + std::to_string(i)), {{23, at}});
        s.addWire({{5, pin}, {bend, pin}, {bend, at}, {20, at}});
        s.addLabel({17, at}, "Y" + std::to_string(i));
    }
    return s;
}

// Units below and tens above, so that the digits read from left to right.
Schematic Examples::counter99() {
    Schematic s;
    auto clk = ComponentFactory::create("clock", "CLK1");
    clk->setParameter("frequency", 5.0);
    s.addPart(ComponentFactory::create("cntbcd", "U2"), {{0, 0}});   // CLK (-5,-1), CLR (-5,1), Q0..Q3 (5,-4..2), CO (5,4)
    s.addPart(ComponentFactory::create("cntbcd", "U1"), {{0, 24}});  // CLK (-5,23), CLR (-5,25), Q0..Q3 (5,20..26), CO (5,28)
    s.addPart(std::move(clk), {{-17, 23}});                          // out (-13,23)
    s.addWire({{-13, 23}, {-5, 23}});
    s.addWire({{5, 28}, {8, 28}, {8, 33}, {-23, 33}, {-23, -1}, {-5, -1}}); // 9 -> 0 clocks the tens
    // One button clears both.
    addResetButton(s, {-8, 11});
    s.addWire({{-8, 11}, {-8, 1}, {-5, 1}});
    s.addWire({{-8, 11}, {-8, 25}, {-5, 25}});
    s.addPart(resistor("R1", 10e3), {{-1, 11}});                     // (-4,11) (2,11)
    s.addPart(ComponentFactory::create("ground", "GND"), {{4, 12}});
    s.addWire({{-8, 11}, {-4, 11}});
    s.addWire({{2, 11}, {4, 11}, {4, 12}});
    addDigit(s, "DS2", 12, -4, -8);
    addDigit(s, "DS1", 22, 20, -8);
    s.addLabel({-12, 23}, "CLK");
    s.addLabel({-8, 6}, "CLR");
    for (int i = 0; i < 4; ++i) s.addLabel({7, 20 + 2 * i}, "U" + std::to_string(i));
    for (int i = 0; i < 4; ++i) s.addLabel({7, -4 + 2 * i}, "D" + std::to_string(i));
    return s;
}

Schematic Examples::bcdDisplay() {
    Schematic s;
    s.addPart(ComponentFactory::create("bcd7seg", "U1"), {{0, 0}}); // a..g (5,-6..6)
    addInputs(s, {"A0", "A1", "A2", "A3"}, 7, -3);
    for (int i = 0; i < 7; ++i) {
        const int pin = -6 + 2 * i, at = -12 + 4 * i, bend = 8 + 2 * std::min(i, 6 - i);
        s.addPart(resistor("R" + std::to_string(i + 1), 330.0), {{20, at}}); // (17,at) (23,at)
        if (at == pin) s.addWire({{5, pin}, {17, at}});
        else s.addWire({{5, pin}, {bend, pin}, {bend, at}, {17, at}});
    }
    // Pins of the display: g f COM2 a b on top (y = -9), e d COM1 c dp under it
    // (y = 9), from x = 46 to 54. One wire for each resistor, a to g.
    s.addPart(ComponentFactory::create("seg7", "DS1"), {{50, 0}});
    s.addWire({{23, -12}, {52, -12}, {52, -9}});
    s.addWire({{23, -8}, {26, -8}, {26, -14}, {54, -14}, {54, -9}});
    s.addWire({{23, -4}, {34, -4}, {34, 13}, {52, 13}, {52, 9}});
    s.addWire({{23, 0}, {36, 0}, {36, 12}, {48, 12}, {48, 9}});
    s.addWire({{23, 4}, {38, 4}, {38, 11}, {46, 11}, {46, 9}});
    s.addWire({{23, 8}, {30, 8}, {30, -11}, {48, -11}, {48, -9}});
    s.addWire({{23, 12}, {32, 12}, {32, -10}, {46, -10}, {46, -9}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{50, 16}});
    s.addWire({{50, 9}, {50, 16}});
    return s;
}

namespace {
// What a real ATmega328P needs besides VCC and GND on the left: the other
// ground, the supply of the analog side (AVCC) and RESET held high. The chip is
// at the origin: GND (9,-1), AVCC (9,3), RESET (-9,-13).
void addPart(Schematic& s, const char* kind, const char* ref, GridPoint at, int rotation = 0) {
    s.addPart(ComponentFactory::create(kind, ref), {at, rotation});
}

void addAtmegaSupport(Schematic& s) {
    s.addPart(ComponentFactory::create("ground", "GND"), {{11, -1}, 3});
    s.addWire({{9, -1}, {11, -1}});
    s.addPart(ComponentFactory::create("vterm", "VCC1"), {{11, 3}, 1});
    s.addWire({{9, 3}, {11, 3}});
    s.addPart(resistor("R10", 10e3), {{-12, -17}, 1}); // (-12,-20) (-12,-14)
    s.addWire({{-9, -13}, {-12, -13}, {-12, -14}});
    s.addPart(ComponentFactory::create("vterm", "VCC2"), {{-12, -21}});
    s.addWire({{-12, -20}, {-12, -21}});
}
} // namespace

// The ATmega328P is drawn like its PDIP-28 package: VCC is pin 7 at (-9,-1),
// GND pin 8 at (-9,1), PD2 pin 4 at (-9,-7) and PB5 pin 19 at (9,5).
Schematic Examples::blink(const std::string& program) {
    Schematic s;
    auto chip = std::make_unique<BoxPart>("U1", atmega328pDefinition());
    chip->setProgram(program);
    s.addPart(std::move(chip), {{0, 0}});
    auto v1 = ComponentFactory::create("vdc", "V1");
    v1->setParameter("dc", 5.0);
    s.addPart(std::move(v1), {{-20, 3}});                                 // + (-20,-1), - (-20,7)
    auto r1 = ComponentFactory::create("resistor", "R1");
    r1->setParameter("value", 220.0);
    s.addPart(std::move(r1), {{24, 5}});                                  // (21,5) (27,5)
    s.addPart(ComponentFactory::create("led", "D1"), {{32, 5}});          // A (29,5) K (35,5)
    s.addPart(ComponentFactory::create("ground", "GND"), {{-20, 19}});
    s.addWire({{-20, -1}, {-9, -1}});
    s.addWire({{-20, 7}, {-20, 19}});
    s.addWire({{-9, 1}, {-13, 1}, {-13, 19}, {-20, 19}});
    s.addWire({{9, 5}, {21, 5}});
    s.addWire({{27, 5}, {29, 5}});
    s.addWire({{35, 5}, {38, 5}, {38, 19}, {-13, 19}});
    addAtmegaSupport(s);
    s.addLabel({18, 5}, "D13");
    return s;
}

Schematic Examples::button(const std::string& program) {
    Schematic s = blink(program);
    s.addPart(ComponentFactory::create("button", "S1"), {{-15, -7}});     // (-18,-7) (-12,-7)
    s.addPart(ComponentFactory::create("ground", "GND"), {{-24, -4}});
    s.addWire({{-12, -7}, {-9, -7}});
    s.addWire({{-18, -7}, {-24, -7}, {-24, -4}});
    s.addLabel({-10, -7}, "D2");
    return s;
}

// On the PDIP-28 symbol: PD2 (-9,-7), VCC (-9,-1), GND (-9,1), XTAL1 (-9,3),
// XTAL2 (-9,5) and PB5 (9,5).
Schematic Examples::crystal(const std::string& program) {
    Schematic s;
    BoxDefinition def = atmega328pDefinition();
    setLowFuse(def, 0xFF); // crystal of 8 to 16 MHz, not divided
    auto chip = std::make_unique<BoxPart>("U1", def);
    chip->setProgram(program);
    s.addPart(std::move(chip), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-12, -3}});
    s.addWire({{-9, -1}, {-12, -1}, {-12, -3}});
    const auto ground = [&](GridPoint at) { s.addPart(ComponentFactory::create("ground", "GND"), {at}); };
    ground({-21, 3});
    s.addWire({{-9, 1}, {-21, 1}, {-21, 3}});
    s.addPart(ComponentFactory::create("crystal", "Y1"), {{-17, 12}, 1}); // (-17,9) (-17,15)
    s.addWire({{-9, 3}, {-17, 3}, {-17, 9}});
    s.addWire({{-9, 5}, {-11, 5}, {-11, 15}, {-17, 15}});
    for (int i : {0, 1}) {
        auto c = ComponentFactory::create("capacitor", "C" + std::to_string(i + 1));
        c->setParameter("value", 22e-12);
        s.addPart(std::move(c), {{-23, 9 + 6 * i}}); // (-26,y) (-20,y)
        s.addWire({{-17, 9 + 6 * i}, {-20, 9 + 6 * i}});
    }
    s.addWire({{-26, 9}, {-26, 18}});
    ground({-26, 18});
    s.addPart(ComponentFactory::create("button", "S1"), {{-15, -7}}); // (-18,-7) (-12,-7)
    s.addWire({{-12, -7}, {-9, -7}});
    s.addWire({{-18, -7}, {-24, -7}, {-24, -4}});
    ground({-24, -4});
    auto r1 = ComponentFactory::create("resistor", "R1");
    r1->setParameter("value", 220.0);
    s.addPart(std::move(r1), {{24, 5}});
    s.addPart(ComponentFactory::create("led", "D1"), {{32, 5}}); // A (29,5) K (35,5)
    s.addWire({{9, 5}, {21, 5}});
    s.addWire({{27, 5}, {29, 5}});
    s.addWire({{35, 5}, {38, 5}, {38, 8}});
    ground({38, 8});
    addAtmegaSupport(s);
    return s;
}

// A potentiometer on PC0 (9,-3), above the wire of the LED.
Schematic Examples::serialMonitor(const std::string& program) {
    Schematic s = blink(program);
    s.addPart(ComponentFactory::create("potentiometer", "RV1"), {{24, -12}, 1}); // (24,-15) (24,-9), wiper (27,-12)
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{24, -18}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{24, -6}});
    s.addWire({{24, -18}, {24, -15}});
    s.addWire({{24, -9}, {24, -6}});
    s.addWire({{27, -12}, {30, -12}, {30, -3}, {9, -3}});
    s.addLabel({12, -3}, "A0");
    return s;
}

// On the PDIP-28 symbol: PD2 (-9,-7), VCC (-9,-1), GND (-9,1), PC1 (9,-5),
// PC0 (9,-3), PB2 (9,11) and PB1 (9,13).
Schematic Examples::joystickServos(const std::string& program) {
    Schematic s;
    auto chip = std::make_unique<BoxPart>("U1", atmega328pDefinition());
    chip->setProgram(program);
    s.addPart(std::move(chip), {{0, 0}});
    int supplies = 0;
    auto supply = [&](GridPoint at) { s.addPart(ComponentFactory::create("vterm", "VT" + std::to_string(++supplies)), {at}); };
    auto ground = [&](GridPoint at) { s.addPart(ComponentFactory::create("ground", "GND"), {at}); };
    supply({-12, -3});
    s.addWire({{-9, -1}, {-12, -1}, {-12, -3}});
    ground({-12, 3});
    s.addWire({{-9, 1}, {-12, 1}, {-12, 3}});
    addAtmegaSupport(s);
    // Joystick pins at x = 22: GND -17, +5V -15, VRx -13, VRy -11, SW -9. It
    // stays where the mouse leaves it, to park the servos in a position.
    auto stick = ComponentFactory::create("joystick", "JS1");
    stick->setParameter("release", 1.0);
    s.addPart(std::move(stick), {{28, -13}});
    ground({14, -15});
    s.addWire({{22, -17}, {14, -17}, {14, -15}});
    supply({19, -20});
    s.addWire({{22, -15}, {19, -15}, {19, -20}});
    s.addWire({{22, -13}, {17, -13}, {17, -3}, {9, -3}});
    s.addWire({{22, -11}, {14, -11}, {14, -5}, {9, -5}});
    s.addWire({{22, -9}, {20, -9}, {20, 21}, {-16, 21}, {-16, -7}, {-9, -7}});
    // Servo pins at x = 26: V+, GND and SIG, 2 apart.
    auto servo = [&](const char* ref, int y) {
        s.addPart(ComponentFactory::create("servo", ref), {{30, y}});
        supply({23, y - 4});
        s.addWire({{26, y - 2}, {23, y - 2}, {23, y - 4}});
        ground({24, y});
        s.addWire({{26, y}, {24, y}});
    };
    servo("M2", 3);
    servo("M1", 16);
    s.addWire({{9, 13}, {15, 13}, {15, 18}, {26, 18}});
    s.addWire({{9, 11}, {15, 11}, {15, 5}, {26, 5}});
    s.addLabel({11, -3}, "VRx");
    s.addLabel({11, -5}, "VRy");
    s.addLabel({17, 18}, "servoX");
    s.addLabel({17, 5}, "servoY");
    return s;
}

namespace {

// ATmega328P (PDIP-28) with supply and ground, at the origin. Its pins: VCC
// (-9,-1), GND (-9,1); on the right from the top PC5 (9,-13) to PC0 (9,-3) and
// PB5 (9,5) to PB1 (9,13), 2 apart.
void addAtmega(Schematic& s, const std::string& program) {
    auto chip = std::make_unique<BoxPart>("U1", atmega328pDefinition());
    chip->setProgram(program);
    s.addPart(std::move(chip), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-12, -3}});
    s.addWire({{-9, -1}, {-12, -1}, {-12, -3}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-12, 3}});
    s.addWire({{-9, 1}, {-12, 1}, {-12, 3}});
    addAtmegaSupport(s);
}

// The same for a circuit with two chips: `ref` at (x, 0), with what it needs.
// Mirrored, the pins of the left (PD0 (9,-11), PD1 (9,-9)...) go to the right,
// where the other chip is.
void addAtmegaAt(Schematic& s, const std::string& ref, int x, bool mirrored, const std::string& program) {
    const int side = mirrored ? -1 : 1;
    const auto at = [&](int px, int py) { return GridPoint{x + side * px, py}; };
    auto chip = std::make_unique<BoxPart>(ref, atmega328pDefinition());
    chip->setProgram(program);
    s.addPart(std::move(chip), {{x, 0}, 0, mirrored});
    const std::string n = ref.substr(1);
    s.addPart(ComponentFactory::create("vterm", "VCC" + n + "1"), {at(-12, -3)});
    s.addWire({at(-9, -1), at(-12, -1), at(-12, -3)});
    s.addPart(ComponentFactory::create("ground", "GND"), {at(-12, 3)});
    s.addWire({at(-9, 1), at(-12, 1), at(-12, 3)});
    s.addPart(ComponentFactory::create("ground", "GND"), {at(11, -1), mirrored ? 1 : 3});
    s.addWire({at(9, -1), at(11, -1)});
    s.addPart(ComponentFactory::create("vterm", "VCC" + n + "2"), {at(11, 3), mirrored ? 3 : 1});
    s.addWire({at(9, 3), at(11, 3)});
    s.addPart(resistor("R" + n + "0", 10e3), {at(-12, -17), 1}); // RESET held high
    s.addWire({at(-9, -13), at(-12, -13), at(-12, -14)});
    s.addPart(ComponentFactory::create("vterm", "VCC" + n + "3"), {at(-12, -21)});
    s.addWire({at(-12, -20), at(-12, -21)});
}

} // namespace

// U1 is mirrored, to have its serial pins face the ones of U2.
Schematic Examples::twoChipsSerial(const std::string& sender, const std::string& receiver) {
    Schematic s;
    addAtmegaAt(s, "U1", 0, true, sender);
    addAtmegaAt(s, "U2", 50, false, receiver);
    // TX of each one on the RX of the other.
    s.addWire({{9, -9}, {24, -9}, {24, -11}, {41, -11}});
    s.addWire({{9, -11}, {20, -11}, {20, -6}, {30, -6}, {30, -9}, {41, -9}});
    s.addLabel({15, -9}, "TX1");
    s.addLabel({36, -9}, "TX2");
    s.addPart(ComponentFactory::create("potentiometer", "RV1"), {{-22, -12}, 1, true}); // (-22,-15) (-22,-9), wiper (-19,-12)
    s.addPart(ComponentFactory::create("vterm", "VCC1"), {{-22, -18}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-22, -6}});
    s.addWire({{-22, -18}, {-22, -15}});
    s.addWire({{-22, -9}, {-22, -6}});
    s.addWire({{-19, -12}, {-15, -12}, {-15, -3}, {-9, -3}});
    // The answer lights D1; what arrived sets how bright D2 is.
    s.addPart(resistor("R1", 220.0), {{-21, 5}});                    // (-24,5) (-18,5)
    s.addPart(ComponentFactory::create("led", "D1"), {{-29, 5}, 2}); // A (-26,5) K (-32,5)
    s.addPart(ComponentFactory::create("ground", "GND"), {{-35, 8}});
    s.addWire({{-9, 5}, {-18, 5}});
    s.addWire({{-24, 5}, {-26, 5}});
    s.addWire({{-32, 5}, {-35, 5}, {-35, 8}});
    s.addPart(resistor("R2", 220.0), {{67, 13}});                 // (64,13) (70,13)
    s.addPart(ComponentFactory::create("led", "D2"), {{75, 13}}); // A (72,13) K (78,13)
    s.addPart(ComponentFactory::create("ground", "GND"), {{81, 16}});
    s.addWire({{59, 13}, {64, 13}});
    s.addWire({{70, 13}, {72, 13}});
    s.addWire({{78, 13}, {81, 13}, {81, 16}});
    return s;
}

// U2 is mirrored, to have its I2C pins (PC5 at y = -13, PC4 at -11) face U1.
Schematic Examples::twoChipsI2c(const std::string& master, const std::string& slave) {
    Schematic s;
    addAtmegaAt(s, "U1", 0, false, master);
    addAtmegaAt(s, "U2", 60, true, slave);
    s.addWire({{9, -13}, {27, -13}});
    s.addWire({{27, -13}, {51, -13}});
    s.addWire({{9, -11}, {33, -11}});
    s.addWire({{33, -11}, {51, -11}});
    s.addLabel({15, -13}, "SCL");
    s.addLabel({15, -11}, "SDA");
    // The pull-up resistors of the bus.
    s.addPart(resistor("R1", 4.7e3), {{27, -18}, 1}); // (27,-21) (27,-15)
    s.addPart(resistor("R2", 4.7e3), {{33, -18}, 1});
    addPart(s, "vterm", "VCC1", {27, -22});
    addPart(s, "vterm", "VCC2", {33, -22});
    s.addWire({{27, -21}, {27, -22}});
    s.addWire({{33, -21}, {33, -22}});
    s.addWire({{27, -15}, {27, -13}});
    s.addWire({{33, -15}, {33, -11}});
    // The potentiometer of the master, and the LED for the button of the other.
    s.addPart(ComponentFactory::create("potentiometer", "RV1"), {{26, -1}, 3}); // (26,-4) (26,2), wiper (23,-1)
    addPart(s, "vterm", "VCC3", {26, -6});
    addPart(s, "ground", "GND", {26, 3});
    s.addWire({{26, -6}, {26, -4}});
    s.addWire({{26, 2}, {26, 3}});
    s.addWire({{23, -1}, {18, -1}, {18, -3}, {9, -3}});
    s.addPart(resistor("R3", 220.0), {{21, 11}}); // (18,11) (24,11)
    addPart(s, "led", "D1", {30, 11});           // A (27,11) K (33,11)
    addPart(s, "ground", "GND", {36, 13});
    s.addWire({{9, 5}, {16, 5}, {16, 11}, {18, 11}});
    s.addWire({{24, 11}, {27, 11}});
    s.addWire({{33, 11}, {36, 11}, {36, 13}});
    // The slave: a button on PD2 (69,-7), and the LED on PD6 (69,9).
    addPart(s, "button", "S1", {78, -7}); // (75,-7) (81,-7)
    addPart(s, "ground", "GND", {84, -5});
    s.addWire({{69, -7}, {75, -7}});
    s.addWire({{81, -7}, {84, -7}, {84, -5}});
    s.addPart(resistor("R4", 220.0), {{77, 9}}); // (74,9) (80,9)
    addPart(s, "led", "D2", {85, 9});            // A (82,9) K (88,9)
    addPart(s, "ground", "GND", {91, 11});
    s.addWire({{69, 9}, {74, 9}});
    s.addWire({{80, 9}, {82, 9}});
    s.addWire({{88, 9}, {91, 9}, {91, 11}});
    return s;
}

namespace {
// An LED on a pin of the left side of the chip at (0, 0).
void addLeftLed(Schematic& s, int y, const std::string& resistorName, const std::string& led) {
    s.addPart(resistor(resistorName, 220.0), {{-17, y}});        // (-20,y) (-14,y)
    s.addPart(ComponentFactory::create("led", led), {{-25, y}, 2}); // A (-22,y) K (-28,y)
    s.addPart(ComponentFactory::create("ground", "GND"), {{-31, y + 2}});
    s.addWire({{-9, y}, {-14, y}});
    s.addWire({{-20, y}, {-22, y}});
    s.addWire({{-28, y}, {-31, y}, {-31, y + 2}});
}

// The potentiometer on PC0 (9,-3).
void addRightPot(Schematic& s) {
    s.addPart(ComponentFactory::create("potentiometer", "RV1"), {{26, -8}, 3}); // (26,-11) (26,-5), wiper (23,-8)
    s.addPart(ComponentFactory::create("vterm", "VCC3"), {{26, -13}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{26, -4}});
    s.addWire({{26, -13}, {26, -11}});
    s.addWire({{26, -5}, {26, -4}});
    s.addWire({{23, -8}, {18, -8}, {18, -3}, {9, -3}});
}
} // namespace

// U2 is mirrored, to have its SPI pins (PB5 at y = 5 to PB2 at 11) face U1.
Schematic Examples::twoChipsSpi(const std::string& master, const std::string& slave) {
    Schematic s;
    addAtmegaAt(s, "U1", 0, false, master);
    addAtmegaAt(s, "U2", 54, true, slave);
    const char* names[] = {"SCK", "MISO", "MOSI", "SS"};
    for (int i = 0; i < 4; ++i) {
        const int y = 5 + 2 * i;
        s.addWire({{9, y}, {45, y}});
        s.addLabel({18 + 6 * i, y}, names[i]);
    }
    addRightPot(s);
    addLeftLed(s, 11, "R1", "D1");
    // The slave: a button on PD2 (63,-7), and the LED on PD6 (63,9).
    addPart(s, "button", "S1", {72, -7}); // (69,-7) (75,-7)
    addPart(s, "ground", "GND", {78, -5});
    s.addWire({{63, -7}, {69, -7}});
    s.addWire({{75, -7}, {78, -7}, {78, -5}});
    s.addPart(resistor("R2", 220.0), {{71, 9}}); // (68,9) (74,9)
    addPart(s, "led", "D2", {79, 9});            // A (76,9) K (82,9)
    addPart(s, "ground", "GND", {85, 11});
    s.addWire({{63, 9}, {68, 9}});
    s.addWire({{74, 9}, {76, 9}});
    s.addWire({{82, 9}, {85, 9}, {85, 11}});
    return s;
}

Schematic Examples::dataLogger(const std::string& program) {
    Schematic s;
    addAtmega(s, program);
    addRightPot(s);
    addLeftLed(s, 11, "R1", "D1");
    addPart(s, "sdcard", "SD1", {42, 2}); // y = 11: GND 37, VCC 39, MISO 41, MOSI 43, SCK 45, CS 47
    addPart(s, "ground", "GND", {33, 12});
    s.addWire({{37, 11}, {37, 12}, {33, 12}});
    addPart(s, "vterm", "VCC4", {29, 9});
    s.addWire({{39, 11}, {39, 15}, {29, 15}, {29, 9}});
    s.addWire({{9, 7}, {19, 7}, {19, 17}, {41, 17}, {41, 11}});
    s.addWire({{9, 9}, {17, 9}, {17, 19}, {43, 19}, {43, 11}});
    s.addWire({{9, 5}, {15, 5}, {15, 21}, {45, 21}, {45, 11}});
    s.addWire({{9, 11}, {13, 11}, {13, 23}, {47, 23}, {47, 11}});
    s.addLabel({22, 17}, "MISO");
    s.addLabel({27, 19}, "MOSI");
    s.addLabel({22, 21}, "SCK");
    s.addLabel({27, 23}, "CS");
    return s;
}

namespace {
// Supply and ground of a module of the bus at (x, y): its pins are at y + 9,
// VCC x - 3, GND x - 1, SCL x + 1 and SDA x + 3.
void addModuleSupply(Schematic& s, const std::string& terminal, GridPoint at) {
    const int y = at.y + 9;
    s.addPart(ComponentFactory::create("vterm", terminal), {{at.x - 8, y - 2}});
    s.addWire({{at.x - 3, y}, {at.x - 3, y + 1}, {at.x - 8, y + 1}, {at.x - 8, y - 2}});
    addPart(s, "ground", "GND", {at.x - 1, y + 1});
    s.addWire({{at.x - 1, y}, {at.x - 1, y + 1}});
}
} // namespace

// The clock and the sensor hang under the two wires of the LCD.
Schematic Examples::weatherStation(const std::string& program) {
    Schematic s;
    addAtmega(s, program);
    addPart(s, "lcd1602i2c", "LCD1", {46, -6}); // x = 24: GND -9, VCC -7, SDA -5, SCL -3
    addPart(s, "vterm", "VT2", {22, -15});
    s.addWire({{24, -7}, {22, -7}, {22, -15}});
    addPart(s, "ground", "GND", {26, -14}, 2);
    s.addWire({{24, -9}, {24, -12}, {26, -12}, {26, -14}});
    s.addWire({{9, -11}, {15, -11}, {15, -5}, {19, -5}});
    s.addWire({{19, -5}, {24, -5}});
    s.addWire({{9, -13}, {13, -13}, {13, -3}, {17, -3}});
    s.addWire({{17, -3}, {24, -3}});
    s.addLabel({12, -11}, "SDA");
    s.addLabel({10, -13}, "SCL");
    addPart(s, "bmp280", "BMP1", {34, 10}); // SCL (35,19) SDA (37,19)
    addPart(s, "ds3231", "RTC1", {56, 10}); // SCL (57,19) SDA (59,19)
    addModuleSupply(s, "VT3", {34, 10});
    addModuleSupply(s, "VT4", {56, 10});
    s.addWire({{19, -5}, {19, 24}, {37, 24}});
    s.addWire({{37, 24}, {59, 24}, {59, 19}});
    s.addWire({{37, 24}, {37, 19}});
    s.addWire({{17, -3}, {17, 26}, {35, 26}});
    s.addWire({{35, 26}, {57, 26}, {57, 19}});
    s.addWire({{35, 26}, {35, 19}});
    return s;
}

Schematic Examples::bubbleLevel(const std::string& program) {
    Schematic s = oled(program);
    addPart(s, "mpu6050", "MPU1", {63, 0}); // SCL (64,9) SDA (66,9)
    addModuleSupply(s, "VT3", {63, 0});
    s.addWire({{31, -13}, {47, -13}, {47, 16}, {64, 16}, {64, 9}});
    s.addWire({{33, -16}, {50, -16}, {50, 14}, {66, 14}, {66, 9}});
    return s;
}

Schematic Examples::sevenSegments(const std::string& program) {
    Schematic s;
    addAtmega(s, program);
    // Pins of the display: D1 a f D2 D3 b on top (y = 7), e d dp c g D4 under
    // it (y = 25), from x = 26 to 46. The resistors take turns in height, to
    // leave room for their names.
    s.addPart(ComponentFactory::create("seg7x4", "DS1"), {{36, 16}});
    int count = 0;
    const auto resistor = [&](GridPoint at) {
        auto r = ComponentFactory::create("resistor", "R" + std::to_string(++count));
        r->setParameter("value", 1000.0);
        s.addPart(std::move(r), {at, 1});
    };
    for (GridPoint at : {GridPoint{30, 3}, GridPoint{34, -3}, GridPoint{46, 3}}) { // a, f, b
        resistor(at);
        s.addWire({{at.x, at.y + 3}, {at.x, 7}});
    }
    for (GridPoint at : {GridPoint{26, 29}, GridPoint{30, 36}, GridPoint{38, 29}, GridPoint{42, 36}}) { // e, d, c, g
        resistor(at);
        s.addWire({{at.x, 25}, {at.x, at.y - 3}});
    }
    s.addWire({{9, -3}, {26, -3}, {26, 7}});
    s.addWire({{9, -5}, {30, -5}, {30, 0}});
    s.addWire({{9, -7}, {34, -7}, {34, -6}});
    s.addWire({{9, -9}, {38, -9}, {38, 7}});
    s.addWire({{9, -11}, {42, -11}, {42, 7}});
    s.addWire({{9, -13}, {46, -13}, {46, 0}});
    s.addWire({{9, 5}, {19, 5}, {19, 40}, {26, 40}, {26, 32}});
    s.addWire({{9, 7}, {18, 7}, {18, 41}, {30, 41}, {30, 39}});
    s.addWire({{9, 9}, {17, 9}, {17, 42}, {38, 42}, {38, 32}});
    s.addWire({{9, 11}, {16, 11}, {16, 43}, {42, 43}, {42, 39}});
    s.addWire({{9, 13}, {15, 13}, {15, 44}, {46, 44}, {46, 25}});
    return s;
}

namespace {
// ATmega328P and LCD with supply, backlight and contrast; `grounds`: x of the
// LCD pins that go to ground.
Schematic lcdBase(const std::string& program, std::initializer_list<int> grounds) {
    Schematic s;
    addAtmega(s, program);
    // Pins of the LCD at y = 31, from VSS (19) to K (49), 2 apart.
    s.addPart(ComponentFactory::create("lcd1602", "LCD1"), {{34, 40}});
    int supplies = 1;
    const auto supply = [&](GridPoint at) { s.addPart(ComponentFactory::create("vterm", "VT" + std::to_string(++supplies)), {at}); };
    // The ground symbol sits on the pin, upside down.
    for (int x : grounds) {
        s.addPart(ComponentFactory::create("ground", "GND"), {{x, 29}, 2});
        s.addWire({{x, 31}, {x, 29}});
    }
    supply({21, 27});
    s.addWire({{21, 31}, {21, 27}});
    supply({47, 27});
    s.addWire({{47, 31}, {47, 27}});
    // Contrast: potentiometer between +5 V and ground, wiper on V0.
    auto pot = ComponentFactory::create("potentiometer", "RV1");
    pot->setParameter("position", 90.0);
    s.addPart(std::move(pot), {{12, 24}, 1}); // (12,21) (12,27), wiper (15,24)
    supply({12, 20});
    s.addWire({{12, 21}, {12, 20}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{12, 29}});
    s.addWire({{12, 27}, {12, 29}});
    s.addWire({{15, 24}, {17, 24}, {17, 22}, {23, 22}, {23, 31}});
    return s;
}
} // namespace

Schematic Examples::lcdParallel(const std::string& program) {
    Schematic s = lcdBase(program, {19, 27, 49}); // VSS, RW and K
    s.addWire({{9, 13}, {25, 13}, {25, 31}});  // RS
    s.addWire({{9, 11}, {29, 11}, {29, 31}});  // E
    s.addWire({{9, 9}, {39, 9}, {39, 31}});    // D4
    s.addWire({{9, 7}, {41, 7}, {41, 31}});
    s.addWire({{9, 5}, {43, 5}, {43, 31}});
    s.addWire({{9, -3}, {45, -3}, {45, 31}});  // D7
    return s;
}

Schematic Examples::lcdAllPins(const std::string& program) {
    Schematic s = lcdBase(program, {19, 49}); // VSS and K
    // Net labels instead of eleven wires: up on the LCD, outwards on the chip.
    const auto join = [&](const std::string& name, GridPoint lcd, GridPoint chip) {
        s.addLabel(lcd, name, 3);
        s.addLabel(chip, name, chip.x < 0 ? 2 : 0);
    };
    join("RS", {25, 31}, {-9, 13});
    join("RW", {27, 31}, {9, 13});
    join("E", {29, 31}, {9, 11});
    const int y[] = {-11, -9, -7, -5, -3, 7, 9, 11}; // PD0 to PD7
    for (int i = 0; i < 8; ++i) join("D" + std::to_string(i), {31 + 2 * i, 31}, {-9, y[i]});
    return s;
}

Schematic Examples::lcdI2c(const std::string& program) {
    Schematic s;
    addAtmega(s, program);
    // Pins of the LCD at x = 20: GND -9, VCC -7, SDA -5, SCL -3.
    s.addPart(ComponentFactory::create("lcd1602i2c", "LCD1"), {{42, -6}});
    s.addPart(ComponentFactory::create("vterm", "VT2"), {{18, -15}});
    s.addWire({{20, -7}, {18, -7}, {18, -15}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{22, -14}, 2});
    s.addWire({{20, -9}, {20, -12}, {22, -12}, {22, -14}});
    s.addWire({{9, -11}, {15, -11}, {15, -5}, {20, -5}});
    s.addWire({{9, -13}, {12, -13}, {12, -3}, {20, -3}});
    s.addLabel({16, -5}, "SDA");
    s.addLabel({16, -3}, "SCL");
    return s;
}

Schematic Examples::oled(const std::string& program) {
    Schematic s;
    addAtmega(s, program);
    // Pins of the display at y = -3: GND 27, VCC 29, SCL 31, SDA 33.
    s.addPart(ComponentFactory::create("oled12864", "OLED1"), {{30, 8}});
    s.addPart(ComponentFactory::create("vterm", "VT2"), {{29, -5}});
    s.addWire({{29, -3}, {29, -5}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{23, -3}});
    s.addWire({{27, -3}, {27, -5}, {23, -5}, {23, -3}});
    s.addWire({{9, -13}, {31, -13}, {31, -3}});
    s.addWire({{9, -11}, {12, -11}, {12, -16}, {33, -16}, {33, -3}});
    s.addLabel({18, -13}, "SCL");
    s.addLabel({18, -16}, "SDA");
    return s;
}

// The board: 3V3 (-10,-18), GND (-10,8), 5V (-10,18), 22 (10,-14), 21 (10,-8)
// and another GND (10,-6).
Schematic Examples::ledMatrix(const std::string& program) {
    Schematic s;
    addAtmega(s, program);
    // Pins of the matrix at x = 22: VCC 5, GND 7, DIN 9, CS 11, CLK 13.
    addPart(s, "matrix32x8", "MT1", {45, 9});
    addPart(s, "vterm", "VT2", {22, 2});
    s.addWire({{22, 5}, {22, 2}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{18, 7}, 1});
    s.addWire({{22, 7}, {18, 7}});
    s.addWire({{9, 9}, {22, 9}});
    s.addWire({{9, 11}, {22, 11}});
    s.addWire({{9, 5}, {14, 5}, {14, 13}, {22, 13}});
    s.addLabel({16, 9}, "DIN");
    s.addLabel({16, 11}, "CS");
    s.addLabel({16, 13}, "CLK");
    return s;
}

Schematic Examples::colourScreen(const std::string& program) {
    Schematic s;
    addAtmega(s, program);
    // Pins of the screen at y = -8: LED 28, SCK 30, SDA 32, A0 34, RST 36, CS 38, GND 40, VCC 42.
    addPart(s, "tft128x160", "TFT1", {36, 8});
    addPart(s, "vterm", "VT2", {42, -10});
    s.addWire({{42, -8}, {42, -10}});
    addPart(s, "vterm", "VT3", {28, -10});
    s.addWire({{28, -8}, {28, -10}});
    addPart(s, "ground", "GND", {50, -10});
    s.addWire({{40, -8}, {40, -14}, {50, -14}, {50, -10}});
    s.addWire({{9, 5}, {14, 5}, {14, -14}, {30, -14}, {30, -8}});
    s.addWire({{9, 9}, {16, 9}, {16, -16}, {32, -16}, {32, -8}});
    s.addWire({{9, 11}, {18, 11}, {18, -22}, {38, -22}, {38, -8}});
    s.addWire({{9, 13}, {20, 13}, {20, -18}, {34, -18}, {34, -8}});
    s.addWire({{-9, 13}, {-12, 13}, {-12, 18}, {22, 18}, {22, -20}, {36, -20}, {36, -8}});
    s.addLabel({24, -14}, "SCK");
    s.addLabel({24, -16}, "SDA");
    s.addLabel({24, -18}, "A0");
    s.addLabel({24, -20}, "RST");
    s.addLabel({24, -22}, "CS");
    // The signals of the screen take 3.3 V, so the chip runs with that too, and
    // then only up to 8 MHz.
    for (const auto& p : s.parts())
        if (p.component->kindId() == "vterm") p.component->setParameter("voltage", 3.3);
    s.partByReference("U1")->component->setParameter("clock", 8e6);
    return s;
}

Schematic Examples::esp32Screen(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", esp32BoardDefinition());
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    addPart(s, "vterm", "VT1", {-18, 15});
    addPart(s, "ground", "GND", {-13, 11});
    s.addPart(ComponentFactory::create("potentiometer", "RV1"), {{-20, -10}, 1}); // (-20,-13) (-20,-7), wiper (-17,-10)
    addPart(s, "ground", "GND", {-20, -4});
    s.addWire({{-10, 18}, {-18, 18}, {-18, 15}});
    s.addWire({{-10, 8}, {-13, 8}, {-13, 11}});
    s.addWire({{-10, -18}, {-20, -18}, {-20, -13}});
    s.addWire({{-20, -7}, {-20, -4}});
    s.addWire({{-17, -10}, {-10, -10}});
    s.addLabel({-14, -10}, "GPIO34");
    // Pins of the screen at y = -16: VCC 28, GND 30, CS 32, RST 34, DC 36, MOSI 38, SCK 40, LED 42.
    addPart(s, "tft240x320", "TFT1", {36, 4});
    s.addWire({{-14, -18}, {-14, -31}, {42, -31}, {42, -16}});
    s.addWire({{28, -31}, {28, -16}});
    addPart(s, "ground", "GND", {26, -18}, 1);
    s.addWire({{30, -16}, {30, -18}, {26, -18}});
    s.addWire({{10, -16}, {12, -16}, {12, -26}, {38, -26}, {38, -16}});
    s.addWire({{10, -2}, {14, -2}, {14, -28}, {40, -28}, {40, -16}});
    s.addWire({{10, 0}, {16, 0}, {16, -20}, {32, -20}, {32, -16}});
    s.addWire({{10, 2}, {18, 2}, {18, -24}, {36, -24}, {36, -16}});
    s.addWire({{10, 4}, {20, 4}, {20, -22}, {34, -22}, {34, -16}});
    s.addLabel({22, -20}, "CS");
    s.addLabel({22, -22}, "RST");
    s.addLabel({22, -24}, "DC");
    s.addLabel({22, -26}, "MOSI");
    s.addLabel({22, -28}, "SCK");
    return s;
}

Schematic Examples::esp32Oled(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", esp32BoardDefinition());
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-18, 15}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-13, 11}});
    s.addWire({{-10, 18}, {-18, 18}, {-18, 15}});
    s.addWire({{-10, 8}, {-13, 8}, {-13, 11}});
    // Pins of the display at y = -4: GND 27, VCC 29, SCL 31, SDA 33.
    s.addPart(ComponentFactory::create("oled12864", "OLED1"), {{30, 7}});
    s.addWire({{10, -6}, {27, -6}, {27, -4}});
    s.addWire({{-10, -18}, {-13, -18}, {-13, -24}, {29, -24}, {29, -4}});
    s.addWire({{10, -14}, {31, -14}, {31, -4}});
    s.addWire({{10, -8}, {13, -8}, {13, -17}, {33, -17}, {33, -4}});
    s.addLabel({19, -14}, "SCL");
    s.addLabel({19, -17}, "SDA");
    return s;
}

// ATtiny85 (PDIP-8: VCC pin 8 at (8,-3), PB0 pin 5 at (8,3), GND pin 4 at
// (-8,3)) powered by a +5V power terminal: no wire back to a source.
Schematic Examples::tiny85(const std::string& program) {
    Schematic s;
    auto chip = std::make_unique<BoxPart>("U1", chipDefinition("attiny85"));
    chip->setProgram(program);
    s.addPart(std::move(chip), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{10, -6}});
    auto r1 = ComponentFactory::create("resistor", "R1");
    r1->setParameter("value", 220.0);
    s.addPart(std::move(r1), {{13, 3}});                                  // (10,3) (16,3)
    s.addPart(ComponentFactory::create("led", "D1"), {{21, 3}});          // A (18,3) K (24,3)
    s.addPart(ComponentFactory::create("ground", "GND"), {{26, 7}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-10, 7}});
    s.addWire({{8, -3}, {10, -3}, {10, -6}});
    s.addWire({{8, 3}, {10, 3}});
    s.addWire({{16, 3}, {18, 3}});
    s.addWire({{24, 3}, {26, 3}, {26, 7}});
    s.addWire({{-8, 3}, {-10, 3}, {-10, 7}});
    return s;
}

// The module has GND (pin 1) at (-16,-13), 3V3 (pin 2) at (-16,-11) and IO2
// (pin 24) at (9,20).
Schematic Examples::esp32(const std::string& program) {
    Schematic s;
    auto chip = std::make_unique<BoxPart>("U1", chipDefinition("esp32"));
    chip->setProgram(program);
    s.addPart(std::move(chip), {{0, 0}});
    auto supply = ComponentFactory::create("vterm", "VT1");
    supply->setParameter("voltage", 3.3);
    s.addPart(std::move(supply), {{-18, -17}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-21, -8}});
    auto r1 = ComponentFactory::create("resistor", "R1");
    r1->setParameter("value", 100.0);
    s.addPart(std::move(r1), {{17, 23}});                                 // (14,23) (20,23)
    s.addPart(ComponentFactory::create("led", "D1"), {{25, 23}});         // A (22,23) K (28,23)
    s.addPart(ComponentFactory::create("ground", "GND"), {{30, 26}});
    s.addWire({{-16, -11}, {-18, -11}, {-18, -17}});
    s.addWire({{-16, -13}, {-21, -13}, {-21, -8}});
    s.addWire({{9, 20}, {9, 23}, {14, 23}});
    s.addWire({{20, 23}, {22, 23}});
    s.addWire({{28, 23}, {30, 23}, {30, 26}});
    s.addLabel({9, 22}, "GPIO2");
    return s;
}

// The board has 3V3 at (-10,-18), 34 at (-10,-10), GND at (-10,8), 5V at
// (-10,18) and 2 (GPIO2) at (10,10).
// An LED on GPIO2 of the board on 5 V.
Schematic Examples::esp32Led(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", esp32BoardDefinition());
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-18, 15}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-13, 11}});
    auto r1 = ComponentFactory::create("resistor", "R1");
    r1->setParameter("value", 100.0);
    s.addPart(std::move(r1), {{18, 10}});                                 // (15,10) (21,10)
    s.addPart(ComponentFactory::create("led", "D1"), {{26, 10}});         // A (23,10) K (29,10)
    s.addPart(ComponentFactory::create("ground", "GND"), {{31, 14}});
    s.addWire({{-10, 18}, {-18, 18}, {-18, 15}});
    s.addWire({{-10, 8}, {-13, 8}, {-13, 11}});
    s.addWire({{10, 10}, {15, 10}});
    s.addWire({{21, 10}, {23, 10}});
    s.addWire({{29, 10}, {31, 10}, {31, 14}});
    s.addLabel({11, 10}, "GPIO2");
    return s;
}

Schematic Examples::esp32Pot(const std::string& program) {
    Schematic s = esp32Led(program);
    s.addPart(ComponentFactory::create("potentiometer", "RV1"), {{-20, -10}, 1}); // (-20,-13) (-20,-7), wiper (-17,-10)
    s.addPart(ComponentFactory::create("ground", "GND"), {{-20, -4}});
    s.addWire({{-10, -18}, {-20, -18}, {-20, -13}});
    s.addWire({{-20, -7}, {-20, -4}});
    s.addWire({{-17, -10}, {-10, -10}});
    s.addLabel({-14, -10}, "GPIO34");
    return s;
}

// Pins of the HC-SR04 at y = 21: VCC 27, TRIG 29, ECHO 31, GND 33.
Schematic Examples::distance(const std::string& program) {
    Schematic s;
    addAtmega(s, program);
    addPart(s, "hcsr04", "US1", {30, 14});
    addPart(s, "vterm", "VT2", {18, 21});
    s.addWire({{27, 21}, {27, 23}, {18, 23}, {18, 21}});
    addPart(s, "ground", "GND", {33, 24});
    s.addWire({{33, 21}, {33, 24}});
    s.addWire({{9, 11}, {16, 11}, {16, 26}, {29, 26}, {29, 21}});
    s.addWire({{9, 13}, {13, 13}, {13, 28}, {31, 28}, {31, 21}});
    s.addPart(resistor("R1", 220.0), {{20, 5}}); // (17,5) (23,5)
    addPart(s, "led", "D1", {28, 5});            // A (25,5) K (31,5)
    addPart(s, "ground", "GND", {36, 6});
    s.addWire({{9, 5}, {17, 5}});
    s.addWire({{23, 5}, {25, 5}});
    s.addWire({{31, 5}, {36, 5}, {36, 6}});
    s.addLabel({22, 26}, "TRIG");
    s.addLabel({17, 28}, "ECHO");
    return s;
}

// Pins of the DHT11 at y = 23: VCC 28, DATA 30, GND 32.
Schematic Examples::climate(const std::string& program) {
    Schematic s = lcdI2c(program);
    addPart(s, "dht11", "DHT1", {30, 14});
    addPart(s, "vterm", "VT3", {21, 21});
    s.addWire({{28, 23}, {28, 25}, {21, 25}, {21, 21}});
    addPart(s, "ground", "GND", {32, 26});
    s.addWire({{32, 23}, {32, 26}});
    s.addWire({{9, 13}, {15, 13}, {15, 28}, {30, 28}, {30, 23}});
    s.addLabel({18, 28}, "DATA");
    return s;
}

// Lines of the keypad at x = 24: R1 to R4 from y = -9, C1 to C4 from y = -1.
Schematic Examples::keypad(const std::string& program) {
    Schematic s;
    addAtmega(s, program);
    addPart(s, "keypad4x4", "KP1", {34, -2});
    for (int i = 0; i < 4; ++i) {
        s.addWire({{9, -9 + 2 * i}, {24, -9 + 2 * i}});
        s.addWire({{9, 7 + 2 * i}, {16 + 2 * i, 7 + 2 * i}, {16 + 2 * i, -1 + 2 * i}, {24, -1 + 2 * i}});
    }
    s.addPart(resistor("R1", 220.0), {{-17, -7}}); // (-20,-7) (-14,-7)
    addPart(s, "led", "D1", {-25, -7}, 2);         // A (-22,-7) K (-28,-7)
    addPart(s, "ground", "GND", {-31, -4});
    s.addWire({{-9, -7}, {-14, -7}});
    s.addWire({{-20, -7}, {-22, -7}});
    s.addWire({{-28, -7}, {-31, -7}, {-31, -4}});
    return s;
}

// On the 38-pin board: 3V3 (-10,-18), GPIO26 (-10,0), GND (-10,8), 5V (-10,18),
// GPIO5 (10,0), GPIO17 (10,2) and GPIO4 (10,6). ECHO goes through a divider.
Schematic Examples::esp32Sensors(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", esp32BoardDefinition());
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    addPart(s, "vterm", "VT1", {-18, 15});
    s.addWire({{-10, 18}, {-18, 18}, {-18, 15}});
    addPart(s, "ground", "GND", {-13, 11});
    s.addWire({{-10, 8}, {-13, 8}, {-13, 11}});
    s.addWire({{-10, -18}, {-15, -18}});
    s.addLabel({-14, -18}, "3V3");
    // HC-SR04 at y = -13: VCC 31, TRIG 33, ECHO 35, GND 37.
    addPart(s, "hcsr04", "US1", {34, -20});
    addPart(s, "vterm", "VT2", {22, -14});
    s.addWire({{31, -13}, {31, -11}, {22, -11}, {22, -14}});
    addPart(s, "ground", "GND", {40, -10});
    s.addWire({{37, -13}, {37, -12}, {40, -12}, {40, -10}});
    s.addWire({{10, 0}, {33, 0}, {33, -13}});
    s.addPart(resistor("R1", 1e3), {{35, -6}, 1}); // (35,-9) (35,-3)
    s.addPart(resistor("R2", 2e3), {{41, 2}});     // (38,2) (44,2)
    s.addWire({{35, -13}, {35, -9}});
    s.addWire({{35, -3}, {35, 2}});
    s.addWire({{10, 2}, {35, 2}});
    s.addWire({{35, 2}, {38, 2}});
    addPart(s, "ground", "GND", {47, 4});
    s.addWire({{44, 2}, {47, 2}, {47, 4}});
    // DHT11 at y = 23: VCC 28, DATA 30, GND 32.
    addPart(s, "dht11", "DHT1", {30, 14});
    s.addWire({{28, 23}, {28, 25}, {21, 25}});
    s.addLabel({22, 25}, "3V3");
    addPart(s, "ground", "GND", {32, 26});
    s.addWire({{32, 23}, {32, 26}});
    s.addWire({{10, 6}, {17, 6}, {17, 28}, {30, 28}, {30, 23}});
    s.addPart(resistor("R3", 100.0), {{-18, 0}}); // (-21,0) (-15,0)
    addPart(s, "led", "D1", {-26, 0}, 2);         // A (-23,0) K (-29,0)
    addPart(s, "ground", "GND", {-32, 3});
    s.addWire({{-10, 0}, {-15, 0}});
    s.addWire({{-21, 0}, {-23, 0}});
    s.addWire({{-29, 0}, {-32, 0}, {-32, 3}});
    s.addLabel({12, 0}, "TRIG");
    s.addLabel({18, 2}, "ECHO");
    s.addLabel({12, 6}, "DATA");
    return s;
}

namespace {
// The 38-pin board at x, on USB power, with a LED on GPIO26. Mirrored, its
// signal pins (GPIO23 to GPIO4) are on the left.
void addEsp32At(Schematic& s, const std::string& number, int x, bool mirrored, const std::string& program) {
    const int side = mirrored ? -1 : 1;
    const auto at = [&](int dx, int y) { return GridPoint{x + side * dx, y}; };
    auto board = std::make_unique<BoxPart>("U" + number, esp32BoardDefinition());
    board->setProgram(program);
    s.addPart(std::move(board), {{x, 0}, 0, mirrored});
    addPart(s, "vterm", ("VT" + number).c_str(), at(-18, 15));
    s.addWire({at(-10, 18), at(-18, 18), at(-18, 15)});
    addPart(s, "ground", "GND", at(-13, 11));
    s.addWire({at(-10, 8), at(-13, 8), at(-13, 11)});
    s.addPart(resistor("R" + number, 100.0), {at(-18, 0)});
    addPart(s, "led", ("D" + number).c_str(), at(-26, 0), mirrored ? 0 : 2);
    addPart(s, "ground", "GND", at(-32, 3));
    s.addWire({at(-10, 0), at(-15, 0)});
    s.addWire({at(-21, 0), at(-23, 0)});
    s.addWire({at(-29, 0), at(-32, 0), at(-32, 3)});
}
} // namespace

// GPIO17 (TX) at y = 2, GPIO16 (RX) at 4 and GPIO4 at 6, at x = 10 and 50.
Schematic Examples::twoEsp32Serial(const std::string& program) {
    Schematic s;
    addEsp32At(s, "1", 0, false, program);
    addEsp32At(s, "2", 60, true, program);
    s.addWire({{10, 2}, {24, 2}, {24, 4}, {50, 4}});
    s.addWire({{50, 2}, {44, 2}, {44, -4}, {18, -4}, {18, 4}, {10, 4}});
    s.addLabel({28, 4}, "TX1");
    s.addLabel({28, -4}, "TX2");
    addPart(s, "button", "S1", {19, 12}); // (16,12) (22,12)
    addPart(s, "ground", "GND", {25, 14});
    s.addWire({{10, 6}, {14, 6}, {14, 12}, {16, 12}});
    s.addWire({{22, 12}, {25, 12}, {25, 14}});
    addPart(s, "button", "S2", {41, 12}); // (38,12) (44,12)
    addPart(s, "ground", "GND", {35, 14});
    s.addWire({{50, 6}, {46, 6}, {46, 12}, {44, 12}});
    s.addWire({{38, 12}, {35, 12}, {35, 14}});
    return s;
}

// GPIO23 (MOSI) at y = -16, GPIO22 (SCL) -14, GPIO21 (SDA) -8, GPIO19 (MISO)
// -4, GPIO18 (SCK) -2 and GPIO5 (CS) 0. The two modules run on the 3V3 pin.
Schematic Examples::esp32Logger(const std::string& program) {
    Schematic s;
    addEsp32At(s, "1", 0, false, program);
    s.addWire({{-10, -18}, {-15, -18}});
    s.addLabel({-14, -18}, "3V3");
    addPart(s, "bmp280", "BMP1", {34, -18}); // y = -9: VCC 31, GND 33, SCL 35, SDA 37
    s.addWire({{31, -9}, {31, -7}, {24, -7}});
    s.addLabel({25, -7}, "3V3");
    addPart(s, "ground", "GND", {33, -8});
    s.addWire({{33, -9}, {33, -8}});
    s.addWire({{10, -14}, {14, -14}, {14, -5}, {35, -5}, {35, -9}});
    s.addWire({{10, -8}, {18, -8}, {18, -3}, {37, -3}, {37, -9}});
    addPart(s, "sdcard", "SD1", {42, 10}); // y = 19: GND 37, VCC 39, MISO 41, MOSI 43, SCK 45, CS 47
    addPart(s, "ground", "GND", {26, 22});
    s.addWire({{37, 19}, {37, 21}, {26, 21}, {26, 22}});
    s.addWire({{39, 19}, {39, 23}, {30, 23}});
    s.addLabel({31, 23}, "3V3");
    s.addWire({{10, -4}, {16, -4}, {16, 25}, {41, 25}, {41, 19}});
    s.addWire({{10, -16}, {12, -16}, {12, 27}, {43, 27}, {43, 19}});
    s.addWire({{10, -2}, {20, -2}, {20, 29}, {45, 29}, {45, 19}});
    s.addWire({{10, 0}, {22, 0}, {22, 31}, {47, 31}, {47, 19}});
    s.addLabel({24, -5}, "SCL");
    s.addLabel({24, -3}, "SDA");
    s.addLabel({30, 25}, "MISO");
    s.addLabel({24, 27}, "MOSI");
    s.addLabel({30, 29}, "SCK");
    s.addLabel({24, 31}, "CS");
    return s;
}

// The board has 5V at (-10,10), GND at (-10,14) and IO4 at (10,6).
Schematic Examples::esp32c3Button(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", boardDefinition("placa-esp32-c3"));
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-16, 7}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-13, 17}});
    s.addPart(ComponentFactory::create("button", "SW1"), {{19, 6}});      // (16,6) (22,6)
    s.addPart(ComponentFactory::create("ground", "GND"), {{25, 10}});
    s.addWire({{-10, 10}, {-16, 10}, {-16, 7}});
    s.addWire({{-10, 14}, {-13, 14}, {-13, 17}});
    s.addWire({{10, 6}, {16, 6}});
    s.addWire({{22, 6}, {25, 6}, {25, 10}});
    s.addLabel({12, 6}, "GPIO4");
    return s;
}

// The board has 5V at (-8,-7) and GND at (-8,-5).
Schematic Examples::esp32c3Mini(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", boardDefinition("placa-esp32-c3-mini"));
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-12, -10}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-12, -2}});
    s.addWire({{-8, -7}, {-12, -7}, {-12, -10}});
    s.addWire({{-8, -5}, {-12, -5}, {-12, -2}});
    return s;
}

namespace {
// A Blue Pill on 5 V. Its pins, 2 apart from -19 to 19: B12 to B9, 5V, GND and
// 3V3 at x = -9, and GND, GND, 3V3, R, B11, B10, B1, B0, A7 to A0, C15, C14,
// C13 and VB at x = 9.
Schematic bluePillOn5V(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", boardDefinition("placa-blue-pill"));
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-14, 13}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-12, 21}});
    s.addWire({{-9, 15}, {-14, 15}, {-14, 13}});
    s.addWire({{-9, 17}, {-12, 17}, {-12, 21}});
    return s;
}
} // namespace

Schematic Examples::bluePill(const std::string& program) { return bluePillOn5V(program); }

Schematic Examples::bluePillPot(const std::string& program) {
    Schematic s = bluePillOn5V(program);
    s.addPart(ComponentFactory::create("potentiometer", "RV1"), {{24, 11}, 3, true}); // (24,8) (24,14), wiper (21,11)
    s.addPart(ComponentFactory::create("ground", "GND"), {{24, 17}});
    auto r1 = ComponentFactory::create("resistor", "R1");
    r1->setParameter("value", 100.0);
    s.addPart(std::move(r1), {{17, -1}});                                 // (14,-1) (20,-1)
    s.addPart(ComponentFactory::create("led", "D1"), {{25, -1}});         // A (22,-1) K (28,-1)
    s.addPart(ComponentFactory::create("ground", "GND"), {{31, 2}});
    s.addWire({{9, -15}, {35, -15}, {35, 6}, {24, 6}, {24, 8}});
    s.addWire({{24, 14}, {24, 17}});
    s.addWire({{21, 11}, {9, 11}});
    s.addWire({{9, -1}, {14, -1}});
    s.addWire({{20, -1}, {22, -1}});
    s.addWire({{28, -1}, {31, -1}, {31, 2}});
    s.addLabel({14, 11}, "PA0");
    s.addLabel({11, -1}, "PA6");
    return s;
}

Schematic Examples::bluePillOled(const std::string& program) {
    Schematic s = bluePillOn5V(program);
    // Pins of the display at y = -4: GND -38, VCC -36, SCL -34, SDA -32.
    s.addPart(ComponentFactory::create("oled12864", "OLED1"), {{-35, 7}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-44, -4}});
    s.addWire({{-38, -4}, {-38, -7}, {-44, -7}, {-44, -4}});
    s.addWire({{9, -15}, {13, -15}, {13, -23}, {-36, -23}, {-36, -4}});
    s.addWire({{-9, 7}, {-14, 7}, {-14, -9}, {-34, -9}, {-34, -4}});
    s.addWire({{-9, 9}, {-17, 9}, {-17, -6}, {-32, -6}, {-32, -4}});
    s.addLabel({-22, -9}, "SCL");
    s.addLabel({-22, -6}, "SDA");
    return s;
}

// The board has 3V3 at (-10,-21), 4 at (-10,-15), 5V at (-10,19) and GND at
// (-10,21).
Schematic Examples::esp32s3Pot(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", boardDefinition("placa-esp32-s3"));
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-18, 16}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-13, 24}});
    s.addPart(ComponentFactory::create("potentiometer", "RV1"), {{-20, -15}, 1}); // (-20,-18) (-20,-12), wiper (-17,-15)
    s.addPart(ComponentFactory::create("ground", "GND"), {{-20, -9}});
    s.addWire({{-10, 19}, {-18, 19}, {-18, 16}});
    s.addWire({{-10, 21}, {-13, 21}, {-13, 24}});
    s.addWire({{-10, -21}, {-20, -21}, {-20, -18}});
    s.addWire({{-20, -12}, {-20, -9}});
    s.addWire({{-17, -15}, {-10, -15}});
    s.addLabel({-14, -15}, "GPIO4");
    return s;
}

Schematic Examples::meters() {
    Schematic s;
    auto v1 = ComponentFactory::create("vdc", "V1");
    v1->setParameter("dc", 9.0);
    s.addPart(std::move(v1), {{0, 0}});                                   // + (0,-4), - (0,4)
    s.addPart(ComponentFactory::create("resistor", "R1"), {{8, -10}});    // (5,-10) (11,-10)
    auto r2 = ComponentFactory::create("resistor", "R2");
    r2->setParameter("value", 2e3);
    s.addPart(std::move(r2), {{16, -2}, 1});                              // (16,-5) (16,1)
    s.addPart(ComponentFactory::create("ammeter", "AM1"), {{8, 10}, 2}); // + (11,10), - (5,10)
    s.addPart(ComponentFactory::create("voltmeter", "VM1"), {{24, -2}, 1}); // + (24,-5), - (24,1)
    s.addPart(ComponentFactory::create("ground", "GND"), {{0, 10}});
    s.addWire({{0, -4}, {0, -10}, {5, -10}});
    s.addWire({{11, -10}, {16, -10}, {16, -5}});
    s.addWire({{16, 1}, {16, 10}, {11, 10}});
    s.addWire({{5, 10}, {0, 10}, {0, 4}});
    s.addWire({{24, -5}, {24, -7}, {16, -7}});
    s.addWire({{24, 1}, {24, 4}, {16, 4}});
    return s;
}

} // namespace simc::ui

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

} // namespace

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
Schematic Examples::esp32Pot(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", esp32BoardDefinition());
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-18, 15}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-13, 11}});
    s.addPart(ComponentFactory::create("potentiometer", "RV1"), {{-20, -10}, 1}); // (-20,-13) (-20,-7), wiper (-17,-10)
    s.addPart(ComponentFactory::create("ground", "GND"), {{-20, -4}});
    auto r1 = ComponentFactory::create("resistor", "R1");
    r1->setParameter("value", 100.0);
    s.addPart(std::move(r1), {{18, 10}});                                 // (15,10) (21,10)
    s.addPart(ComponentFactory::create("led", "D1"), {{26, 10}});         // A (23,10) K (29,10)
    s.addPart(ComponentFactory::create("ground", "GND"), {{31, 14}});
    s.addWire({{-10, 18}, {-18, 18}, {-18, 15}});
    s.addWire({{-10, 8}, {-13, 8}, {-13, 11}});
    s.addWire({{-10, -18}, {-20, -18}, {-20, -13}});
    s.addWire({{-20, -7}, {-20, -4}});
    s.addWire({{-17, -10}, {-10, -10}});
    s.addWire({{10, 10}, {15, 10}});
    s.addWire({{21, 10}, {23, 10}});
    s.addWire({{29, 10}, {31, 10}, {31, 14}});
    s.addLabel({-14, -10}, "GPIO34");
    s.addLabel({11, 10}, "GPIO2");
    return s;
}

// The board has 5V at (-10,10), GND at (-10,14) and IO4 at (10,6).
Schematic Examples::esp32c3Button(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", espBoardDefinition("placa-esp32-c3"));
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
    auto board = std::make_unique<BoxPart>("U1", espBoardDefinition("placa-esp32-c3-mini"));
    board->setProgram(program);
    s.addPart(std::move(board), {{0, 0}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-12, -10}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-12, -2}});
    s.addWire({{-8, -7}, {-12, -7}, {-12, -10}});
    s.addWire({{-8, -5}, {-12, -5}, {-12, -2}});
    return s;
}

// The board has 3V3 at (-10,-21), 4 at (-10,-15), 5V at (-10,19) and GND at
// (-10,21).
Schematic Examples::esp32s3Pot(const std::string& program) {
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", espBoardDefinition("placa-esp32-s3"));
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

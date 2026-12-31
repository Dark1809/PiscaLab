// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Displays.h"

#include "simc/core/Semiconductors.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <cmath>

namespace simc {

namespace {

constexpr double kTableStep = 0.01; // V
constexpr int kTableSize = 1201;    // up to 12 V
const char* const kSegments[] = {"a", "b", "c", "d", "e", "f", "g", "dp"};

const std::vector<std::string> kSeg7Pins = {"e", "d", "COM1", "c", "dp", "b", "a", "COM2", "f", "g"};
const std::vector<std::string> kSeg7x4Pins = {"e", "d", "dp", "c", "g", "D4", "b", "D3", "D2", "f", "a", "D1"};

const std::vector<std::string>& segmentPins(bool four) { return four ? kSeg7x4Pins : kSeg7Pins; }

int indexOf(const std::vector<std::string>& pins, const std::string& name) {
    return int(std::find(pins.begin(), pins.end(), name) - pins.begin());
}

std::string number(double v) { return toSpiceNumber(v); }

// ".model" of an LED of this colour, as the LED part has it.
std::string ledModel(const std::string& name, int colour) {
    Diode led("D", Diode::Style::Led);
    led.setParameter("color", colour);
    return ".model " + name + " D (is=" + number(*led.parameter("is")) + " n=" + number(*led.parameter("n")) +
           " rs=" + number(*led.parameter("rs")) + ")\n";
}

std::string segmentBody(bool four, const GenericPart::Values& v) {
    const auto& pins = segmentPins(four);
    const auto node = [&](const std::string& name) { return "p" + std::to_string(indexOf(pins, name) + 1); };
    const bool anode = v[0] == 1.0;
    std::string out;
    for (int digit = 0; digit < (four ? 4 : 1); ++digit) {
        const std::string common = node(four ? "D" + std::to_string(digit + 1) : "COM1");
        for (const char* s : kSegments)
            out += "D" + std::to_string(digit + 1) + s + " " + (anode ? common + " " + node(s) : node(s) + " " + common) + " dseg\n";
        out += "Rl" + std::to_string(digit + 1) + " " + common + " 0 1e9\n";
    }
    for (const char* s : kSegments) out += std::string("Rs") + s + " " + node(s) + " 0 1e9\n";
    if (!four) out += "Rcom " + node("COM1") + " " + node("COM2") + " 1e-3\n";
    return out + ledModel("dseg", int(v[1]));
}

// Text LCD with the 16-pin header. The controller has weak pull-ups (about
// 40 kΩ) on the logic inputs. They end at 0.6 of the supply here: enough for a
// 1, and the pins of a 3.3 V chip, which hold so little current back at their
// own supply, do not look overloaded. Without anything on V0 the contrast is gone.
std::string lcdBody(const GenericPart::Values&) {
    std::string out = "Rvdd p2 p1 3.3k\nRv0 p3 p2 15k\nRe p6 p1 100k\n";
    for (int pin : {4, 5, 7, 8, 9, 10, 11, 12, 13, 14}) {
        const std::string p = std::to_string(pin);
        out += "Ru" + p + " p" + p + " p2 67k\nRd" + p + " p" + p + " p1 100k\n";
    }
    return out + "Rbl p15 bl 100\nDbl bl p16 dbl\nRla p15 0 1e9\nRlk p16 0 1e9\nRl1 p1 0 1e9\nRl2 p2 0 1e9\n" + ledModel("dbl", 4);
}

// Module with an I2C bus: GND, VCC and the two lines, whose pull-up
// resistors are on the module as in the ones for sale.
std::string busBody(int gnd, int vcc, int sda, int scl, double ohms) {
    const auto p = [](int pin) { return "p" + std::to_string(pin); };
    return "Rvcc " + p(vcc) + " " + p(gnd) + " " + number(ohms) + "\nRsda " + p(sda) + " " + p(vcc) + " 4.7k\nRscl " + p(scl) + " " +
           p(vcc) + " 4.7k\nRlg " + p(gnd) + " 0 1e9\nRlv " + p(vcc) + " 0 1e9\n";
}

// Module with SPI: what it draws, and pins that take almost nothing. `up`: the
// ones with a pull-up, which may stay open; `led`: the light behind a screen.
std::string spiBody(int pins, int gnd, int vcc, double ohms, std::vector<int> up, int led) {
    const auto p = [](int pin) { return "p" + std::to_string(pin); };
    std::string out = "Rvcc " + p(vcc) + " " + p(gnd) + " " + number(ohms) + "\nRlg " + p(gnd) + " 0 1e9\nRlv " + p(vcc) + " 0 1e9\n";
    for (int pin = 1; pin <= pins; ++pin) {
        if (pin == gnd || pin == vcc || pin == led) continue;
        const bool high = std::find(up.begin(), up.end(), pin) != up.end();
        out += "Rs" + std::to_string(pin) + " " + p(pin) + " " + (high ? p(vcc) + " 100k" : p(gnd) + " 1e6") + "\n";
    }
    if (led) out += "Rbl " + p(led) + " bl 33\nDbl bl " + p(gnd) + " dbl\nRll " + p(led) + " 0 1e9\n" + ledModel("dbl", 4);
    return out;
}

const std::vector<std::string> kLcdAddresses = {"0x27", "0x3F"};
const std::vector<std::string> kOledAddresses = {"0x3C", "0x3D"};

} // namespace

bool isSegmentKind(const std::string& kind) { return kind == "seg7" || kind == "seg7x4"; }
bool isLedMatrixKind(const std::string& kind) { return kind == "matrix8x8" || kind == "matrix32x8"; }
bool isSmartDisplayKind(const std::string& kind) {
    return kind == "oled12864" || kind == "oled12864spi" || isLedMatrixKind(kind) || colourSize(kind).first > 0 || lcdSize(kind).first > 0;
}
bool isDisplayKind(const std::string& kind) { return isSegmentKind(kind) || isSmartDisplayKind(kind); }

std::pair<int, int> lcdSize(const std::string& kind) {
    if (kind == "lcd1602" || kind == "lcd1602i2c") return {16, 2};
    if (kind == "lcd2004" || kind == "lcd2004i2c") return {20, 4};
    return {0, 0};
}

std::pair<int, int> colourSize(const std::string& kind) {
    if (kind == "tft240x320") return {240, 320};
    if (kind == "tft128x160") return {128, 160};
    if (kind == "tft240x240") return {240, 240};
    return {0, 0};
}

int displayAddress(const Component& part) {
    const auto v = part.parameter("address");
    if (!v) return -1;
    const auto names = part.choices("address");
    return int(std::stoul(names.at(size_t(*v)), nullptr, 16));
}

std::vector<GenericPart::Spec> displaySpecs() {
    using V = GenericPart::Values;
    const GenericPart::Param common{"common", "", 0.0, 0.0, 1.0, {"cathode", "anode"}};
    const GenericPart::Param colour{"color", "", 0.0, 0.0, 4.0, {"red", "green", "blue", "yellow", "white"}};
    const GenericPart::Param lcdScreen{"screen", "", 0.0, 0.0, 1.0, {"lcd-blue", "lcd-green"}};
    const GenericPart::Param oledScreen{"screen", "", 0.0, 0.0, 1.0, {"white", "blue"}};
    const GenericPart::Param lcdAddress{"address", "", 0.0, 0.0, 1.0, kLcdAddresses};
    const GenericPart::Param oledAddress{"address", "", 0.0, 0.0, 1.0, kOledAddresses};

    std::vector<GenericPart::Spec> s;
    s.push_back({"seg7", "DS", kSeg7Pins, {common, colour}, nullptr, [](const V& v) { return segmentBody(false, v); }});
    s.back().optionalPins = {"dp"};
    s.back().ties = {{"COM1", "COM"}, {"COM2", "COM"}};
    s.push_back({"seg7x4", "DS", kSeg7x4Pins, {common, colour}, nullptr, [](const V& v) { return segmentBody(true, v); }});
    s.back().optionalPins = {"dp"};
    for (const char* kind : {"lcd1602", "lcd2004"}) {
        s.push_back({kind, "LCD",
                     {"VSS", "VDD", "V0", "RS", "RW", "E", "D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "A", "K"},
                     {lcdScreen}, nullptr, lcdBody});
        // With 4 data wires (the usual way) D0 to D3 stay open.
        s.back().optionalPins = {"D0", "D1", "D2", "D3"};
    }
    for (const char* kind : {"lcd1602i2c", "lcd2004i2c"})
        s.push_back({kind, "LCD", {"GND", "VCC", "SDA", "SCL"}, {lcdAddress, lcdScreen}, nullptr,
                     [](const V&) { return busBody(1, 2, 3, 4, 220.0); }});
    s.push_back({"oled12864", "OLED", {"GND", "VCC", "SCL", "SDA"}, {oledAddress, oledScreen}, nullptr,
                 [](const V&) { return busBody(1, 2, 4, 3, 330.0); }});
    s.push_back({"oled12864spi", "OLED", {"GND", "VCC", "D0", "D1", "RES", "DC", "CS"}, {oledScreen}, nullptr,
                 [](const V&) { return spiBody(7, 1, 2, 330.0, {5, 7}, 0); }});
    // The colour screens with the pins and names of the usual modules. Nothing
    // is read from them yet, so MISO may stay open.
    s.push_back({"tft240x320", "TFT", {"VCC", "GND", "CS", "RST", "DC", "MOSI", "SCK", "LED", "MISO"}, {}, nullptr,
                 [](const V&) { return spiBody(9, 2, 1, 330.0, {3, 4}, 8); }});
    s.back().optionalPins = {"MISO"};
    s.push_back({"tft128x160", "TFT", {"LED", "SCK", "SDA", "A0", "RST", "CS", "GND", "VCC"}, {}, nullptr,
                 [](const V&) { return spiBody(8, 7, 8, 1000.0, {5, 6}, 1); }});
    s.push_back({"tft240x240", "TFT", {"GND", "VCC", "SCL", "SDA", "RES", "DC", "BLK"}, {}, nullptr,
                 [](const V&) { return spiBody(7, 1, 2, 100.0, {5, 7}, 0); }});
    s.back().optionalPins = {"BLK"};
    for (const char* kind : {"matrix8x8", "matrix32x8"})
        s.push_back({kind, "MT", {"VCC", "GND", "DIN", "CS", "CLK"}, {colour}, nullptr,
                     [ohms = std::string(kind) == "matrix8x8" ? 100.0 : 25.0](const V&) { return spiBody(5, 2, 1, ohms, {}, 0); }});
    return s;
}

SegmentLight::SegmentLight(const Component& part)
    : digits_(part.kindId() == "seg7x4" ? 4 : 1), anode_(part.parameter("common").value_or(0.0) == 1.0) {
    Diode led("D", Diode::Style::Led);
    led.setParameter("color", part.parameter("color").value_or(0.0));
    table_.reserve(kTableSize);
    for (int i = 0; i < kTableSize; ++i) table_.push_back(std::max(0.0, led.currentAt(i * kTableStep)));
}

double SegmentLight::currentAt(double volts) const {
    if (!(volts > 0.0)) return 0.0;
    const double at = std::min(volts / kTableStep, double(kTableSize - 1));
    const size_t i = std::min(size_t(at), size_t(kTableSize - 2));
    return table_[i] + (table_[i + 1] - table_[i]) * (at - double(i));
}

std::vector<double> SegmentLight::currents(const std::function<double(int pin)>& volts) const {
    const auto& pins = segmentPins(digits_ == 4);
    std::vector<double> out;
    out.reserve(size_t(count()));
    double at[8];
    for (int s = 0; s < 8; ++s) at[s] = volts(indexOf(pins, kSegments[s]));
    for (int digit = 0; digit < digits_; ++digit) {
        const double common = volts(indexOf(pins, digits_ == 4 ? "D" + std::to_string(digit + 1) : "COM1"));
        for (double v : at) out.push_back(currentAt(anode_ ? common - v : v - common));
    }
    return out;
}

double SegmentLight::brightness(double amps) {
    if (amps < 50e-6) return 0.0;
    return std::min(1.0, std::sqrt(amps / 2e-3)); // the eye is not linear
}

} // namespace simc

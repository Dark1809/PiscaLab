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

#include "simc/core/GenericParts.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace simc {

// What a display shows at one instant (docs/displays.md).
struct DisplayFrame {
    bool on = false; // has supply; a dark screen may still be on
    // LCD and OLED: one byte per dot, 0 (off) to 255.
    int width = 0, height = 0;
    std::vector<std::uint8_t> dots;
    // Colour screens: 0xRRGGBB of each dot instead, as they look with all the
    // light behind them.
    std::shared_ptr<const std::vector<std::uint32_t>> colours;
    // LCD: how dark the dots get (0 = nothing to see) and how much the dots
    // that are off show too (contrast turned up too far); light behind them.
    double contrast = 1.0, ghost = 0.0, backlight = 0.0;
    // 7 segments: brightness 0..1 of a, b, c, d, e, f, g, dp of each digit,
    // from the left.
    std::vector<double> segments;
    // Text LCD: what is written, one string per line (dots only otherwise).
    std::vector<std::string> text;
};

// The display parts: kinds of GenericPart, in the group "displays".
//   seg7, seg7x4        one digit, and four digits that share the segments
//   lcd1602, lcd2004    text LCD, 16-pin header
//   lcd1602i2c, lcd2004i2c   the same with an I2C adapter
//   oled12864, oled12864spi   128x64 dots, I2C or SPI
//   tft240x320, tft128x160, tft240x240   colour screens, SPI
//   matrix8x8, matrix32x8   LEDs with 1 or 4 MAX7219 drivers
bool isDisplayKind(const std::string& kind);
bool isSegmentKind(const std::string& kind);
bool isLedMatrixKind(const std::string& kind);
// Dots of a colour screen kind; {0, 0} for the others.
std::pair<int, int> colourSize(const std::string& kind);
// Displays that a program talks to (all but the 7 segments).
bool isSmartDisplayKind(const std::string& kind);
// Columns and lines of a text LCD kind; {0, 0} for the others.
std::pair<int, int> lcdSize(const std::string& kind);
// I2C address chosen in the part (7 bits), or -1 when it has none.
int displayAddress(const Component& part);

std::vector<GenericPart::Spec> displaySpecs();

// Light of the segments of a 7-segment part, from the pin voltages.
class SegmentLight {
public:
    explicit SegmentLight(const Component& part);
    int count() const { return digits_ * 8; }
    // Current (A) of each segment, in the order of DisplayFrame::segments.
    std::vector<double> currents(const std::function<double(int pin)>& volts) const;
    // How bright a segment looks with this average current: 0..1.
    static double brightness(double amps);

private:
    double currentAt(double volts) const;
    int digits_ = 1;
    bool anode_ = false;
    std::vector<double> table_; // current for 0, 10 mV, 20 mV...
};

} // namespace simc

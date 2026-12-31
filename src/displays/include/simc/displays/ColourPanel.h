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

#include "simc/core/Displays.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace simc::displays {

// How a colour screen is built: what its controller does is the same in all.
struct ColourGlass {
    int width, height;             // dots of the glass, upright
    int memoryWidth, memoryHeight; // of the controller; the glass shows its first ones
    bool mirrorColumns, mirrorLines; // the glass is mounted turned
    bool bgr;                      // wired blue first
    bool ips;                      // dark at rest, and shows the inverse of what the memory says
};

// Controller of the small colour screens (ILI9341, ST7735, ST7789): the
// commands that their datasheets share.
class ColourPanel {
public:
    explicit ColourPanel(const ColourGlass& glass);

    void powerOn(); // the memory comes up with anything in it
    void reset();   // pin or command: the memory stays
    void byte(bool data, std::uint8_t value);
    // True once a program turned the screen on.
    bool ready() const { return seenOn_; }
    void draw(DisplayFrame& frame) const;

private:
    void command();
    void write(std::uint8_t value);
    void put(std::uint32_t rgb);

    ColourGlass glass_;
    std::vector<std::uint32_t> memory_; // 0xRRGGBB, first component in the high bits
    std::uint8_t command_ = 0;
    std::array<std::uint8_t, 8> values_{};
    std::size_t count_ = 0; // values of this command so far
    bool drawing_ = false;  // memory write
    std::uint32_t pixel_ = 0;
    int part_ = 0;          // bytes of the pixel so far
    int format_ = 6;        // 3: 12 bits, 5: 16 bits, 6: 18 bits
    std::uint8_t order_ = 0; // MADCTL
    int x_ = 0, y_ = 0, x0_ = 0, x1_ = 0, y0_ = 0, y1_ = 0;
    int fixed_ = 0, scrolling_ = 0, scrollAt_ = 0;
    bool awake_ = false, on_ = false, inverted_ = false, seenOn_ = false;
    mutable std::shared_ptr<const std::vector<std::uint32_t>> shown_; // empty: draw again
};

} // namespace simc::displays

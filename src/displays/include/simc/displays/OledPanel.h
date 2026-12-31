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
#include <vector>

namespace simc::displays {

// Controller of the common 128x64 OLED modules, over I2C (the one that the
// Adafruit_SSD1306 and U8g2 libraries drive). Not here: the scroll commands
// and the fade of the real chip.
class OledPanel {
public:
    static constexpr int kWidth = 128, kHeight = 64;

    void reset() { *this = OledPanel(); }
    void start();                  // the module was addressed for writing
    void byte(std::uint8_t value); // and got this
    // With SPI a wire says which of the two it is, not the bytes.
    void byte(bool drawing, std::uint8_t value) { drawing ? data(value) : command(value); }
    // True once a program turned the screen on.
    bool ready() const { return seenOn_; }
    void draw(DisplayFrame& frame) const;

private:
    void command(std::uint8_t c);
    void data(std::uint8_t value);

    std::array<std::uint8_t, kWidth * kHeight / 8> memory_{};
    std::vector<std::uint8_t> pending_; // command that waits for its values
    int needs_ = 0;
    enum class Next { Control, OneCommand, OneData, Commands, Data } next_ = Next::Control;
    int mode_ = 2; // 0: along the lines, 1: down the columns, 2: inside a page
    int column_ = 0, page_ = 0;
    int firstColumn_ = 0, lastColumn_ = kWidth - 1, firstPage_ = 0, lastPage_ = 7;
    int startLine_ = 0, offset_ = 0, lines_ = kHeight, contrast_ = 0x7F;
    bool mirrorColumns_ = false, mirrorLines_ = false;
    bool on_ = false, pump_ = false, all_ = false, inverted_ = false, seenOn_ = false;
};

} // namespace simc::displays

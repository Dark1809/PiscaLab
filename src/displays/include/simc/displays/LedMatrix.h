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

// Chain of MAX7219 drivers, each with 8 x 8 LEDs, the first one at the right
// end as in the modules for sale. Each digit of the driver is a line.
class LedMatrix {
public:
    explicit LedMatrix(int modules) : chips_(size_t(modules)) {}

    void reset(); // power-on: everything off
    void shift(bool bit) { bits_ = bits_ << 1 | std::uint64_t(bit); }
    void shift(std::uint8_t byte) { bits_ = bits_ << 8 | byte; }
    void load(); // CS going up: each driver takes its 16 bits
    // True once a program turned a driver on.
    bool ready() const { return seenOn_; }
    void draw(DisplayFrame& frame) const;

private:
    struct Chip {
        std::array<std::uint8_t, 8> digits{};
        std::uint8_t decode = 0, intensity = 0, last = 0;
        bool on = false, test = false;
    };
    std::vector<Chip> chips_;
    std::uint64_t bits_ = 0;
    bool seenOn_ = false;
};

} // namespace simc::displays

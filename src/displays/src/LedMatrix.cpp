// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/displays/LedMatrix.h"

#include <cmath>

namespace simc::displays {

namespace {
// Code B of the datasheet: 0 to 9, -, E, H, L, P and blank, as segments A to G
// in bits 6 to 0.
constexpr std::uint8_t kCodeB[16] = {0x7E, 0x30, 0x6D, 0x79, 0x33, 0x5B, 0x5F, 0x70, 0x7F, 0x7B, 0x01, 0x4F, 0x37, 0x0E, 0x67, 0x00};
}

void LedMatrix::reset() {
    chips_.assign(chips_.size(), Chip());
    bits_ = 0;
    seenOn_ = false;
}

void LedMatrix::load() {
    std::uint64_t bits = bits_;
    for (auto& c : chips_) { // the last 16 bits are still in the first driver
        const int address = int(bits >> 8 & 0x0F);
        const auto value = std::uint8_t(bits);
        bits >>= 16;
        if (address >= 1 && address <= 8) c.digits[size_t(address - 1)] = value;
        else if (address == 0x9) c.decode = value;
        else if (address == 0xA) c.intensity = value & 0x0F;
        else if (address == 0xB) c.last = value & 0x07;
        else if (address == 0xC) seenOn_ |= c.on = value & 1;
        else if (address == 0xF) c.test = value & 1;
    }
}

void LedMatrix::draw(DisplayFrame& f) const {
    const int count = int(chips_.size());
    f.width = 8 * count;
    f.height = 8;
    f.dots.assign(size_t(f.width * 8), 0);
    for (int i = 0; i < count; ++i) {
        const Chip& c = chips_[size_t(i)];
        if (!c.on && !c.test) continue;
        // Lit (2 n + 1) / 32 of the time; the eye is not linear.
        const double share = c.test ? 1.0 : (2 * c.intensity + 1) / 31.0;
        const auto light = std::uint8_t(std::lround(80 + 175 * std::sqrt(share)));
        for (int y = 0; y < 8; ++y) {
            if (!c.test && y > c.last) continue;
            std::uint8_t lit = c.digits[size_t(y)];
            if (c.decode >> y & 1) lit = std::uint8_t((lit & 0x80) | kCodeB[lit & 0x0F]);
            if (c.test) lit = 0xFF;
            for (int x = 0; x < 8; ++x)
                if (lit >> (7 - x) & 1) f.dots[size_t(y * f.width + 8 * (count - 1 - i) + x)] = light;
        }
    }
}

} // namespace simc::displays

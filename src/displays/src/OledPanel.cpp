// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/displays/OledPanel.h"

namespace simc::displays {

namespace {

// How many values follow each command.
int valuesAfter(std::uint8_t c) {
    switch (c) {
    case 0x20: case 0x81: case 0x8D: case 0xA8: case 0xD3: case 0xD5: case 0xD8: case 0xD9: case 0xDA: case 0xDB: return 1;
    case 0x21: case 0x22: case 0xA3: return 2;
    case 0x29: case 0x2A: return 5;
    case 0x26: case 0x27: return 6;
    default: return 0;
    }
}

} // namespace

void OledPanel::start() { next_ = Next::Control; }

void OledPanel::byte(std::uint8_t v) {
    switch (next_) {
    case Next::Control: // bit 7: only one byte follows; bit 6: it is a drawing
        next_ = v & 0x80 ? (v & 0x40 ? Next::OneData : Next::OneCommand) : (v & 0x40 ? Next::Data : Next::Commands);
        break;
    case Next::OneCommand:
        command(v);
        next_ = Next::Control;
        break;
    case Next::OneData:
        data(v);
        next_ = Next::Control;
        break;
    case Next::Commands: command(v); break;
    case Next::Data: data(v); break;
    }
}

void OledPanel::command(std::uint8_t v) {
    if (needs_ == 0) {
        pending_.assign(1, v);
        needs_ = valuesAfter(v);
    } else {
        pending_.push_back(v);
        --needs_;
    }
    if (needs_ > 0) return;
    const std::uint8_t c = pending_[0];
    const int a = pending_.size() > 1 ? pending_[1] : 0, b = pending_.size() > 2 ? pending_[2] : 0;
    if (c <= 0x0F) column_ = (column_ & 0x70) | c;
    else if (c <= 0x1F) column_ = (column_ & 0x0F) | ((c & 0x07) << 4);
    else if (c >= 0x40 && c <= 0x7F) startLine_ = c & 0x3F;
    else if (c >= 0xB0 && c <= 0xB7) page_ = c & 7;
    else if (c >= 0xC0 && c <= 0xCF) mirrorLines_ = c & 8;
    else
        switch (c) {
        case 0x20: mode_ = a & 3; break;
        case 0x21:
            column_ = firstColumn_ = a & 0x7F;
            lastColumn_ = b & 0x7F;
            break;
        case 0x22:
            page_ = firstPage_ = a & 7;
            lastPage_ = b & 7;
            break;
        case 0x81: contrast_ = a; break;
        case 0x8D: pump_ = a & 0x04; break;
        case 0xA0: case 0xA1: mirrorColumns_ = c & 1; break;
        case 0xA4: case 0xA5: all_ = c & 1; break;
        case 0xA6: case 0xA7: inverted_ = c & 1; break;
        case 0xA8: lines_ = (a & 0x3F) + 1; break;
        case 0xAE: case 0xAF:
            on_ = c & 1;
            seenOn_ |= on_;
            break;
        case 0xD3: offset_ = a & 0x3F; break;
        default: break; // timing and voltages: nothing to see
        }
}

void OledPanel::data(std::uint8_t v) {
    memory_[size_t(page_ * kWidth + (mirrorColumns_ ? kWidth - 1 - column_ : column_))] = v;
    if (mode_ == 2) {
        column_ = (column_ + 1) % kWidth;
        return;
    }
    const auto next = [](int& at, int first, int last, int size) {
        const bool end = at == last;
        at = end ? first : (at + 1) % size;
        return end;
    };
    if (mode_ == 1) {
        if (next(page_, firstPage_, lastPage_, 8)) next(column_, firstColumn_, lastColumn_, kWidth);
    } else if (next(column_, firstColumn_, lastColumn_, kWidth)) {
        next(page_, firstPage_, lastPage_, 8);
    }
}

void OledPanel::draw(DisplayFrame& f) const {
    f.width = kWidth;
    f.height = kHeight;
    f.dots.assign(size_t(kWidth * kHeight), 0);
    if (!on_ || !pump_) return; // without the pump the dots have no voltage
    const std::uint8_t light = std::uint8_t(110 + contrast_ * 145 / 255);
    // The glass is mounted turned: column 127 of the chip is on the left and
    // its first line at the bottom, so programs mirror both.
    for (int y = 0; y < kHeight; ++y) {
        const int line = mirrorLines_ ? y : kHeight - 1 - y;
        if (line >= lines_) continue;
        const int row = (line + startLine_ + offset_) % kHeight;
        for (int x = 0; x < kWidth; ++x) {
            const bool dot = all_ || ((memory_[size_t(row / 8 * kWidth + kWidth - 1 - x)] >> (row % 8)) & 1);
            if (dot != inverted_) f.dots[size_t(y * kWidth + x)] = light;
        }
    }
}

} // namespace simc::displays

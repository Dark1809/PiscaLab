// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/displays/ColourPanel.h"

#include <algorithm>
#include <utility>

namespace simc::displays {

namespace {
constexpr std::uint8_t kMirrorLines = 0x80, kMirrorColumns = 0x40, kExchange = 0x20, kBgr = 0x08;
}

ColourPanel::ColourPanel(const ColourGlass& glass)
    : glass_(glass), memory_(size_t(glass.memoryWidth) * size_t(glass.memoryHeight), 0) {
    reset();
}

void ColourPanel::powerOn() {
    // Always the same dots, so that two runs show the same.
    std::uint32_t noise = 0x2545F491;
    for (auto& dot : memory_) {
        noise ^= noise << 13;
        noise ^= noise >> 17;
        noise ^= noise << 5;
        dot = noise & 0xFFFFFF;
    }
    seenOn_ = false;
    reset();
}

void ColourPanel::reset() {
    command_ = 0;
    count_ = 0;
    drawing_ = false;
    part_ = 0;
    format_ = 6;
    order_ = 0;
    x_ = y_ = x0_ = y0_ = 0;
    x1_ = glass_.memoryWidth - 1;
    y1_ = glass_.memoryHeight - 1;
    fixed_ = scrollAt_ = 0;
    scrolling_ = glass_.memoryHeight;
    awake_ = on_ = inverted_ = false;
    shown_.reset();
}

void ColourPanel::byte(bool data, std::uint8_t v) {
    if (data) {
        if (drawing_) write(v);
        else if (count_ < values_.size()) {
            values_[count_++] = v;
            command();
        }
        return;
    }
    command_ = v;
    count_ = 0;
    drawing_ = v == 0x2C || v == 0x3C; // write the memory, and go on writing it
    part_ = 0;
    if (v == 0x2C) {
        x_ = x0_;
        y_ = y0_;
    }
    command();
}

// Called with the command and again with each of its values.
void ColourPanel::command() {
    const auto pair = [this](size_t i) { return values_[i] << 8 | values_[i + 1]; };
    switch (command_) {
    case 0x01: reset(); return;
    case 0x10: case 0x11: awake_ = command_ & 1; break;
    case 0x20: case 0x21: inverted_ = command_ & 1; break;
    case 0x28: case 0x29: on_ = command_ & 1; break;
    case 0x2A: case 0x2B:
        if (count_ == 4) {
            (command_ == 0x2A ? x0_ : y0_) = pair(0);
            (command_ == 0x2A ? x1_ : y1_) = pair(2);
        }
        return;
    case 0x33: // fixed lines at the top, lines that scroll, fixed at the bottom
        if (count_ != 6) return;
        fixed_ = pair(0);
        scrolling_ = pair(2);
        break;
    case 0x37:
        if (count_ != 2) return;
        scrollAt_ = pair(0);
        break;
    case 0x36:
        if (count_ == 1) order_ = values_[0];
        break;
    case 0x3A:
        if (count_ == 1) format_ = values_[0] & 7;
        return;
    default: return; // timing, voltages, gamma: nothing to see
    }
    seenOn_ |= on_ && awake_;
    shown_.reset();
}

void ColourPanel::write(std::uint8_t v) {
    const auto five = [](std::uint32_t c) { return c << 3 | c >> 2; };
    pixel_ = pixel_ << 8 | v;
    ++part_;
    if (format_ == 5 && part_ == 2) {
        const std::uint32_t p = pixel_ & 0xFFFF, g = p >> 5 & 0x3F;
        put(five(p >> 11) << 16 | (g << 2 | g >> 4) << 8 | five(p & 0x1F));
        part_ = 0;
    } else if (format_ == 3 && part_ == 3) { // two dots in three bytes
        for (const std::uint32_t p : {pixel_ >> 12 & 0xFFF, pixel_ & 0xFFF})
            put((p >> 8) * 0x11 << 16 | (p >> 4 & 15) * 0x11 << 8 | (p & 15) * 0x11);
        part_ = 0;
    } else if (part_ == 3) {
        put((pixel_ & 0xFCFCFC) | (pixel_ >> 6 & 0x030303));
        part_ = 0;
    }
}

void ColourPanel::put(std::uint32_t rgb) {
    int column = x_, line = y_;
    if (order_ & kExchange) std::swap(column, line);
    if (order_ & kMirrorColumns) column = glass_.memoryWidth - 1 - column;
    if (order_ & kMirrorLines) line = glass_.memoryHeight - 1 - line;
    if (column >= 0 && column < glass_.memoryWidth && line >= 0 && line < glass_.memoryHeight) {
        if (bool(order_ & kBgr) != glass_.bgr) rgb = (rgb & 0xFF) << 16 | (rgb & 0xFF00) | rgb >> 16;
        auto& dot = memory_[size_t(line) * size_t(glass_.memoryWidth) + size_t(column)];
        if (dot != rgb) shown_.reset();
        dot = rgb;
    }
    if (x_++ < x1_) return;
    x_ = x0_;
    if (y_++ >= y1_) y_ = y0_;
}

void ColourPanel::draw(DisplayFrame& f) const {
    f.width = glass_.width;
    f.height = glass_.height;
    if (!shown_) {
        auto out = std::make_shared<std::vector<std::uint32_t>>(size_t(f.width) * size_t(f.height), glass_.ips ? 0x000000u : 0xFFFFFFu);
        if (awake_ && on_) {
            const std::uint32_t turn = inverted_ != glass_.ips ? 0xFFFFFF : 0;
            for (int y = 0; y < f.height; ++y) {
                int line = glass_.mirrorLines ? f.height - 1 - y : y;
                if (scrolling_ > 0 && line >= fixed_ && line < fixed_ + scrolling_)
                    line = fixed_ + ((line - fixed_ + scrollAt_ - fixed_) % scrolling_ + scrolling_) % scrolling_;
                if (line >= glass_.memoryHeight) continue;
                const std::uint32_t* from = &memory_[size_t(line) * size_t(glass_.memoryWidth)];
                std::uint32_t* to = &(*out)[size_t(y) * size_t(f.width)];
                for (int x = 0; x < f.width; ++x) to[x] = from[glass_.mirrorColumns ? f.width - 1 - x : x] ^ turn;
            }
        }
        shown_ = std::move(out);
    }
    f.colours = shown_;
}

} // namespace simc::displays

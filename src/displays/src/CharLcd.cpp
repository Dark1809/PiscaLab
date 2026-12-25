// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/displays/CharLcd.h"

#include "simc/displays/Font5x8.h"

#include <cmath>

namespace simc::displays {

namespace {
constexpr int kLine = 40;               // characters of memory of each line
constexpr double kBlinkPeriod = 0.82;   // s
// How long a command takes, and clear or home, at the usual clock (270 kHz).
constexpr double kBusy = 37e-6, kBusyClear = 1.52e-3; // s
} // namespace

CharLcd::CharLcd(int columns, int lines) : columns_(columns), lines_(lines) { reset(); }

void CharLcd::reset() {
    text_.fill(' ');
    drawings_.fill(0);
    at_ = shift_ = 0;
    step_ = 1;
    toDrawings_ = scroll_ = on_ = cursor_ = blink_ = two_ = half_ = e_ = ready_ = reading_ = false;
    wide_ = true;
    busyUntil_ = -1.0;
}

std::uint8_t CharLcd::readable(bool rs, double time) const {
    if (!rs) return std::uint8_t((time < busyUntil_ ? 0x80 : 0) | (at_ & 0x7F));
    return toDrawings_ ? drawings_[size_t(at_ & 0x3F)] : text_[size_t(at_)];
}

void CharLcd::bus(bool rs, bool rw, bool e, std::uint8_t data, double time) {
    const bool take = e_ && !e;
    if (e && !rw) reading_ = false;
    else if (e && rw && !reading_) {
        reading_ = true;
        const std::uint8_t value = readable(rs, time);
        shown_ = wide_ ? value : std::uint8_t(half_ ? value << 4 : value & 0xF0);
    }
    if (!e) reading_ = false;
    e_ = e;
    if (!take) return;
    if (!wide_ && !half_) {
        high_ = data & 0xF0;
        half_ = true;
        return;
    }
    const std::uint8_t value = wide_ ? data : std::uint8_t(high_ | (data >> 4));
    half_ = false;
    if (rw) {
        if (rs) advance(step_); // a read moves on like a write
        return;
    }
    if (rs) write(value);
    else command(value);
    busyUntil_ = time + (!rs && value && value < 4 ? kBusyClear : kBusy);
}

void CharLcd::command(std::uint8_t c) {
    if (c & 0x80) { // where to write
        at_ = c & 0x7F;
        toDrawings_ = false;
    } else if (c & 0x40) {
        at_ = c & 0x3F;
        toDrawings_ = true;
    } else if (c & 0x20) { // number of wires and lines
        wide_ = c & 0x10;
        two_ = c & 0x08;
        ready_ = true;
    } else if (c & 0x10) { // move the cursor or the whole text
        const int step = c & 0x04 ? 1 : -1;
        if (c & 0x08) shift(-step);
        else advance(step);
    } else if (c & 0x08) {
        on_ = c & 0x04;
        cursor_ = c & 0x02;
        blink_ = c & 0x01;
    } else if (c & 0x04) {
        step_ = c & 0x02 ? 1 : -1;
        scroll_ = c & 0x01;
    } else if (c & 0x03) { // home, and clear
        at_ = shift_ = 0;
        toDrawings_ = false;
        if (c == 0x01) {
            text_.fill(' ');
            step_ = 1;
        }
    }
}

void CharLcd::write(std::uint8_t value) {
    if (toDrawings_) {
        drawings_[size_t(at_ & 0x3F)] = value & 0x1F;
    } else {
        text_[size_t(at_)] = value;
        if (scroll_) shift(step_);
    }
    advance(step_);
}

void CharLcd::advance(int step) {
    if (toDrawings_) {
        at_ = (at_ + step) & 0x3F;
        return;
    }
    // Two lines: 0x00-0x27 and 0x40-0x67. One line: 0x00-0x4F.
    const int count = 2 * kLine;
    int n = two_ ? (at_ & 0x3F) % kLine + (at_ & 0x40 ? kLine : 0) : at_ % count;
    n = (n + step + count) % count;
    at_ = two_ && n >= kLine ? 0x40 + n - kLine : n;
}

void CharLcd::shift(int step) {
    const int length = two_ ? kLine : 2 * kLine;
    shift_ = (shift_ + step + length) % length;
}

int CharLcd::address(int line, int column) const {
    // The third and fourth lines are the continuation of the first two.
    const int from = column + (line >= 2 ? columns_ : 0) + shift_;
    if (!two_) return from % (2 * kLine);
    return (line & 1 ? 0x40 : 0) + from % kLine;
}

void CharLcd::draw(DisplayFrame& f, double time) const {
    f.width = columns_ * 6 - 1;
    f.height = lines_ * 9 - 1;
    f.dots.assign(size_t(f.width * f.height), 0);
    f.text.assign(size_t(lines_), std::string());
    const bool dark = std::fmod(time, kBlinkPeriod) > kBlinkPeriod / 2;
    for (int line = 0; line < lines_; ++line) {
        for (int column = 0; column < columns_; ++column) {
            const auto put = [&](int row, std::uint8_t bits) {
                for (int x = 0; x < 5; ++x)
                    if (bits & (0x10 >> x)) f.dots[size_t((line * 9 + row) * f.width + column * 6 + x)] = 255;
            };
            if (!ready_) {
                if (line % 2 == 0)
                    for (int row = 0; row < 7; ++row) put(row, 0x1F);
                continue;
            }
            const int a = address(line, column);
            if (!two_ && line % 2 == 1) { // set up for one line: the other is not driven
                f.text[size_t(line)] += ' ';
                continue;
            }
            const std::uint8_t code = text_[size_t(a)];
            f.text[size_t(line)] += on_ && code >= 0x20 && code < 0x7F ? char(code) : on_ && code != ' ' ? '?' : ' ';
            if (!on_) continue;
            const auto rows = glyph(code);
            for (int row = 0; row < 8; ++row)
                put(row, code < 16 ? drawings_[size_t((code & 7) * 8 + row)] : rows[size_t(row)]);
            if (toDrawings_ || a != at_) continue;
            if (cursor_) put(7, 0x1F);
            if (blink_ && dark)
                for (int row = 0; row < 8; ++row) put(row, 0x1F);
        }
    }
}

} // namespace simc::displays

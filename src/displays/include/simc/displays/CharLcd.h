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
#include <optional>
#include <string>

namespace simc::displays {

// Text LCD controller, the one nearly every 16x2 and 20x4 module has (the
// LiquidCrystal libraries talk to it). It takes a command or a character at
// each falling edge of E, and with RW high it shows on the data wires, while E
// is high, either the busy flag with the address or a character of its memory.
// The busy flag keeps the time of the real chip; a command that comes too
// early is taken anyway.
class CharLcd {
public:
    CharLcd(int columns, int lines);

    // Power-on: one line, screen off, so the first line shows solid blocks
    // until a program sets the display up.
    void reset();
    // Levels of RS, RW, E and D0..D7 (bit 0 = D0) at `time` (s).
    void bus(bool rs, bool rw, bool e, std::uint8_t data, double time = 0.0);
    // What the display puts on D0..D7 now; nothing when it is not being read.
    // With 4 data wires only D4..D7 count.
    std::optional<std::uint8_t> output() const { return reading_ ? std::optional(shown_) : std::nullopt; }
    bool eightWires() const { return wide_; }
    // True once a program has sent the set-up command.
    bool ready() const { return ready_; }

    // Dots and text at `time` (s): the block cursor blinks.
    void draw(DisplayFrame& frame, double time) const;

private:
    std::uint8_t readable(bool rs, double time) const;
    void command(std::uint8_t c);
    void write(std::uint8_t value);
    void advance(int step);
    void shift(int step);
    int address(int line, int column) const; // of DDRAM, with the shift

    int columns_, lines_;
    std::array<std::uint8_t, 0x80> text_{};
    std::array<std::uint8_t, 0x40> drawings_{}; // characters 0 to 7
    int at_ = 0;            // next address, of the text or of the drawings
    bool toDrawings_ = false;
    int shift_ = 0;
    int step_ = 1;          // cursor moves right (1) or left (-1)
    bool scroll_ = false;   // the text moves instead of the cursor
    bool on_ = false, cursor_ = false, blink_ = false;
    bool wide_ = true;      // 8 data wires
    bool two_ = false;      // two lines
    bool half_ = false;     // got the first half of a byte
    std::uint8_t high_ = 0;
    bool e_ = false, ready_ = false;
    bool reading_ = false;      // read, with E high
    std::uint8_t shown_ = 0;
    double busyUntil_ = -1.0;
};

} // namespace simc::displays

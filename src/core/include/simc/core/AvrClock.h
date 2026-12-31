// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Where the clock of an AVR comes from: the CKSEL fuses, as in the chapter
// "System Clock and Clock Options" of each datasheet, and the crystal or the
// signal wired to its XTAL pins.
#pragma once

#include "simc/core/BoxPart.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace simc {

enum class AvrClockSource {
    Internal,    // the RC oscillator, the 128 kHz one or the PLL
    Crystal,     // a crystal between XTAL1 and XTAL2
    FullSwing,   // the same, with the "full swing" amplifier
    LowCrystal,  // a 32.768 kHz crystal
    External,    // a signal at XTAL1
    ExternalRc,  // resistor and capacitor (ATmega8, 16 and 32): not simulated
    Reserved
};

struct AvrClockOption {
    AvrClockSource source = AvrClockSource::Reserved;
    double low = 0, high = 0; // Hz: the one of the oscillator, or the range for the crystal
    int cksel = 0;            // the value the app writes for it
    int startUp = 3;          // and the SUT bits
    // The frequency nearest to `hz` that this crystal may have.
    double fit(double hz) const;
};

struct AvrClockChip {
    std::vector<AvrClockOption> options; // without the reserved ones
    bool divideBy8 = false;              // it has the CKDIV8 fuse and CLKPR
    double fastest = 20e6;               // with a 5 V supply
    int factoryFuse = 0;                 // low fuse of a new chip
    // I/O pins that share the crystal pins, or empty.
    std::string xtal1, xtal2;
};
// nullptr: not an AVR.
const AvrClockChip* avrClockChip(const std::string& chip);
// What a low fuse byte chooses.
AvrClockOption avrClockOption(const std::string& chip, int lowFuse);
// The low fuse for an option; the other bits come from `before`.
int avrLowFuse(const AvrClockOption& option, int before, bool divideBy8);
bool avrDividesBy8(const std::string& chip, int lowFuse);

// Writes the fuse in the part (-1: the ideal clock of the Clock field). The
// crystal pins become I/O pins, or the other way round.
void setLowFuse(BoxDefinition& def, int lowFuse);
// The part has no crystal pins: a board, with its crystal (Clock field) on it.
bool hasOwnCrystal(const BoxDefinition& def);

// What a chip has for clock in a circuit.
struct ChipClock {
    bool runs = true;
    double oscillator = 16e6; // Hz
    bool divideBy8 = false;
};
// The clock of every microcontroller of a circuit about to be simulated, by
// reference. `programFuse`: the low fuse written in the program of a part,
// which goes before the one of the drawing, or -1. A fast generator that only
// feeds XTAL1 is stopped: the chip knows its frequency, and ngspice would have
// to follow every one of its millions of edges.
std::map<std::string, ChipClock> prepareClocks(Circuit& circuit, const NetMap& nets, Diagnostics& diag,
                                               const std::function<int(const BoxDefinition&)>& programFuse = {});

} // namespace simc

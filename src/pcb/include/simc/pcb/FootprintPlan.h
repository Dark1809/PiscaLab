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

#include "simc/pcb/Footprint.h"

#include <string>
#include <vector>

namespace simc::pcb {

// The measures of a part as its datasheet gives them, in mm. The pads are
// computed from the legs.
struct FootprintPlan {
    enum class Kind { TwoRows, OneRow, FourSides } kind = Kind::TwoRows;
    bool surfaceMount = false;
    int pins = 8;
    double pitch = 2.54; // from the middle of one leg to the next one
    // Between the two rows. With holes: from middle to middle of the legs.
    // Surface mount: from tip to tip ("E" or "HE").
    double span = 7.62;
    double lead = 0.5;  // thickness of the leg (diameter, or its wider side); SMD: width "b"
    double foot = 0.8;  // SMD: how much of the leg rests on the board ("L")
    double bodyWidth = 6.35, bodyHeight = 10.0;
    double thermalWidth = 0, thermalHeight = 0; // metal pad below the chip; 0 = none

    // Hole and pad for the leg.
    double drill() const;
    double padLength() const; // outwards
    double padWidth() const;  // along the row
};

Footprint drawFootprint(const FootprintPlan& plan, const std::string& name);

// Body outline and pin 1 mark around the pads that are already there, and
// the room the part takes.
void outlineFootprint(Footprint& f);

// What looks wrong in a footprint. Warnings: the user decides.
enum class FootprintProblem {
    PadsTouch,  // a, b = pad numbers
    NoCopper,   // hole as big as the pad: nothing left to solder
    SmallHole,  // under 0.3 mm
    NoNumber,   // pad without a number: no pin can use it
    FewPads     // fewer pads than the pins of the part (count)
};
struct FootprintWarning {
    FootprintProblem problem;
    std::string a, b;
    int count = 0;
};
std::vector<FootprintWarning> checkFootprint(const Footprint& f, int pins = 0);

} // namespace simc::pcb

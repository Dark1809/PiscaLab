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

#include "simc/pcb/Board.h"
#include "simc/pcb/CopperFill.h"

namespace simc::pcb {

// What the check of the board finds. These are warnings: nothing is
// forbidden, not even sending the board to the factory.
enum class BoardIssueCode {
    Short,           // two nets touch; a, b = what touches
    TooClose,        // less than the clearance; value = the gap
    NearEdge,        // copper too close to the edge of the board, or outside
    NotRouted,       // a = net, `count` connections missing
    PartsOverlap,    // a, b = references
    PartOutside,     // a = reference
    TooLarge,        // than the user asked for
    NoOutline,       // the user took the edge away
    LooseFigures,    // drawn, but not part of the edge
    CrossedOutline,  // the edge of the board crosses itself
    ThinTrack,       // thinner than the rules; value = width
    ThinForCurrent,  // thinner than the current of a = net asks for; value = width
    HolesTooClose,   // the drill would break into the other hole
    UnderAntenna,    // copper below the antenna of a = reference
    NoFootprint,     // a = reference
    NoConnector,     // a = supply net without a connector
    OtherSideOnly    // one-sided board and a part or track on the other side; a = reference or ""
};
struct BoardIssue {
    BoardIssueCode code;
    std::string a, b; // references ("R1.2" for a pad) or nets
    Pt at;
    double value = 0; // micrometres
    int count = 0;
    bool serious = false; // the board would not work or could not be made
};

std::vector<BoardIssue> checkBoard(const Board& b, const std::vector<Copper>& copper, const BoardLinks& links);

} // namespace simc::pcb

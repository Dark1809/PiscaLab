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

#include <atomic>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace simc::pcb {

// Puts new parts beside what is there (or, on a new board, where the
// drawing suggests), without overlaps.
void placeNewParts(Board& b, const std::vector<int>& ids, const std::map<int, Pt>& schematicPos, bool newBoard);

struct ArrangeOptions {
    bool fitBoard = true; // the outline follows the parts; otherwise, and on a round or free board, they go inside it
    unsigned seed = 1;    // another seed gives another arrangement
    double space = 1.0;   // more room between the parts, for more tracks
    // Only these parts; empty = all. The others stay, with their tracks, and
    // the board keeps its size.
    std::set<int> only;
};
// Capacitors that belong beside a chip: the pad of the capacitor and the pads
// of the chip on the same net.
struct CloseTo {
    int part = 0, chip = 0; // BoardPart::id
    std::string net;
};
std::vector<CloseTo> steadyingCapacitors(const Board& b);
// Automatic placement: looks for the positions and turns that make the
// connections short. Parts marked as locked stay. The tracks are removed.
// `progress` gets 0..1 and stops the search by returning false.
void arrangeParts(Board& b, const ArrangeOptions& options, const std::function<bool(double)>& progress = {});

// A one-sided board has its copper on the bottom: surface mount parts go
// there. On a two-sided board they stay where the user put them.
void matchSides(Board& b);

// "Fazer a placa": arranges and routes, and tries again with more room
// while connections are missing. The best attempt stays. Returns how many
// connections are still missing.
int buildBoard(Board& b, const std::function<bool(double)>& progress = {});

// Straight length of all connections, in mm (what arrangeParts reduces).
double wiringLength(const Board& b);

} // namespace simc::pcb

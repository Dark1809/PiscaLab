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

#include "simc/core/Schematic.h"

#include <functional>

namespace simc::pcb {

// What the app knows about parts and the board module does not: the
// footprint that the library asks for, and the value as text.
struct PartInfo {
    // Empty footprint = the usual one; without pins, in pad order.
    std::function<FootprintChoice(const Component&)> footprint;
    std::function<std::string(const Component&)> value;
};

// What changed on the board to follow the drawing.
struct SyncReport {
    std::vector<std::string> added, removed; // references
    std::vector<std::string> ideal;          // without a real chip: not on the board
    bool netsChanged = false;
    bool changed() const { return !added.empty() || !removed.empty() || netsChanged; }
};

// Brings the parts and connections of the drawing to the board. What is
// already placed and routed stays where it is; new parts come beside it.
SyncReport syncBoard(Board& b, const Schematic& s, const PartInfo& info = {});

// Nets of the drawing that are one with another on the board (supplies of the
// same voltage): net -> the one that stands for it.
std::map<std::string, std::string> joinedRails(const Schematic& s, const Schematic::Built& built, const NetMap& nets);

// Supply nets that reach no connector: the board would have no power.
std::vector<std::string> netsWithoutConnector(const Board& b);
// Adds a screw terminal (or a pin header) for these nets, beside the board.
int addConnector(Board& b, const std::string& footprint, const std::vector<std::string>& nets);
int addHole(Board& b, Pt at);

// Changes how a part is mounted; pads keep the nets of their pins.
void setFootprint(Board& b, int partId, const FootprintChoice& choice);

} // namespace simc::pcb

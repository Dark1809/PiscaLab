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

#include <string>
#include <utility>
#include <vector>

namespace simc::pcb {

// Lines printed on the board (white ink): outlines, references and texts.
struct SilkLine {
    std::vector<Pt> points;
    Coord width = 150;
    bool reference = false;
    int part = 0; // the part it belongs to, 0 for a free text
};
std::vector<SilkLine> silkLines(const Board& b, Side side);
// Where the reference of a part is written.
Pt labelPosition(const BoardPart& p);
constexpr Coord kLabelHeight = 1000;

// The files a factory asks for: Gerber RS-274X (X2) of each layer and
// Excellon drill files. First the name, then the content.
std::vector<std::pair<std::string, std::string>> fabricationFiles(const Board& b, const std::string& name);

// Parts list (CSV): references, quantity, value, package.
std::string partsList(const Board& b, const std::vector<std::string>& header);

} // namespace simc::pcb

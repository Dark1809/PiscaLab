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

#include "simc/pcb/BoardShape.h"

#include <optional>
#include <vector>

namespace simc::pcb {

// Drawing the edge from several figures: they cross, and what is too much is
// trimmed. The largest closed figure is the edge of the board; the others wait
// in Board::figures.

// The edge (when there is one) and then the others.
std::vector<Figure> figuresOf(const Board& b);
// The other way round: lines whose ends meet become one, and the edge is
// chosen again.
void setFigures(Board& b, std::vector<Figure> figures);

// The figure as a line of short straight pieces; a closed one ends where it
// starts.
std::vector<Pt> figureLine(const Figure& f);
Box figureBox(const Figure& f);

// The figure nearest to a point.
struct OnFigure {
    int figure = -1;
    double at = 0;       // the piece of it, and how far along
    double distance = 0;
    Pt point;
};
OnFigure nearestFigure(const std::vector<Figure>& figures, Pt to);
// Where a line can hold on to near a point: ends, middles and crossings first,
// then any place of a line.
std::optional<Pt> holdOn(const std::vector<Figure>& figures, Pt near, double reach, bool pointsOnly);

// Takes away the part of a figure under a point, up to where others cross it;
// without crossings, the side alone. Gives what went.
std::optional<Figure> trimFigure(std::vector<Figure>& figures, Pt at, double reach);
// Takes the end of a line nearest to a point on, in its own direction, until
// it meets something. Gives what was added.
std::optional<Figure> extendFigure(std::vector<Figure>& figures, Pt at, double reach);

} // namespace simc::pcb

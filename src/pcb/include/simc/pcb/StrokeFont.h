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

#include "simc/pcb/Geometry.h"

#include <string>
#include <vector>

namespace simc::pcb {

// Letters made of lines, for what is printed on the board. Capital letters,
// digits and the usual signs; accents are dropped (UTF-8 in).
// Lines around the middle of the text, `height` tall, turned clockwise by
// quarter turns. `mirrored` for the bottom side.
std::vector<std::vector<Pt>> strokeText(const std::string& text, Pt middle, Coord height, int rotation = 0, bool mirrored = false);
Coord strokeWidth(const std::string& text, Coord height);
constexpr Coord strokePen(Coord height) { return height * 3 / 20; }

} // namespace simc::pcb

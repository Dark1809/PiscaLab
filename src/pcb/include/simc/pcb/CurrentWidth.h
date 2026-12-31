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

namespace simc::pcb {

// How wide a track must be for a current, from the formula of IPC-2221 for
// the outer sides of a board:
//
//   I = 0.048 · ΔT^0.44 · A^0.725     (A = width · thickness, in mil²)
//
// ΔT is how much hotter than the air the track gets. The standard drew the
// curves up to 35 A, 10 mm and 100 °C.
Coord widthForCurrent(double amps, double heating, double copperUm);
double currentForWidth(Coord width, double heating, double copperUm);

} // namespace simc::pcb

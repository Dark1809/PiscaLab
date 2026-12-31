// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/CurrentWidth.h"

#include <algorithm>
#include <cmath>

namespace simc::pcb {

namespace {
constexpr double kMil = 25.4; // micrometres
constexpr double kFactor = 0.048, kHeat = 0.44, kArea = 0.725;
constexpr double kWidest = 200000; // 20 cm: already absurd, still a number
} // namespace

Coord widthForCurrent(double amps, double heating, double copperUm) {
    amps = std::fabs(amps);
    if (!(amps > 0) || !(heating > 0) || !(copperUm > 0)) return 0;
    const double area = std::pow(amps / (kFactor * std::pow(heating, kHeat)), 1 / kArea);
    return Coord(std::ceil(std::min(kWidest, area * kMil * kMil / copperUm)));
}

double currentForWidth(Coord width, double heating, double copperUm) {
    if (width <= 0 || !(heating > 0) || !(copperUm > 0)) return 0;
    return kFactor * std::pow(heating, kHeat) * std::pow(width * copperUm / (kMil * kMil), kArea);
}

} // namespace simc::pcb

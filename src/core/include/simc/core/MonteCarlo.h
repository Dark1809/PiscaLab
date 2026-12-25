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

#include "simc/core/Circuit.h"

#include <random>
#include <string>
#include <vector>

namespace simc {

// Monte Carlo (advanced precision level, spec 4.3): each run draws new
// values for the parts set to the advanced level, inside their tolerance
// ("tolerance" in percent, on "value") or inside the min/max range the
// datasheet gives for a parameter. The draw is uniform inside the range.
// Parts at the basic or intermediate level keep their values.
struct MonteCarloRange {
    std::string reference;
    std::string key;
    double min = 0, max = 0;
};

std::vector<MonteCarloRange> monteCarloRanges(const Circuit& circuit);

// Applies one random draw. Returns how many values changed.
int applyMonteCarlo(Circuit& circuit, std::mt19937& rng);

} // namespace simc

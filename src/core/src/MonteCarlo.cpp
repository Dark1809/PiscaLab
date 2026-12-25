// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "simc/core/MonteCarlo.h"

#include <cmath>

namespace simc {

std::vector<MonteCarloRange> monteCarloRanges(const Circuit& circuit) {
    std::vector<MonteCarloRange> out;
    for (const auto& c : circuit.components()) {
        if (c->precision() != PrecisionLevel::Advanced || c->effectivePrecision() != PrecisionLevel::Advanced) continue;
        if (const auto tol = c->parameter("tolerance"); tol && *tol > 0)
            if (const auto v = c->parameter("value")) {
                const double d = std::fabs(*v) * *tol / 100.0;
                out.push_back({c->reference(), "value", *v - d, *v + d});
            }
        for (const auto& [key, mm] : c->spreads())
            if (mm.second > mm.first) out.push_back({c->reference(), key, mm.first, mm.second});
    }
    return out;
}

int applyMonteCarlo(Circuit& circuit, std::mt19937& rng) {
    int changed = 0;
    for (const auto& r : monteCarloRanges(circuit)) {
        Component* c = circuit.findByReference(r.reference);
        if (!c) continue;
        std::uniform_real_distribution<double> pick(r.min, r.max);
        if (c->setParameter(r.key, pick(rng))) ++changed;
    }
    return changed;
}

} // namespace simc

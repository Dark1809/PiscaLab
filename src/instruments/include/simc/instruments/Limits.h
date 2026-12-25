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
#include "simc/sim/SimulationResult.h"

#include <map>
#include <string>
#include <vector>

namespace simc::instruments {

// Datasheet limits (telas/Imagem 3, "Limites do datasheet"): after a run,
// a part that went past its maximum voltage, average current or average
// power is marked as burnt, as it would be on the bench.
struct LimitedPart {
    std::string reference;
    std::string spiceName;
    std::string type;              // "diode", "npn", "pnp", "nmos", "pmos", "njf", "pjf"
    std::vector<std::string> nets; // in symbol pin order
    std::map<std::string, double> limits;
};

struct LimitViolation {
    std::string reference;
    std::string key; // "vmax", "imax", "pmax"
    double value = 0.0, limit = 0.0;
};

// The parts of a circuit that carry limits, with the nets of their pins.
std::vector<LimitedPart> limitedParts(const Circuit& circuit, const NetMap& nets);

// What each part saw during the run: the largest blocking voltage (reverse
// voltage of a diode, |Vce| or |Vds|), the average current (forward current,
// |Ic|, |Id|) and the average power. Needs the device currents
// (.options savecurrents), which the netlist adds when a part has limits.
struct PartStress {
    double vmax = 0.0, iavg = 0.0, pavg = 0.0;
    bool hasCurrent = false;
};
PartStress partStress(const LimitedPart& part, const SimulationResult& r);

std::vector<LimitViolation> checkLimits(const std::vector<LimitedPart>& parts, const SimulationResult& r);

} // namespace simc::instruments

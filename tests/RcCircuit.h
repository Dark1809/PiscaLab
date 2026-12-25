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
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"

namespace simc::test {

// 5 V step on R = 1 kOhm and C = 10 uF (tau = 10 ms), as in Phase 1.
struct RcStep {
    Circuit circuit;
    VoltageSource* source = nullptr;
    RcStep() {
        source = &circuit.add<VoltageSource>("V1", PulseWave{0, 5, 0, 1e-9, 1e-9, 1, 2});
        auto& r = circuit.add<Resistor>("R1", 1e3);
        auto& c = circuit.add<Capacitor>("C1", 10e-6);
        auto& g = circuit.add<Ground>();
        circuit.connect(source->pin("+"), r.pin("1"));
        circuit.connect(r.pin("2"), c.pin("1"));
        circuit.connect(c.pin("2"), g.pin(0));
        circuit.connect(source->pin("-"), g.pin(0));
        circuit.setNetLabel(source->pin("+"), "in");
        circuit.setNetLabel(c.pin("1"), "out");
    }
};

} // namespace simc::test

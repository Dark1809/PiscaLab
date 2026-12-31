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

#include "simc/core/Analysis.h"
#include "simc/core/Circuit.h"
#include "simc/core/Diagnostics.h"

#include <string>
#include <vector>

namespace simc {

// A SPICE deck generated from a Circuit. Users never edit this text in the
// normal workflow: it is always regenerated from the circuit model.
struct Netlist {
    std::vector<std::string> lines; // title first, ".end" last
    NetMap nets;
    AnalysisKind analysis = AnalysisKind::Op;

    std::string text() const;

    // Node whose voltage follows the level of a net that only logic parts
    // touch (see `showLogicLevels`): 0 V = 0, 1 V = 1, 0.5 V = neither.
    static std::string levelNode(const std::string& net) { return "level_" + net; }
};

class NetlistGenerator {
public:
    // Warnings are added to `diag`; a netlist is produced even with
    // warnings, because checks never block the user from simulating.
    // `saveDeviceCurrents` asks the simulator to keep the current of every
    // device (vectors such as "@r1[i]"), needed by current probes.
    // `showLogicLevels` adds a levelNode() for each net without voltage, for
    // the interactive mode: ngspice only tells voltages while it runs.
    static Netlist generate(const Circuit& circuit, const Analysis& analysis,
                            Diagnostics& diag, const std::string& title = "PiscaLab",
                            bool saveDeviceCurrents = false, bool showLogicLevels = false,
                            bool meterPins = false);

    // With `meterPins`, each pin of a part that is not logic gets a 0 V source
    // of this name in series: its current is what goes into the pin, whatever
    // the part is made of.
    static std::string pinMeter(const Component& c, int pin);

    static std::string analysisCard(const Circuit& circuit, const Analysis& analysis,
                                    Diagnostics& diag);
};

} // namespace simc

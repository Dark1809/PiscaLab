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
#include "simc/core/Meters.h"
#include "simc/sim/NgspiceEngine.h"
#include "simc/sim/SimulationResult.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace simc::instruments {

// Builds a fresh copy of the circuit. The engine needs several copies: the
// circuit as drawn, with a blown fuse, and without a meter (to know what the
// circuit did before the meter changed it).
using CircuitBuilder = std::function<std::unique_ptr<Circuit>()>;

// Runs an analysis with the voltmeters and ammeters of the circuit and
// applies the wiring rules of telas/Imagem 2:
//  * ammeter in parallel with a load: yellow warning, the load is shorted;
//    the warning carries the current the load had without the meter;
//  * ammeter across a voltage source, or more than 500 mA: the fuse opens,
//    the display shows OL and the circuit is simulated again with the meter
//    open, as in a real multimeter;
//  * voltmeter in series: red error; the meter reads about the source voltage
//    and the components in series are left without voltage drop;
//  * reversed polarity: negative reading, blue information, no error.
// Readings come from the last point of the analysis (the operating point,
// or the end of a transient). The results go to SimulationResult::meters.
class InstrumentEngine {
public:
    static SimulationResult run(const CircuitBuilder& build, const Analysis& analysis,
                                const std::string& title = "PiscaLab", bool saveDeviceCurrents = false,
                                const NgspiceEngine::ProgressFn& progress = {});

    // Topology rules, usable without a simulation.
    // Other components connected across both terminals of the meter.
    static std::vector<const Component*> componentsAcross(const Circuit& c, const NetMap& nets, const Component& meter);
    // True when a voltmeter is wired in series: on one of its terminals the
    // only other pin belongs to a part that does not reach the other terminal.
    static bool voltmeterInSeries(const Circuit& c, const NetMap& nets, const Component& meter);
};

// Oscilloscope measurements of one channel (telas/Imagem 1).
struct Measurements {
    double max = 0.0;
    double min = 0.0;
    double average = 0.0; // time-weighted
    double rms = 0.0;
    std::optional<double> frequency; // from rising crossings of the mid level
};
Measurements measure(const std::vector<double>& time, const std::vector<double>& values);

} // namespace simc::instruments

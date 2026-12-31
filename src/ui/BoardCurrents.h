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
#include "simc/core/Schematic.h"
#include "simc/sim/SimulationResult.h"

#include <functional>
#include <map>
#include <string>

namespace simc::ui {

// The current each net of the board carries, measured by simulating the
// drawing with a meter in every pin.
struct BoardCurrents {
    std::map<std::string, double> amps; // by the names of the nets of the board
    double seconds = 0;                 // simulated
    bool stopped = false;
    Diagnostics diagnostics;
    bool ok() const { return !stopped && !amps.empty() && !diagnostics.hasErrors(); }
};

// Runs in the calling thread (never the one of the interface). `analysis`:
// how long the user simulates; anything but a transient becomes one, and
// with a chip it lasts at least 2 s, for its program to show what it does.
// `progress` (0 to 1) returns false to stop.
BoardCurrents measureCurrents(const Schematic& drawing, const Analysis& analysis, const std::function<bool(double)>& progress = {});

// What heats the track: the largest effective (RMS) value in any second of
// the run, or in the whole run when it is shorter.
double heatingCurrent(const std::vector<double>& time, const std::vector<double>& amps, double window = 1.0);

} // namespace simc::ui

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

#include "simc/core/GenericParts.h"

#include <functional>
#include <string>
#include <vector>

namespace simc {

// The signals of the generators ("vgen", one pin, and "funcgen", two pins):
// which parameters each one uses, its SPICE text and its value in time, for
// the little graph of the properties panel.
struct SignalWave {
    // Reads a parameter by its key.
    using Get = std::function<double(const std::string& key)>;

    // Parameters of every signal, after "wave" (and "voltage" for DC).
    static const std::vector<GenericPart::Param>& params();
    // Whether a signal looks at a parameter. An unknown key is always used.
    static bool uses(const std::string& wave, const std::string& key);
    // "DC 0 AC 1 SIN(0 1 1000 ...)"
    static std::string spice(const std::string& wave, const Get& get);
    // Value at the time t. Noise is random in the simulation; here it is a
    // fixed drawing of it.
    static double valueAt(const std::string& wave, const Get& get, double t);
    // Time that shows the signal well: two periods, or the whole event.
    static double timeToShow(const std::string& wave, const Get& get);
    // Repeats with "frequency" (a step or an exponential happens only once).
    static bool periodic(const std::string& wave);
    // Goes from "low" to "high" instead of swinging around "offset".
    static bool twoLevels(const std::string& wave);
};

} // namespace simc

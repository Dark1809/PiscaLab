// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/sim/SimulationResult.h"

#include <algorithm>
#include <cctype>

namespace simc {

namespace {
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

const SimVector* SimulationResult::find(const std::string& name) const {
    const std::string key = lower(name);
    for (const auto& v : vectors)
        if (v.name == key) return &v;
    return nullptr;
}

const SimVector* SimulationResult::scale() const {
    return scaleName.empty() ? nullptr : find(scaleName);
}

const SimVector* SimulationResult::voltage(const std::string& net) const {
    const std::string key = lower(net);
    if (const SimVector* v = find("v(" + key + ")")) return v;
    return find(key); // ngspice sometimes names node vectors without v()
}

const SimVector* SimulationResult::current(const std::string& spiceName) const {
    return find(lower(spiceName) + "#branch");
}

const SimVector* SimulationResult::deviceCurrent(const std::string& spiceName) const {
    if (const SimVector* v = find("@" + lower(spiceName) + "[i]")) return v;
    // Diodes, MOSFETs and JFETs report [id]; transistors their collector [ic].
    for (const char* which : {"[id]", "[ic]"})
        if (const SimVector* v = find("@" + lower(spiceName) + which)) return v;
    return current(spiceName);
}

std::optional<double> SimulationResult::valueAt(const SimVector& v, double x) const {
    const SimVector* s = scale();
    if (!s || s->real.size() != v.real.size() || v.real.empty()) return std::nullopt;
    const auto& xs = s->real;
    if (x <= xs.front()) return v.real.front();
    if (x >= xs.back()) return v.real.back();
    const auto it = std::lower_bound(xs.begin(), xs.end(), x);
    const size_t i = static_cast<size_t>(it - xs.begin());
    const double x0 = xs[i - 1], x1 = xs[i];
    const double t = x1 > x0 ? (x - x0) / (x1 - x0) : 0.0;
    return v.real[i - 1] + t * (v.real[i] - v.real[i - 1]);
}

std::optional<double> SimulationResult::opVoltage(const std::string& net) const {
    if (net == "0") return 0.0;
    const SimVector* v = voltage(net);
    if (!v || v->real.empty()) return std::nullopt;
    return v->real.front();
}

} // namespace simc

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
#include "simc/core/Displays.h"
#include "simc/core/Logic.h"
#include "simc/core/Meters.h"

#include <map>

#include <complex>
#include <optional>
#include <string>
#include <vector>

namespace simc {

// One output vector of an analysis (a waveform, or a single value for OP).
struct SimVector {
    std::string name;                         // lower-case, e.g. "v(out)", "time"
    std::vector<double> real;                 // filled for real data
    std::vector<std::complex<double>> complex;// filled for AC data
    bool isComplex() const { return !complex.empty(); }
    size_t size() const { return isComplex() ? complex.size() : real.size(); }
};

class SimulationResult {
public:
    AnalysisKind kind = AnalysisKind::Op;
    double stopTime = 0.0; // simulated time (transient)
    std::vector<SimVector> vectors;
    std::string scaleName;   // "time", "frequency", "v-sweep"... empty for OP
    NetMap nets;
    Diagnostics diagnostics; // netlist warnings plus simulator messages
    std::string log;         // raw simulator output, for the "log" panel
    // Serial output of each microcontroller (reference -> text).
    std::map<std::string, std::string> serial;
    // Values that are not voltages, by the names McuCoSim::colourName gives.
    std::map<std::string, double> extras;
    // What each display shows at the end, by reference (co-simulation).
    std::map<std::string, DisplayFrame> displays;
    // Logic waveforms of digital nets, keyed by net name (same names as
    // NetMap). Filled by the fast simulator and by XSPICE event nodes.
    std::map<std::string, LogicTrace> digital;
    double digitalStart = 0.0; // a long live run keeps only what came after this

    // Multimeter panel, Ω and diode modes: V(red) - V(black) with the
    // sources off and the meter's test current (instruments::ohmmeterTest).
    std::optional<double> ohmmeterVolts;

    // What each voltmeter and ammeter shows (filled by the instruments module).
    std::vector<MeterReading> meters;
    const MeterReading* meter(const std::string& reference) const {
        for (const auto& m : meters)
            if (m.reference == reference) return &m;
        return nullptr;
    }

    bool ok() const { return !diagnostics.hasErrors() && (!vectors.empty() || !digital.empty()); }

    const SimVector* find(const std::string& name) const;
    const SimVector* scale() const;

    // Node voltage vector, e.g. voltage("out") -> "v(out)". Ground is zero.
    const SimVector* voltage(const std::string& net) const;
    // Current through a voltage source or inductor, e.g. "V1".
    const SimVector* current(const std::string& spiceName) const;
    // Current through any device: "@r1[i]" (needs saveDeviceCurrents), or
    // the branch current of a source/inductor. Positive into pin 1.
    const SimVector* deviceCurrent(const std::string& spiceName) const;

    // Linear interpolation of a real vector at scale value x.
    std::optional<double> valueAt(const SimVector& v, double x) const;
    // Operating point helpers.
    std::optional<double> opVoltage(const std::string& net) const;
};

} // namespace simc

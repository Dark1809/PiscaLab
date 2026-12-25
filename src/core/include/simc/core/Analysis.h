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

#include <string>
#include <variant>

namespace simc {

// DC operating point.
struct OpAnalysis {};

// Time-domain analysis.
struct TranAnalysis {
    double step = 1e-5;   // suggested print step (s)
    double stop = 10e-3;  // end time (s)
    double start = 0.0;   // data before this time is discarded
    double maxStep = 0.0; // 0 = let the simulator choose
    bool useInitialConditions = false; // skip the operating point (SPICE "uic")

    // Builds an analysis that returns at least `samples` evenly spaced
    // points over [start, stop]: step = (stop - start) / samples, and the
    // simulator is not allowed to take larger internal steps than that.
    static TranAnalysis fromSamples(double stop, long samples, double start = 0.0);
    // Number of samples implied by step (0 if invalid).
    long samples() const;
};

// Small-signal frequency sweep.
struct AcAnalysis {
    enum class Sweep { Decade, Octave, Linear };
    Sweep sweep = Sweep::Decade;
    int points = 20; // per decade/octave, or total when linear
    double fStart = 1.0;
    double fStop = 1e6;
};

// DC sweep of one independent source.
struct DcSweepAnalysis {
    std::string source; // component reference, e.g. "V1"
    double start = 0.0;
    double stop = 5.0;
    double step = 0.1;
};

using Analysis = std::variant<OpAnalysis, TranAnalysis, AcAnalysis, DcSweepAnalysis>;

enum class AnalysisKind { Op, Tran, Ac, DcSweep };
AnalysisKind kindOf(const Analysis& a);

} // namespace simc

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

#include <optional>
#include <utility>
#include <string>
#include <vector>

namespace simc::modelgen {

// Diode model from points read off the datasheet Vf × If curve
// (telas/Imagem 6, spec phase 6):
//   N  = (V2 − V1) / (Vt · ln(I2 / I1))      the two lowest currents
//   Is = I1 · exp(−V1 / (N · Vt))
//   Rs = (Vh − N·Vt·ln(Ih/Is + 1)) / Ih       the highest current
// Vt = k·T/q at the temperature of the points (25,865 mV at 27 °C). Every
// other point is a check: the model voltage there and the error.
struct DiodePoint {
    DiodePoint() = default;
    DiodePoint(double i, double v, std::string src = {}) : current(i), voltage(v), source(std::move(src)) {}
    double current = 0; // A
    double voltage = 0; // V
    std::string source; // variant / figure the point came from ("1N4148W, fig. 2")
};

struct DiodeFit {
    bool ok = false;
    std::string problem;              // why it failed (in Portuguese, for the user)
    std::vector<std::string> warnings; // it fitted, but look at this
    double is = 0, n = 0, rs = 0;
    double tempC = 27;
    // Indices into the sorted points: which ones gave N/Is and Rs.
    int lowA = -1, lowB = -1, high = -1;
    std::vector<DiodePoint> points;   // sorted by current
    std::vector<double> modelVoltage; // the model at each point's current
    std::vector<double> error;        // model − datasheet, V
    double maxError = 0;              // largest |error|, V
    double minCurrent = 0, maxCurrent = 0; // where the model is valid
};

double thermalVoltage(double tempC);

// At least 3 points with different, positive currents and voltages that
// grow with the current. Points from different variants are fitted but
// warned about (spec section 6, item 4).
DiodeFit fitDiode(std::vector<DiodePoint> points, double tempC = 27.0);

// Forward voltage of the fitted model at a current.
double diodeVoltage(const DiodeFit& fit, double current);

} // namespace simc::modelgen

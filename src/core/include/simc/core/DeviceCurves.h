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

#include "simc/core/Component.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace simc {

// Characteristic curves of a semiconductor, drawn by the model editor
// (telas/Imagem 3) straight from the model equations: the diode I×V curve,
// the BJT output curves Ic×Vce for a few base currents and the MOSFET /
// JFET output curves Id×Vds for a few gate voltages. They follow the
// parameters and the temperature, so changing the variant changes them.
struct CurveFamily {
    std::string label;                        // "Ib = 100 µA", "Vgs = 5 V" (empty for a single curve)
    double step = 0.0;                        // the base current or gate voltage of this curve
    std::vector<std::pair<double, double>> points; // (x, y), x ascending
};

struct DeviceCurve {
    enum class Kind { None, Diode, Bjt, Mos, Jfet } kind = Kind::None;
    std::string xUnit = "V", yUnit = "A";
    std::vector<CurveFamily> families;
};

// tempC: junction temperature in °C (27 = the model's nominal temperature).
DeviceCurve deviceCurve(const Component& c, double tempC = 27.0);

// Diode: forward voltage at a current, with Rs and the temperature
// (Shockley equation). nullopt for parts that are not diodes.
std::optional<double> diodeVoltageAt(const Component& c, double current, double tempC = 27.0);

// y of a curve at x (linear interpolation; ends clamp).
double curveValueAt(const CurveFamily& f, double x);

} // namespace simc

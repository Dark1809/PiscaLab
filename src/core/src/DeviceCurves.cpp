// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/DeviceCurves.h"

#include "simc/core/Semiconductors.h"

#include <algorithm>
#include <cmath>

namespace simc {

namespace {

constexpr double kBoltzmannOverQ = 8.617333262e-5; // V/K
constexpr double kTnom = 300.15;                   // 27 °C

double thermalVoltage(double tempC) { return kBoltzmannOverQ * (tempC + 273.15); }

double par(const Component& c, const char* key, double fallback) { return c.parameter(key).value_or(fallback); }

// Saturation current at a temperature (SPICE): Is·(T/Tnom)^(XTI/N)·exp(EG/(N·Vt)·(T/Tnom − 1)).
double saturationAt(const Component& c, double tempC) {
    const double is = par(c, "is", 1e-14), n = par(c, "n", 1.0);
    const double xti = par(c, "xti", 3.0), eg = par(c, "eg", 1.11);
    const double t = tempC + 273.15, ratio = t / kTnom;
    return is * std::pow(ratio, xti / n) * std::exp(eg / (n * thermalVoltage(tempC)) * (ratio - 1.0));
}

std::string amps(double a) {
    const double m = std::fabs(a);
    char buf[32];
    if (m >= 1) std::snprintf(buf, sizeof buf, "%g A", a);
    else if (m >= 1e-3) std::snprintf(buf, sizeof buf, "%g mA", a * 1e3);
    else std::snprintf(buf, sizeof buf, "%g µA", a * 1e6);
    return buf;
}

std::string volts(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g V", v);
    return buf;
}

} // namespace

std::optional<double> diodeVoltageAt(const Component& c, double current, double tempC) {
    if (c.typeId() != "diode") return std::nullopt;
    const double n = par(c, "n", 1.0), rs = par(c, "rs", 0.0);
    const double is = saturationAt(c, tempC);
    return n * thermalVoltage(tempC) * std::log(current / is + 1.0) + current * rs;
}

double curveValueAt(const CurveFamily& f, double x) {
    const auto& p = f.points;
    if (p.empty()) return 0.0;
    if (x <= p.front().first) return p.front().second;
    if (x >= p.back().first) return p.back().second;
    const auto it = std::lower_bound(p.begin(), p.end(), x, [](const auto& a, double v) { return a.first < v; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    return b.first > a.first ? a.second + (b.second - a.second) * (x - a.first) / (b.first - a.first) : b.second;
}

DeviceCurve deviceCurve(const Component& c, double tempC) {
    DeviceCurve out;
    const std::string type = c.typeId();
    const auto lim = [&](const char* k) -> std::optional<double> {
        const auto it = c.limits().find(k);
        return it != c.limits().end() ? std::optional<double>(it->second) : std::nullopt;
    };
    if (type == "diode") {
        // Forward branch: for each current, V = N·Vt·ln(I/Is + 1) + I·Rs.
        // Up to 1,5 × the average current limit (or 100 mA).
        out.kind = DeviceCurve::Kind::Diode;
        const double iMax = std::clamp(lim("imax").value_or(0.1) * 1.5, 1e-3, 100.0);
        CurveFamily f;
        const double n = par(c, "n", 1.0), vt = thermalVoltage(tempC);
        const double bv = par(c, "bv", 0.0), ibv = std::max(par(c, "ibv", 1e-3), 1e-12);
        if (bv > 0 && c.kindId() == "zener") {
            // Breakdown branch (zener only: on other diodes it would squeeze
            // the forward curve into a corner): V = −(BV + N·Vt·ln(I/IBV)) for I above IBV/100.
            for (int k = 60; k >= 0; --k) {
                const double i = iMax * std::pow(10.0, -6.0 * k / 60.0);
                const double v = -(bv + n * vt * std::log(std::max(i / ibv, 1e-3))) - i * par(c, "rs", 0.0);
                f.points.push_back({v, -i});
            }
            f.points.push_back({-bv * 0.5, 0.0});
        }
        f.points.push_back({0.0, 0.0});
        for (int k = 0; k <= 120; ++k) {
            const double i = iMax * std::pow(10.0, -8.0 + 8.0 * k / 120.0);
            f.points.push_back({*diodeVoltageAt(c, i, tempC), i});
        }
        std::sort(f.points.begin(), f.points.end());
        out.families.push_back(std::move(f));
        return out;
    }
    if (type == "npn" || type == "pnp") {
        // Output curves: Ic = Bf·Ib·(1 + Vce/Vaf)·(1 − exp(−Vce/Vsat)), the
        // last factor giving the saturation knee; Ikf bends the gain down.
        out.kind = DeviceCurve::Kind::Bjt;
        const double bf = par(c, "bf", 100.0), vaf = par(c, "vaf", 0.0), ikf = par(c, "ikf", 0.0);
        const double vceMax = std::clamp(lim("vmax").value_or(10.0), 1.0, 1000.0);
        const double icMax = lim("imax").value_or(0.1);
        const double vsat = 2.0 * thermalVoltage(tempC);
        for (int k = 1; k <= 4; ++k) {
            const double ib = icMax / bf * k / 4.0;
            CurveFamily f;
            f.label = "Ib = " + amps(ib);
            f.step = ib;
            for (int s = 0; s <= 100; ++s) {
                const double vce = vceMax * s / 100.0;
                double ic = bf * ib;
                if (ikf > 0) ic /= std::sqrt(1.0 + ic / ikf);
                if (vaf > 0) ic *= 1.0 + vce / vaf;
                ic *= 1.0 - std::exp(-vce / vsat);
                f.points.push_back({vce, ic});
            }
            out.families.push_back(std::move(f));
        }
        return out;
    }
    if (type == "nmos" || type == "pmos" || type == "njf" || type == "pjf") {
        // Level 1: saturation Id = K·(Vgs−Vto)²·(1 + λVds), triode
        // Id = K·(2(Vgs−Vto)Vds − Vds²)·(1 + λVds); K = Kp/2 (MOSFET) or
        // Beta (JFET). Shown as magnitudes for P channel.
        const bool jfet = type == "njf" || type == "pjf";
        out.kind = jfet ? DeviceCurve::Kind::Jfet : DeviceCurve::Kind::Mos;
        const double vto = std::fabs(par(c, "vto", jfet ? -2.0 : 0.0));
        const double k = jfet ? par(c, "beta", 1e-4) : par(c, "kp", 2e-5) / 2.0;
        const double lambda = par(c, "lambda", 0.0);
        const double vdsMax = std::clamp(lim("vmax").value_or(10.0), 1.0, 1000.0);
        for (int s = 1; s <= 4; ++s) {
            // MOSFET: Vgs = Vto + 1..4 V. JFET: Vgs from 0 down towards Vto
            // (the overdrive is |Vto|·s/4).
            const double over = jfet ? vto * s / 4.0 : double(s);
            CurveFamily f;
            const double vgs = jfet ? -(vto - over) : vto + over;
            f.label = "Vgs = " + volts(jfet && type == "pjf" ? -vgs : (type == "pmos" ? -vgs : vgs));
            f.step = vgs;
            for (int i = 0; i <= 100; ++i) {
                const double vds = vdsMax * i / 100.0;
                const double id = vds < over ? k * (2.0 * over * vds - vds * vds) * (1.0 + lambda * vds)
                                             : k * over * over * (1.0 + lambda * vds);
                f.points.push_back({vds, id});
            }
            out.families.push_back(std::move(f));
        }
        return out;
    }
    return out;
}

} // namespace simc

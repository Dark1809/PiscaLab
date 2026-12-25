// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "simc/instruments/Multimeter.h"

#include "simc/core/ComponentFactory.h"
#include "simc/core/Diagnostics.h"
#include "simc/core/Netlist.h"
#include "simc/sim/NgspiceEngine.h"

#include <cmath>
#include <cstdio>
#include <limits>

namespace simc::instruments {

std::vector<double> dmmRanges(DmmMode mode) {
    switch (mode) {
    case DmmMode::VoltsDc:
    case DmmMode::VoltsAc: return {0.2, 2.0, 20.0, 200.0, 1000.0};
    case DmmMode::AmpsDc:
    case DmmMode::AmpsAc: return {2e-3, 20e-3, 200e-3, 10.0};
    case DmmMode::Ohms: return {200.0, 2e3, 20e3, 200e3, 2e6, 20e6};
    case DmmMode::Diode: return {kDiodeTestMax};
    }
    return {};
}

const char* dmmUnit(DmmMode mode) {
    switch (mode) {
    case DmmMode::AmpsDc:
    case DmmMode::AmpsAc: return "A";
    case DmmMode::Ohms: return "\xCE\xA9";
    default: return "V";
    }
}

DmmDisplay dmmBlank(DmmState state) {
    DmmDisplay d;
    d.state = state;
    d.digits = "----";
    return d;
}

DmmDisplay dmmFormat(DmmMode mode, double value, int rangeIndex) {
    const auto ranges = dmmRanges(mode);
    DmmDisplay d;
    d.value = value;
    double range = ranges.back();
    if (rangeIndex > 0 && rangeIndex <= int(ranges.size())) {
        range = ranges[std::size_t(rangeIndex - 1)];
    } else {
        // Auto range: the smallest range that holds the value (≤ 1999 counts).
        for (double r : ranges)
            if (std::fabs(value) < r * 0.9995) {
                range = r;
                break;
            }
    }
    // Unit prefix from the range: 200 mV, 2 V; 2 mA; 2 kΩ, 2 MΩ.
    double scale = 1.0;
    std::string prefix;
    if (range < 1.0) {
        scale = 1e3;
        prefix = "m";
    } else if (range >= 1e6) {
        scale = 1e-6;
        prefix = "M";
    } else if (range >= 1e3 && mode == DmmMode::Ohms) {
        scale = 1e-3;
        prefix = "k";
    }
    d.unit = prefix + dmmUnit(mode);
    if (!std::isfinite(value) || std::fabs(value) >= range * 0.9995) {
        d.state = DmmState::Overload;
        d.digits = "OL";
        return d;
    }
    const double shown = value * scale;
    const int decimals = std::max(0, 3 - int(std::floor(std::log10(range * scale) + 1e-9)));
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, shown);
    std::string text = buf;
    if (text == "-0" || text.rfind("-0.", 0) == 0) {
        // No "-0,00" on the display.
        bool allZero = true;
        for (char c : text)
            if (c >= '1' && c <= '9') allZero = false;
        if (allZero) text.erase(0, 1);
    }
    for (char& c : text)
        if (c == '.') c = ',';
    d.digits = text;
    d.state = DmmState::Reading;
    return d;
}

std::optional<double> valueAtTime(const std::vector<double>& time, const std::vector<double>& values, double at) {
    if (values.empty()) return std::nullopt;
    if (time.size() != values.size() || time.size() < 2 || at >= time.back()) return values.back();
    if (at <= time.front()) return values.front();
    std::size_t k = 1;
    while (k < time.size() && time[k] < at) ++k;
    const double t0 = time[k - 1], t1 = time[k];
    if (t1 <= t0) return values[k];
    return values[k - 1] + (values[k] - values[k - 1]) * (at - t0) / (t1 - t0);
}

double acRms(const std::vector<double>& time, const std::vector<double>& values) {
    if (time.size() != values.size() || time.size() < 2) return 0.0;
    const double span = time.back() - time.front();
    if (span <= 0) return 0.0;
    double sum = 0.0, sum2 = 0.0;
    for (std::size_t k = 1; k < time.size(); ++k) {
        const double dt = time[k] - time[k - 1];
        const double a = values[k - 1], b = values[k];
        sum += 0.5 * (a + b) * dt;
        sum2 += (a * a + a * b + b * b) / 3.0 * dt; // exact for a straight segment
    }
    const double mean = sum / span;
    return std::sqrt(std::max(0.0, sum2 / span - mean * mean));
}

std::optional<double> ohmmeterTest(Circuit& circuit, PinRef red, PinRef black) {
    bool grounded = false;
    for (const auto& c : circuit.components()) {
        c->turnOffSources();
        grounded |= c->isGround();
    }
    auto source = ComponentFactory::create("idc", "IDMMTEST");
    source->setParameter("dc", kOhmmeterCurrent);
    auto leak = ComponentFactory::create("resistor", "RDMMTEST");
    leak->setParameter("value", kOhmmeterLeak);
    // SPICE current sources push current out of their "-" node: into the red lead.
    Component& src = circuit.adopt(std::move(source));
    circuit.connect(src.pin(1), red);
    circuit.connect(src.pin(0), black);
    Component& r = circuit.adopt(std::move(leak));
    circuit.connect(r.pin(0), red);
    circuit.connect(r.pin(1), black);
    if (!grounded) {
        Component& g = circuit.adopt(ComponentFactory::create("ground", "GDMMTEST"));
        circuit.connect(g.pin(0), black);
    }
    Diagnostics diag;
    const Netlist nl = NetlistGenerator::generate(circuit, OpAnalysis{}, diag, "ohmmeter");
    const SimulationResult res = NgspiceEngine::instance().run(nl);
    const auto a = res.opVoltage(nl.nets.netOf(red));
    const auto b = res.opVoltage(nl.nets.netOf(black));
    if (!a || !b) return std::nullopt;
    return *a - *b;
}

double ohmsFromTest(double volts) {
    const double measured = volts / kOhmmeterCurrent;
    const double g = 1.0 / measured - 1.0 / kOhmmeterLeak;
    if (measured <= 0) return measured; // reversed source inside: shown as is
    if (g <= 1.0 / (100.0 * kOhmmeterLeak)) return std::numeric_limits<double>::infinity();
    return 1.0 / g;
}

} // namespace simc::instruments

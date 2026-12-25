// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/instruments/Limits.h"

#include <algorithm>
#include <cmath>

namespace simc::instruments {

namespace {

// Samples of a node voltage (one value for an operating point).
std::vector<double> volts(const SimulationResult& r, const std::string& net, size_t n) {
    if (net == "0" || net.empty()) return std::vector<double>(n, 0.0);
    const SimVector* v = r.voltage(net);
    if (!v || v->real.empty()) return std::vector<double>(n, 0.0);
    return v->real;
}

std::vector<double> amps(const SimulationResult& r, const std::string& spice, const char* which) {
    std::string name = spice;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (const SimVector* v = r.find("@" + name + "[" + which + "]")) return v->real;
    return {};
}

// Time-weighted average (plain average for a single point).
double average(const std::vector<double>& y, const SimulationResult& r) {
    if (y.empty()) return 0.0;
    const SimVector* s = r.scale();
    if (!s || s->real.size() != y.size() || y.size() < 2 || r.kind != AnalysisKind::Tran) {
        double sum = 0;
        for (double v : y) sum += v;
        return sum / double(y.size());
    }
    const auto& t = s->real;
    double area = 0;
    for (size_t i = 1; i < y.size(); ++i) area += 0.5 * (y[i] + y[i - 1]) * (t[i] - t[i - 1]);
    return t.back() > t.front() ? area / (t.back() - t.front()) : y.back();
}

size_t samples(const SimulationResult& r) {
    const SimVector* s = r.scale();
    return s ? s->real.size() : 1;
}

} // namespace

std::vector<LimitedPart> limitedParts(const Circuit& circuit, const NetMap& nets) {
    std::vector<LimitedPart> out;
    for (const auto& c : circuit.components()) {
        if (c->limits().empty()) continue;
        LimitedPart p{c->reference(), c->spiceName(), c->typeId(), {}, c->limits()};
        for (int i = 0; i < c->pinCount(); ++i) p.nets.push_back(nets.netOf(c->pin(i)));
        out.push_back(std::move(p));
    }
    return out;
}

PartStress partStress(const LimitedPart& p, const SimulationResult& r) {
    PartStress s;
    const size_t n = samples(r);
    auto v = [&](int pin) { return volts(r, p.nets.at(size_t(pin)), n); };
    if (p.type == "diode" && p.nets.size() >= 2) {
        const auto a = v(0), k = v(1);
        const auto i = amps(r, p.spiceName, "id");
        std::vector<double> vak(std::min(a.size(), k.size())), pw;
        for (size_t j = 0; j < vak.size(); ++j) {
            vak[j] = a[j] - k[j];
            s.vmax = std::max(s.vmax, -vak[j]); // reverse voltage
        }
        if (!i.empty()) {
            s.hasCurrent = true;
            std::vector<double> fwd(i.size());
            for (size_t j = 0; j < i.size(); ++j) fwd[j] = std::max(i[j], 0.0);
            s.iavg = average(fwd, r);
            for (size_t j = 0; j < i.size() && j < vak.size(); ++j) pw.push_back(vak[j] * i[j]);
            s.pavg = average(pw, r);
        }
    } else if ((p.type == "npn" || p.type == "pnp") && p.nets.size() >= 3) {
        const auto b = v(0), c = v(1), e = v(2);
        const auto ic = amps(r, p.spiceName, "ic"), ib = amps(r, p.spiceName, "ib");
        std::vector<double> aic, pw;
        for (size_t j = 0; j < c.size() && j < e.size(); ++j) s.vmax = std::max(s.vmax, std::fabs(c[j] - e[j]));
        if (!ic.empty()) {
            s.hasCurrent = true;
            for (size_t j = 0; j < ic.size(); ++j) {
                aic.push_back(std::fabs(ic[j]));
                double w = (c[std::min(j, c.size() - 1)] - e[std::min(j, e.size() - 1)]) * ic[j];
                if (j < ib.size()) w += (b[std::min(j, b.size() - 1)] - e[std::min(j, e.size() - 1)]) * ib[j];
                pw.push_back(w);
            }
            s.iavg = average(aic, r);
            s.pavg = std::fabs(average(pw, r));
        }
    } else if ((p.type == "nmos" || p.type == "pmos" || p.type == "njf" || p.type == "pjf") && p.nets.size() >= 3) {
        const auto d = v(1), src = v(2);
        const auto id = amps(r, p.spiceName, "id");
        std::vector<double> aid, pw;
        for (size_t j = 0; j < d.size() && j < src.size(); ++j) s.vmax = std::max(s.vmax, std::fabs(d[j] - src[j]));
        if (!id.empty()) {
            s.hasCurrent = true;
            for (size_t j = 0; j < id.size(); ++j) {
                aid.push_back(std::fabs(id[j]));
                pw.push_back((d[std::min(j, d.size() - 1)] - src[std::min(j, src.size() - 1)]) * id[j]);
            }
            s.iavg = average(aid, r);
            s.pavg = std::fabs(average(pw, r));
        }
    }
    return s;
}

std::vector<LimitViolation> checkLimits(const std::vector<LimitedPart>& parts, const SimulationResult& r) {
    std::vector<LimitViolation> out;
    if (!r.ok() || r.kind == AnalysisKind::Ac) return out;
    for (const auto& p : parts) {
        const PartStress s = partStress(p, r);
        auto check = [&](const char* key, double value, bool known) {
            const auto it = p.limits.find(key);
            if (known && it != p.limits.end() && it->second > 0 && value > it->second)
                out.push_back({p.reference, key, value, it->second});
        };
        check("vmax", s.vmax, true);
        check("imax", s.iavg, s.hasCurrent);
        check("pmax", s.pavg, s.hasCurrent);
    }
    return out;
}

} // namespace simc::instruments

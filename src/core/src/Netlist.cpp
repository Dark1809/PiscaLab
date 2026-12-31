// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Netlist.h"
#include "simc/core/Digital.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace simc {

namespace {
template <class... Ts> struct Overloaded : Ts... { using Ts::operator()...; };
template <class... Ts> Overloaded(Ts...) -> Overloaded<Ts...>;
std::string n(double v) { return toSpiceNumber(v); }
} // namespace

TranAnalysis TranAnalysis::fromSamples(double stop, long samples, double start) {
    TranAnalysis t;
    t.start = start;
    t.stop = stop;
    if (samples < 1) samples = 1;
    t.step = (stop - start) / static_cast<double>(samples);
    t.maxStep = t.step;
    return t;
}

long TranAnalysis::samples() const {
    if (step <= 0 || stop <= start) return 0;
    return std::lround((stop - start) / step);
}

AnalysisKind kindOf(const Analysis& a) {
    return std::visit(Overloaded{
        [](const OpAnalysis&) { return AnalysisKind::Op; },
        [](const TranAnalysis&) { return AnalysisKind::Tran; },
        [](const AcAnalysis&) { return AnalysisKind::Ac; },
        [](const DcSweepAnalysis&) { return AnalysisKind::DcSweep; },
    }, a);
}

std::string Netlist::text() const {
    std::string out;
    for (const auto& l : lines) out += l + "\n";
    return out;
}

std::string NetlistGenerator::analysisCard(const Circuit& circuit, const Analysis& analysis,
                                           Diagnostics& diag) {
    return std::visit(Overloaded{
        [](const OpAnalysis&) { return std::string(".op"); },
        [](const TranAnalysis& t) {
            std::string s = ".tran " + n(t.step) + " " + n(t.stop) + " " + n(t.start);
            if (t.maxStep > 0) s += " " + n(t.maxStep);
            if (t.useInitialConditions) s += " uic";
            return s;
        },
        [](const AcAnalysis& a) {
            const char* kind = a.sweep == AcAnalysis::Sweep::Decade   ? "dec"
                               : a.sweep == AcAnalysis::Sweep::Octave ? "oct"
                                                                      : "lin";
            return ".ac " + std::string(kind) + " " + std::to_string(a.points) + " " +
                   n(a.fStart) + " " + n(a.fStop);
        },
        [&](const DcSweepAnalysis& d) {
            const Component* src = circuit.findByReference(d.source);
            if (!src || (src->typeId() != "voltage-source" && src->typeId() != "current-source")) {
                diag.warn(DiagCode::UnknownSource, d.source);
                return std::string(".op");
            }
            return ".dc " + src->spiceName() + " " + n(d.start) + " " + n(d.stop) + " " + n(d.step);
        },
    }, analysis);
}

std::string NetlistGenerator::pinMeter(const Component& c, int pin) {
    std::string name = "vpin_" + c.spiceName() + "_" + std::to_string(pin);
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
    return name;
}

Netlist NetlistGenerator::generate(const Circuit& circuit, const Analysis& analysis,
                                   Diagnostics& diag, const std::string& title,
                                   bool saveDeviceCurrents, bool showLogicLevels, bool meterPins) {
    Netlist nl;
    nl.analysis = kindOf(analysis);
    nl.nets = circuit.resolveNets(diag);
    nl.lines.push_back("* " + title);

    // Mixed-signal nets: a net touched by digital pins and by analog pins
    // (or ground) gets a separate logic node "<net>_d" and a bridge: a DAC
    // when a digital output drives it, an ADC otherwise. Digital nets with
    // no driver at all float: a loose input reads X, neither 0 nor 1.
    struct NetUse { bool digital = false, analog = false, driven = false; };
    std::map<std::string, NetUse> use;
    for (const auto& c : circuit.components()) {
        if (c->isPassThrough()) continue;
        for (int i = 0; i < c->pinCount(); ++i) {
            NetUse& u = use[nl.nets.netOf(c->pin(i))];
            if (c->isDigital()) {
                u.digital = true;
                if (c->pins()[i].role == PinRole::Output) u.driven = true;
            } else {
                u.analog = true; // includes ground
            }
        }
    }
    auto logicNode = [&](const std::string& net) {
        const NetUse& u = use[net];
        if (!u.analog) return net;
        return (net == "0" ? std::string("gnd") : net) + "_d";
    };

    std::set<std::string> models;
    std::vector<std::string> modelLines;
    auto addModel = [&](const std::string& m) {
        if (models.insert(m).second) modelLines.push_back(m);
    };
    const auto floats = [&](const std::string& net) { return !use[net].driven && !use[net].analog; };
    // 0 V is neither below in_low nor above in_high: the level is X.
    const auto unknownLevel = [&](const std::string& node, const std::string& name) {
        nl.lines.push_back("afloat_" + name + " [0] [" + node + "] simc_float");
        addModel(".model simc_float adc_bridge(in_low=-1 in_high=1)");
    };
    bool anyLimits = false;
    for (const auto& c : circuit.components()) {
        c->validate(diag);
        if (c->isGround()) continue;
        if (c->precision() != c->effectivePrecision())
            diag.warn(DiagCode::PrecisionNotAvailable, c->reference(),
                      std::to_string(int(c->precision())) + ">" + std::to_string(int(c->effectivePrecision())));
        anyLimits |= !c->limits().empty();

        std::vector<std::string> nodes;
        nodes.reserve(c->pinCount());
        for (int symbolPin : c->modelPinOrder()) {
            const std::string net = nl.nets.netOf(c->pin(symbolPin));
            if (c->isPassThrough() && use[net].digital && !use[net].analog) nodes.emplace_back(); // logic, no voltage
            else nodes.push_back(c->isDigital() ? logicNode(net) : net);
            // A pin alone in its net carries nothing (and might be left open).
            if (meterPins && !c->isDigital() && !nodes.back().empty() && nl.nets.pinsOf(net).size() > 1) {
                const std::string meter = pinMeter(*c, symbolPin), inside = "in_" + meter;
                nl.lines.push_back(meter + " " + nodes.back() + " " + inside + " DC 0");
                nodes.back() = inside;
            }
        }

        // A clock or a clear without a wire: nobody knows what the part does.
        if (const auto* d = dynamic_cast<const DigitalComponent*>(c.get())) {
            const auto control = d->controlPins();
            if (std::any_of(control.begin(), control.end(), [&](int p) { return floats(nl.nets.netOf(c->pin(p))); })) {
                for (int p : d->outputPins()) unknownLevel(logicNode(nl.nets.netOf(c->pin(p))), c->reference() + "_" + std::to_string(p));
                continue;
            }
        }

        // A component may emit several lines separated by '\n'.
        const std::string text = c->spiceLine(nodes);
        size_t start = 0;
        while (start < text.size()) {
            size_t end = text.find('\n', start);
            if (end == std::string::npos) end = text.size();
            if (end > start) nl.lines.push_back(text.substr(start, end - start));
            start = end + 1;
        }
        for (auto& m : c->spiceModelLines()) addModel(m);
    }

    // Bridges and pull-downs, in net order for a stable netlist.
    for (const auto& net : nl.nets.netNames()) {
        const NetUse& u = use[net];
        if (!u.digital) continue;
        const std::string d = logicNode(net);
        if (u.analog) {
            if (u.driven) {
                nl.lines.push_back("abridge_" + d + " [" + d + "] [" + net + "] simc_dac");
                addModel(".model simc_dac dac_bridge(out_low=0 out_high=5 out_undef=2.5)");
            } else {
                nl.lines.push_back("abridge_" + d + " [" + net + "] [" + d + "] simc_adc");
                addModel(".model simc_adc adc_bridge(in_low=1.5 in_high=3.5)");
            }
        } else if (!u.driven) {
            unknownLevel(d, d);
        }
        if (showLogicLevels && !u.analog) {
            nl.lines.push_back("alevel_" + d + " [" + d + "] [" + Netlist::levelNode(net) + "] simc_level");
            addModel(".model simc_level dac_bridge(out_low=0 out_high=1 out_undef=0.5 t_rise=1u t_fall=1u)");
        }
    }

    // A model entry may be a whole .subckt block: one netlist line each.
    for (const auto& m : modelLines) {
        size_t start = 0;
        while (start <= m.size()) {
            const size_t end = std::min(m.find('\n', start), m.size());
            if (end > start) nl.lines.push_back(m.substr(start, end - start));
            start = end + 1;
        }
    }
    // Parts with datasheet limits need their currents for the check.
    if (saveDeviceCurrents || anyLimits) nl.lines.push_back(".options savecurrents");
    nl.lines.push_back(analysisCard(circuit, analysis, diag));
    nl.lines.push_back(".end");
    return nl;
}

} // namespace simc

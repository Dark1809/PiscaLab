// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "simc/instruments/InstrumentEngine.h"

#include "simc/core/Netlist.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace simc::instruments {

namespace {

bool countsAsPart(const Component& c) { return !c.isInstrument() && !c.isGround(); }

// Last real value of a node voltage ("0" is ground).
std::optional<double> lastVoltage(const SimulationResult& r, const std::string& net) {
    if (net == "0") return 0.0;
    const SimVector* v = r.voltage(net);
    if (!v || v->real.empty()) return std::nullopt;
    return v->real.back();
}

std::optional<double> lastValue(const SimVector* v) {
    if (!v || v->real.empty()) return std::nullopt;
    return v->real.back();
}

struct Run {
    std::unique_ptr<Circuit> circuit;
    Netlist netlist;
    SimulationResult result;
};

Run simulate(const CircuitBuilder& build, const Analysis& a, const std::string& title, bool currents,
             const NgspiceEngine::ProgressFn& progress, const std::function<void(Circuit&)>& change = {}) {
    Run run;
    run.circuit = build();
    if (change) change(*run.circuit);
    Diagnostics diag;
    run.netlist = NetlistGenerator::generate(*run.circuit, a, diag, title, currents);
    run.result = NgspiceEngine::instance().run(run.netlist, progress);
    return run;
}

// Value shown by a meter in a finished run.
std::optional<double> meterValue(const Run& run, const Component& m) {
    if (m.typeId() == "voltmeter") {
        const auto a = lastVoltage(run.result, run.netlist.nets.netOf(m.pin(0)));
        const auto b = lastVoltage(run.result, run.netlist.nets.netOf(m.pin(1)));
        if (!a || !b) return std::nullopt;
        return *a - *b;
    }
    return lastValue(run.result.current(m.spiceName()));
}

} // namespace

std::vector<const Component*> InstrumentEngine::componentsAcross(const Circuit& c, const NetMap& nets,
                                                                 const Component& meter) {
    const std::string a = nets.netOf(meter.pin(0));
    const std::string b = nets.netOf(meter.pin(1));
    std::vector<const Component*> out;
    if (a.empty() || b.empty() || a == b) return out;
    for (const auto& comp : c.components()) {
        if (comp.get() == &meter || !countsAsPart(*comp)) continue;
        bool onA = false, onB = false;
        for (int i = 0; i < comp->pinCount(); ++i) {
            const std::string n = nets.netOf(comp->pin(i));
            onA |= n == a;
            onB |= n == b;
        }
        if (onA && onB) out.push_back(comp.get());
    }
    return out;
}

bool InstrumentEngine::voltmeterInSeries(const Circuit& c, const NetMap& nets, const Component& meter) {
    const std::string side[2] = {nets.netOf(meter.pin(0)), nets.netOf(meter.pin(1))};
    for (int s = 0; s < 2; ++s) {
        if (side[s].empty() || side[s] == side[1 - s]) continue;
        std::vector<PinRef> others;
        for (const PinRef& p : nets.pinsOf(side[s])) {
            const Component* comp = c.find(p.component);
            if (comp && comp != &meter && !comp->isInstrument()) others.push_back(p);
        }
        if (others.size() != 1) continue;
        const Component* x = c.find(others.front().component);
        if (!x || x->isGround()) continue;
        bool reachesOther = false;
        for (int i = 0; i < x->pinCount(); ++i) reachesOther |= nets.netOf(x->pin(i)) == side[1 - s];
        if (!reachesOther) return true;
    }
    return false;
}

SimulationResult InstrumentEngine::run(const CircuitBuilder& build, const Analysis& analysis, const std::string& title,
                                       bool saveDeviceCurrents, const NgspiceEngine::ProgressFn& progress) {
    Run main = simulate(build, analysis, title, saveDeviceCurrents, progress);
    if (!main.result.ok()) return std::move(main.result);

    struct MeterInfo {
        std::string ref;
        bool volt = true;
        std::vector<std::string> across;
        bool acrossSource = false;
        bool series = false;
        std::optional<double> value;
    };
    std::vector<MeterInfo> meters;
    for (const auto& comp : main.circuit->components()) {
        if (!comp->isInstrument()) continue;
        MeterInfo m;
        m.ref = comp->reference();
        m.volt = comp->typeId() == "voltmeter";
        const NetMap& nets = main.netlist.nets;
        if (!m.volt)
            for (const Component* x : componentsAcross(*main.circuit, nets, *comp)) {
                m.across.push_back(x->reference());
                m.acrossSource |= x->typeId() == "voltage-source";
            }
        else
            m.series = voltmeterInSeries(*main.circuit, nets, *comp);
        m.value = meterValue(main, *comp);
        meters.push_back(m);
    }
    if (meters.empty()) return std::move(main.result);

    const bool hasDc = kindOf(analysis) != AnalysisKind::Ac;

    // Fuses: an ammeter across a source or carrying more than 500 mA opens,
    // and the circuit is simulated again with that meter open.
    std::set<std::string> blown;
    for (const auto& m : meters)
        if (!m.volt && hasDc && (m.acrossSource || (m.value && std::abs(*m.value) > Ammeter::kFuseAmps)))
            blown.insert(m.ref);
    Run* final = &main;
    Run open;
    if (!blown.empty()) {
        open = simulate(build, analysis, title, saveDeviceCurrents, progress, [&](Circuit& c) {
            for (const auto& ref : blown)
                if (auto* am = dynamic_cast<Ammeter*>(c.findByReference(ref))) am->setFuseBlown(true);
        });
        if (open.result.ok()) {
            final = &open;
            for (auto& m : meters)
                if (const Component* comp = open.circuit->findByReference(m.ref)) m.value = meterValue(open, *comp);
        }
    }

    SimulationResult result = std::move(final->result);
    for (const auto& m : meters) {
        MeterReading r;
        r.reference = m.ref;
        r.unit = m.volt ? 'V' : 'A';
        r.status = MeterStatus::Ok;
        if (!hasDc) {
            r.status = MeterStatus::Info;
            r.issue = MeterIssue::NoReading;
            result.meters.push_back(r);
            continue;
        }
        r.value = m.value;
        if (blown.count(m.ref)) {
            r.value.reset();
            r.overload = true;
            r.status = MeterStatus::Error;
            r.issue = m.acrossSource ? MeterIssue::AmmeterOnSource : MeterIssue::FuseBlown;
            r.others = m.across;
        } else if (!m.volt && !m.across.empty()) {
            r.status = MeterStatus::Warning;
            r.issue = MeterIssue::AmmeterInParallel;
            r.others = m.across;
            // What the shorted part carried before the meter was connected.
            Run without = simulate(build, analysis, title, true, {}, [&](Circuit& c) {
                if (Component* am = c.findByReference(m.ref)) c.remove(am->id());
            });
            if (without.result.ok())
                if (const Component* x = without.circuit->findByReference(m.across.front()))
                    if (auto v = lastValue(without.result.deviceCurrent(x->spiceName()))) r.original = std::abs(*v);
        } else if (m.volt && m.series) {
            r.status = MeterStatus::Error;
            r.issue = MeterIssue::VoltmeterInSeries;
            if (m.value) r.circuitCurrent = *m.value / Voltmeter::kInputOhms;
            // Parts left with (almost) no voltage across them.
            const double reading = m.value ? std::abs(*m.value) : 0.0;
            for (const auto& comp : final->circuit->components()) {
                if (!countsAsPart(*comp) || comp->isDigital() || comp->pinCount() != 2 ||
                    comp->typeId() == "voltage-source" || comp->typeId() == "current-source")
                    continue;
                const auto a = lastVoltage(result, final->netlist.nets.netOf(comp->pin(0)));
                const auto b = lastVoltage(result, final->netlist.nets.netOf(comp->pin(1)));
                if (a && b && std::abs(*a - *b) < 0.01 * reading) r.others.push_back(comp->reference());
            }
        } else if (m.volt && m.value && std::abs(*m.value) > Voltmeter::kMaxVolts) {
            r.value.reset();
            r.overload = true;
            r.status = MeterStatus::Warning;
            r.issue = MeterIssue::OverRange;
        }
        if (r.status == MeterStatus::Ok && r.value && *r.value < -1e-12) {
            r.status = MeterStatus::Info;
            r.issue = MeterIssue::ReversedPolarity;
        }
        result.meters.push_back(r);
    }
    return result;
}

Measurements measure(const std::vector<double>& t, const std::vector<double>& y) {
    Measurements m;
    if (y.empty() || t.size() != y.size()) return m;
    m.max = *std::max_element(y.begin(), y.end());
    m.min = *std::min_element(y.begin(), y.end());
    const double span = t.back() - t.front();
    if (span <= 0) {
        m.average = y.front();
        m.rms = std::abs(y.front());
        return m;
    }
    double area = 0.0, area2 = 0.0;
    for (size_t i = 1; i < y.size(); ++i) {
        const double dt = t[i] - t[i - 1];
        area += 0.5 * (y[i] + y[i - 1]) * dt;
        area2 += 0.5 * (y[i] * y[i] + y[i - 1] * y[i - 1]) * dt;
    }
    m.average = area / span;
    m.rms = std::sqrt(std::max(0.0, area2 / span));

    // Rising crossings of the mid level, with 10 % hysteresis.
    const double pp = m.max - m.min;
    if (pp <= 1e-12 * std::max(1.0, std::abs(m.max))) return m;
    const double mid = (m.max + m.min) / 2, low = mid - 0.1 * pp;
    bool armed = y.front() < low;
    std::vector<double> crossings;
    for (size_t i = 1; i < y.size(); ++i) {
        if (y[i] < low) armed = true;
        if (armed && y[i - 1] < mid && y[i] >= mid) {
            const double f = (mid - y[i - 1]) / (y[i] - y[i - 1]);
            crossings.push_back(t[i - 1] + f * (t[i] - t[i - 1]));
            armed = false;
        }
    }
    if (crossings.size() >= 2)
        m.frequency = double(crossings.size() - 1) / (crossings.back() - crossings.front());
    return m;
}

} // namespace simc::instruments

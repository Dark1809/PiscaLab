// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "BoardCurrents.h"

#include "simc/core/BoxPart.h"
#include "simc/core/Displays.h"
#include "simc/core/Netlist.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/Firmware.h"
#include "simc/core/AvrClock.h"
#include "simc/pcb/BoardSync.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace simc::ui {

double heatingCurrent(const std::vector<double>& time, const std::vector<double>& amps, double window) {
    const std::size_t n = std::min(time.size(), amps.size());
    if (n == 0) return 0;
    if (n == 1 || !(time[n - 1] > time[0])) return std::fabs(amps[n - 1]);
    // Area of I² up to each point; I runs straight between two points.
    std::vector<double> area(n, 0.0);
    for (std::size_t i = 1; i < n; ++i) {
        const double a = amps[i - 1], b = amps[i];
        area[i] = area[i - 1] + (a * a + a * b + b * b) / 3 * (time[i] - time[i - 1]);
    }
    if (time[n - 1] - time[0] <= window) return std::sqrt(area[n - 1] / (time[n - 1] - time[0]));
    double most = 0;
    std::size_t from = 0;
    for (std::size_t to = 1; to < n; ++to) {
        while (from + 1 < to && time[to] - time[from + 1] >= window) ++from;
        const double span = time[to] - time[from];
        if (span >= window) most = std::max(most, (area[to] - area[from]) / span);
    }
    return std::sqrt(most);
}

BoardCurrents measureCurrents(const Schematic& drawing, const Analysis& analysis, const std::function<bool(double)>& progress) {
    BoardCurrents out;
    auto built = drawing.buildCircuit();
    Circuit& circuit = *built.circuit;
    Diagnostics known; // the drawing shows its own warnings
    const NetMap nets = circuit.resolveNets(known);

    TranAnalysis run = TranAnalysis::fromSamples(0.1, 5000);
    if (const auto* t = std::get_if<TranAnalysis>(&analysis); t && t->stop > 0) run = *t;
    std::vector<BoxPart*> chips;
    bool displays = false;
    for (const auto& c : circuit.components()) {
        if (auto* box = dynamic_cast<BoxPart*>(c.get()); box && box->isMicrocontroller()) chips.push_back(box);
        displays |= isDisplayKind(c->kindId());
    }
    const auto clocks = prepareClocks(circuit, nets, out.diagnostics, [](const BoxDefinition& d) { return mcu::programLowFuse(d.program); });
    std::unique_ptr<McuCoSim> cosim;
    if (!chips.empty() || displays) {
        markOpenPins(circuit, nets);
        double step = 1e-3;
        for (const auto* c : chips) step = std::min(step, c->definition().syncStep);
        cosim = std::make_unique<McuCoSim>(step);
        if (!chips.empty() && run.stop < 2.0) {
            run.stop = 2.0;
            run.step = std::max(run.step, 1e-3);
        }
        run.maxStep = run.maxStep > 0 ? std::min(run.maxStep, 20 * step) : 20 * step;
        for (const auto& c : circuit.components()) {
            if (!isDisplayKind(c->kindId())) continue;
            std::vector<std::string> nodes;
            for (int i = 0; i < c->pinCount(); ++i) nodes.push_back(nets.netOf(c->pin(i)));
            // An LCD that can be read drives its data pins.
            if (lcdSize(c->kindId()).first > 0 && displayAddress(*c) < 0 && nodes[4] != "0") {
                std::string name = "vlcd";
                for (char ch : c->reference()) name += std::isalnum(static_cast<unsigned char>(ch)) ? char(std::tolower(static_cast<unsigned char>(ch))) : 'x';
                c->setLiveSource(name);
            }
            cosim->addDisplay(*c, nodes);
        }
    }

    const Netlist nl = NetlistGenerator::generate(circuit, run, known, "placa", false, false, true);
    for (auto* c : chips) {
        std::vector<std::string> nodes;
        for (int i = 0; i < c->pinCount(); ++i) nodes.push_back(nl.nets.netOf(c->pin(i)));
        const BoxDefinition& d = c->definition();
        std::unique_ptr<mcu::McuBackend> backend;
        std::string error;
        if (d.program.empty()) out.diagnostics.warn(DiagCode::NoProgram, c->reference());
        else if (const ChipClock& clock = clocks.at(c->reference()); !clock.runs) {} // the warning is there already
        else if (!(backend = mcu::createBackend(d.chip, clock.oscillator, d.program, error, nullptr, clock.divideBy8))) out.diagnostics.warn(DiagCode::ProgramError, c->reference(), error);
        cosim->addChip(*c, nodes, std::move(backend));
    }
    NgspiceEngine& engine = NgspiceEngine::instance();
    const SimulationResult r = engine.run(nl, [&](double percent) {
        if (progress && !progress(percent / 100) && !out.stopped) {
            out.stopped = true;
            engine.requestStop();
        }
    }, cosim.get());
    for (const auto& d : r.diagnostics.items())
        if (d.severity == Severity::Error) out.diagnostics.error(d.code, d.subject, d.detail);
    const SimVector* time = r.scale();
    if (out.stopped || out.diagnostics.hasErrors() || !time || time->real.empty()) return out;
    out.seconds = time->real.back();

    // What enters a net is what leaves it: half of the pins would do. Where a
    // terminal without a part feeds it, only one of the two sides is whole.
    const auto rails = pcb::joinedRails(drawing, built, nets);
    const std::size_t n = time->real.size();
    std::map<std::string, std::pair<std::vector<double>, std::vector<double>>> flow;
    for (const auto& c : circuit.components()) {
        if (c->isDigital() || c->isGround()) continue;
        for (int i = 0; i < c->pinCount(); ++i) {
            const SimVector* v = r.current(NetlistGenerator::pinMeter(*c, i));
            if (!v || v->real.size() != n) continue;
            std::string net = nl.nets.netOf(c->pin(i));
            if (const auto it = rails.find(net); it != rails.end()) net = it->second;
            auto& [into, from] = flow[net];
            into.resize(n);
            from.resize(n);
            for (std::size_t k = 0; k < n; ++k) (v->real[k] > 0 ? into : from)[k] += std::fabs(v->real[k]);
        }
    }
    for (auto& [net, sides] : flow) {
        auto& [into, from] = sides;
        for (std::size_t k = 0; k < n; ++k) into[k] = std::max(into[k], from[k]);
        out.amps[net] = heatingCurrent(time->real, into);
    }
    return out;
}

} // namespace simc::ui

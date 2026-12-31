// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
// A run that lasts until the person stops it keeps only its recent part.

#include "simc/core/ComponentFactory.h"
#include "simc/core/Digital.h"
#include "simc/core/Netlist.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"
#include "RcCircuit.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <complex>
#include <thread>

using namespace simc;
using Catch::Approx;

namespace {

// Clock -> 4-bit counter, and Q1 through an RC: logic and voltages.
struct CountingCircuit {
    Circuit c;
    CountingCircuit() {
        auto& clk = c.adopt(ComponentFactory::create("clock", "CLK1"));
        clk.setParameter("frequency", 20.0);
        auto& cnt = c.adopt(ComponentFactory::create("counter4", "U1"));
        auto& clr = c.adopt(ComponentFactory::create("lswitch", "SW1"));
        clr.setParameter("state", 0.0);
        auto& r = c.adopt(ComponentFactory::create("resistor", "R1"));
        r.setParameter("value", 1e3);
        auto& cap = c.adopt(ComponentFactory::create("capacitor", "C1"));
        cap.setParameter("value", 10e-6);
        auto& g = c.add<Ground>();
        c.connect(clk.pin("CLK"), cnt.pin("CLK"));
        c.connect(clr.pin("Y"), cnt.pin("CLR"));
        c.connect(cnt.pin("Q1"), r.pin(0));
        c.connect(r.pin(1), cap.pin(0));
        c.connect(cap.pin(1), g.pin(0));
        for (const char* q : {"Q0", "Q1", "Q2", "Q3"}) c.setNetLabel(cnt.pin(q), q);
        c.setNetLabel(clk.pin("CLK"), "clk");
        c.setNetLabel(r.pin(1), "rc");
    }

    SimulationResult run(double stop, double window) const {
        McuCoSim cosim(1e-3); // no chips
        cosim.setWindow(window);
        TranAnalysis tran = TranAnalysis::fromSamples(stop, 1000);
        tran.maxStep = 5e-3;
        Diagnostics d;
        const Netlist nl = NetlistGenerator::generate(c, tran, d, "janela", true, true);
        return NgspiceEngine::instance().run(nl, {}, &cosim);
    }
};

SimulationResult simulate(const Circuit& c, const Analysis& a) {
    Diagnostics d;
    return NgspiceEngine::instance().run(NetlistGenerator::generate(c, a, d));
}

Logic levelAt(const LogicTrace& trace, double time) {
    Logic level = Logic::Unknown;
    for (const auto& e : trace)
        if (e.time <= time) level = e.value;
    return level;
}

} // namespace

TEST_CASE("A run with a window keeps its last stretch, the same as in a whole run", "[window]") {
    const CountingCircuit circuit;
    const double stop = 12.0, window = 3.0;
    const SimulationResult whole = circuit.run(stop, 0.0);
    INFO(whole.log);
    REQUIRE(whole.ok());
    REQUIRE(whole.scale()->real.front() < 1e-3);
    CHECK(whole.digitalStart == 0.0);

    const SimulationResult recent = circuit.run(stop, window);
    INFO(recent.log);
    REQUIRE(recent.ok());
    CHECK_FALSE(recent.diagnostics.hasErrors());
    REQUIRE(recent.scale());
    const auto& t = recent.scale()->real;
    CHECK(t.back() == Approx(stop));
    CHECK(t.front() <= stop - window);
    CHECK(t.front() > stop - window - 0.06);
    CHECK(recent.vectors.size() == whole.vectors.size());
    for (const auto& v : recent.vectors) CHECK(v.real.size() == t.size());

    const SimVector* rc = recent.voltage("rc");
    REQUIRE(rc);
    for (double at = stop - window + 0.0123; at < stop; at += 0.05)
        CHECK(*recent.valueAt(*rc, at) == Approx(*whole.valueAt(*whole.voltage("rc"), at)).margin(0.03));
    CHECK(recent.find("@r1[i]"));

    REQUIRE(recent.digital.size() == whole.digital.size());
    CHECK(recent.digitalStart == Approx(t.front()));
    for (const auto& [net, trace] : whole.digital) {
        INFO(net);
        const auto& kept = recent.digital.at(net);
        REQUIRE_FALSE(kept.empty());
        CHECK(kept.front().time <= recent.digitalStart);
        CHECK(kept.size() <= trace.size());
        if (net == "clk") CHECK(kept.size() < 130); // 20 Hz, 3 s: two changes a period
        for (double at = stop - window + 0.0123; at < stop; at += 0.05) CHECK(levelAt(kept, at) == levelAt(trace, at));
    }

    // ngspice does not forget that it was told to keep nothing: what runs
    // afterwards must still have every point.
    const SimulationResult again = circuit.run(1.0, 0.0);
    REQUIRE(again.ok());
    CHECK(again.scale()->real.front() < 1e-3);
    CHECK(again.scale()->real.size() > 200);
    CHECK(again.digitalStart == 0.0);
    CHECK(again.digital.at("clk").size() > 38);

    test::RcStep step;
    const SimulationResult tran = simulate(step.circuit, TranAnalysis::fromSamples(20e-3, 2000));
    REQUIRE(tran.ok());
    CHECK(tran.scale()->real.size() > 1000);
    CHECK(*tran.valueAt(*tran.voltage("out"), 10e-3) == Approx(5 * (1 - std::exp(-1.0))).epsilon(0.005));

    step.source->setAc(1.0);
    AcAnalysis ac;
    ac.fStart = 1;
    ac.fStop = 1e4;
    ac.points = 50;
    const SimulationResult sweep = simulate(step.circuit, ac);
    REQUIRE(sweep.ok());
    REQUIRE(sweep.voltage("out"));
    REQUIRE(sweep.voltage("out")->isComplex());
    const auto& f = sweep.scale()->real;
    REQUIRE(f.size() == 201);
    const double corner = 1.0 / (2 * M_PI * 1e3 * 10e-6);
    for (std::size_t i = 0; i < f.size(); i += 20) {
        const std::complex<double> expected = 1.0 / std::complex<double>(1.0, f[i] / corner);
        CHECK(std::abs(sweep.voltage("out")->complex[i] - expected) < 1e-3);
    }

    const SimulationResult op = simulate(step.circuit, OpAnalysis{});
    REQUIRE(op.ok());
    CHECK(op.opVoltage("out").has_value());
}

TEST_CASE("After a slow stretch the live run does not hurry to catch up", "[window]") {
    const CountingCircuit circuit;
    McuCoSim cosim(1e-3);
    cosim.setRealTime(true);
    cosim.setWindow(60.0);
    using Clock = std::chrono::steady_clock;
    bool slept = false;
    double simBefore = 0.0;
    Clock::time_point wallBefore;
    cosim.setLiveCallback([&](double t, const std::map<std::string, double>&) {
        if (!slept && t > 0.2) {
            slept = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1500));
            simBefore = t;
            wallBefore = Clock::now();
        }
    });
    TranAnalysis tran = TranAnalysis::fromSamples(2.0, 1000);
    tran.maxStep = 5e-3;
    Diagnostics d;
    const Netlist nl = NetlistGenerator::generate(circuit.c, tran, d, "ritmo", false, true);
    REQUIRE(NgspiceEngine::instance().run(nl, {}, &cosim).ok());
    REQUIRE(slept);
    const double wall = std::chrono::duration<double>(Clock::now() - wallBefore).count();
    CHECK(wall > (2.0 - simBefore) - 0.6); // half a second at most in a hurry
}

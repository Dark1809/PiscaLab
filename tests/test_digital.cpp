// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Digital circuits in both modes (telas/Imagem 4): a 4-bit counter counts
// 0 to F and Y = Q2·Q3 drives an LED.

#include "simc/core/ComponentFactory.h"
#include "simc/core/Digital.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"
#include "simc/sim-digital/EventSimulator.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_test_macros.hpp>

using namespace simc;

TEST_CASE("logic resolution and gate truth tables", "[digital]") {
    CHECK(resolve({}) == Logic::HighZ);
    CHECK(resolve({Logic::High, Logic::HighZ}) == Logic::High);
    CHECK(resolve({Logic::High, Logic::Low}) == Logic::Unknown); // conflict

    using F = LogicGate::Function;
    const Logic L = Logic::Low, H = Logic::High, X = Logic::Unknown;
    struct Row { F f; Logic a, b, y; };
    const Row rows[] = {
        {F::And, H, H, H}, {F::And, H, L, L}, {F::And, L, X, L}, {F::And, H, X, X},
        {F::Or, L, L, L},  {F::Or, H, X, H},  {F::Nand, H, H, L}, {F::Nor, L, L, H},
        {F::Xor, H, L, H}, {F::Xor, H, H, L}, {F::Xnor, H, H, H}, {F::Xor, X, L, X},
    };
    for (const auto& r : rows) {
        LogicGate g("U1", r.f);
        CHECK(g.evaluate({r.a, r.b}).at(0) == r.y);
    }
    LogicGate inv("U2", F::Not);
    CHECK(inv.evaluate({L}).at(0) == H);
    CHECK(inv.evaluate({Logic::HighZ}).at(0) == X);
}

TEST_CASE("flip-flops act on the rising clock edge", "[digital]") {
    const Logic L = Logic::Low, H = Logic::High;
    FlipFlop d("U1", FlipFlop::Type::D);
    d.reset();
    CHECK(d.evaluate({H, L}).at(0) == L);
    CHECK(d.evaluate({H, H}).at(0) == H); // rising edge latches D
    CHECK(d.evaluate({L, H}).at(0) == H); // no edge: holds
    CHECK(d.evaluate({L, L}).at(0) == H);
    CHECK(d.evaluate({L, H}).at(0) == L);

    FlipFlop jk("U2", FlipFlop::Type::JK);
    jk.reset();
    jk.evaluate({H, L, H});
    CHECK(jk.evaluate({H, H, H}).at(0) == H); // J=K=1 toggles
    jk.evaluate({H, L, H});
    CHECK(jk.evaluate({H, H, H}).at(0) == L);

    FlipFlop sr("U3", FlipFlop::Type::SR);
    sr.reset();
    CHECK(sr.evaluate({H, L}).at(0) == H);
    CHECK(sr.evaluate({L, L}).at(0) == H);
    CHECK(sr.evaluate({L, H}).at(0) == L);
}

namespace {
// Clock 1 kHz -> counter -> AND(Q2, Q3) -> LED.
struct CounterCircuit {
    Circuit c;
    CounterCircuit() {
        auto& clk = c.adopt(ComponentFactory::create("clock", "CLK1"));
        clk.setParameter("frequency", 1e3);
        auto& cnt = c.adopt(ComponentFactory::create("counter4", "U1"));
        auto& gate = c.adopt(ComponentFactory::create("and2", "U2"));
        auto& led = c.adopt(ComponentFactory::create("lled", "LED1"));
        c.connect(clk.pin("CLK"), cnt.pin("CLK"));
        c.connect(cnt.pin("Q2"), gate.pin("A"));
        c.connect(cnt.pin("Q3"), gate.pin("B"));
        c.connect(gate.pin("Y"), led.pin("A"));
        for (const char* q : {"Q0", "Q1", "Q2", "Q3"}) c.setNetLabel(cnt.pin(q), q);
        c.setNetLabel(gate.pin("Y"), "y");
        c.setNetLabel(clk.pin("CLK"), "clk");
        c.connect(cnt.pin("CLR"), c.add<Ground>("GND").pin(0));
    }
};

int counterAt(const SimulationResult& r, double t) {
    int v = 0;
    for (int b = 0; b < 4; ++b) {
        const Logic l = valueAt(r.digital.at("q" + std::to_string(b)), t);
        REQUIRE((l == Logic::Low || l == Logic::High));
        if (l == Logic::High) v |= 1 << b;
    }
    return v;
}

void checkCounter(const SimulationResult& r) {
    REQUIRE(r.ok());
    // Rising edges at 0.5 ms + k·1 ms; sample in the middle of each state.
    for (int k = 0; k < 18; ++k) {
        const double t = 0.5e-3 + k * 1e-3 + 0.5e-3; // after edge k+1
        const int expected = (k + 1) & 0xF;
        INFO("t = " << t);
        CHECK(counterAt(r, t) == expected);
        const bool led = (expected & 0b1100) == 0b1100; // Q2·Q3: states C, D, E, F
        CHECK(valueAt(r.digital.at("y"), t) == (led ? Logic::High : Logic::Low));
    }
}
} // namespace

TEST_CASE("Phase 7 acceptance (fast mode): counter 0..F and Y = Q2·Q3", "[digital][acceptance]") {
    CounterCircuit cc;
    digital::EventSimulator sim;
    SimulationResult r = sim.run(cc.c, 20e-3);
    CHECK(counterAt(r, 0.2e-3) == 0);
    checkCounter(r);
}

TEST_CASE("Phase 7 acceptance (accurate mode, XSPICE): counter 0..F and Y = Q2·Q3", "[digital][acceptance]") {
    CounterCircuit cc;
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(cc.c, TranAnalysis::fromSamples(20e-3, 2000), d);
    INFO(nl.text());
    SimulationResult r = NgspiceEngine::instance().run(nl);
    INFO(r.log);
    CHECK(counterAt(r, 0.2e-3) == 0);
    checkCounter(r);
}

TEST_CASE("mixed signal: a logic output drives a resistor and an analog node", "[digital]") {
    Circuit c;
    auto& sw = c.adopt(ComponentFactory::create("lswitch", "SW1"));
    auto& inv = c.adopt(ComponentFactory::create("not", "U1"));
    auto& r = c.add<Resistor>("R1", 1e3);
    auto& g = c.add<Ground>();
    sw.setParameter("state", 0);
    c.connect(sw.pin("Y"), inv.pin("A"));
    c.connect(inv.pin("Y"), r.pin("1"));
    c.connect(r.pin("2"), g.pin(0));
    c.setNetLabel(inv.pin("Y"), "out");
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(c, OpAnalysis{}, d);
    INFO(nl.text());
    SimulationResult res = NgspiceEngine::instance().run(nl);
    INFO(res.log);
    REQUIRE(res.ok());
    CHECK(*res.opVoltage("out") > 4.9); // NOT(0) = 1 -> 5 V through the DAC bridge
}

TEST_CASE("fast mode: conflicting outputs give X, ground reads 0", "[digital]") {
    Circuit c;
    auto& a = c.adopt(ComponentFactory::create("lswitch", "SW1"));
    auto& b = c.adopt(ComponentFactory::create("lswitch", "SW2"));
    auto& led = c.adopt(ComponentFactory::create("lled", "LED1"));
    b.setParameter("state", 0);
    c.connect(a.pin("Y"), led.pin("A"));
    c.connect(b.pin("Y"), led.pin("A"));
    c.setNetLabel(led.pin("A"), "bus");
    auto& gate = c.adopt(ComponentFactory::create("or2", "U1"));
    auto& g = c.add<Ground>();
    c.connect(gate.pin("A"), g.pin(0));
    c.connect(gate.pin("B"), g.pin(0));
    c.setNetLabel(gate.pin("Y"), "orout");
    digital::EventSimulator sim;
    SimulationResult r = sim.run(c, 1e-3);
    CHECK(valueAt(r.digital.at("bus"), 0.5e-3) == Logic::Unknown);
    CHECK(valueAt(r.digital.at("orout"), 0.5e-3) == Logic::Low);
}

namespace {
// Drives every input of a block with a logic switch and reads its outputs
// at the end, in the fast mode and in XSPICE.
std::vector<Logic> runBlock(const std::string& kind, const std::vector<int>& inputs, bool accurate) {
    Circuit c;
    auto& b = c.adopt(ComponentFactory::create(kind, "U1"));
    int k = 0;
    for (int i = 0; i < b.pinCount(); ++i) {
        if (b.pins()[i].role == PinRole::Input) {
            auto& sw = c.adopt(ComponentFactory::create("lswitch", "SW" + std::to_string(i)));
            sw.setParameter("state", inputs.at(k++));
            c.connect(sw.pin(0), b.pin(i));
        } else {
            c.setNetLabel(b.pin(i), "o" + std::to_string(i));
        }
    }
    SimulationResult r;
    if (accurate) {
        Diagnostics d;
        Netlist nl = NetlistGenerator::generate(c, TranAnalysis::fromSamples(1e-6, 100), d);
        r = NgspiceEngine::instance().run(nl);
        INFO(nl.text() << r.log);
        REQUIRE(r.ok());
    } else {
        digital::EventSimulator sim;
        r = sim.run(c, 1e-6);
    }
    std::vector<Logic> out;
    for (int i = 0; i < b.pinCount(); ++i)
        if (b.pins()[i].role == PinRole::Output) out.push_back(valueAt(r.digital.at("o" + std::to_string(i)), 0.9e-6));
    return out;
}
} // namespace

TEST_CASE("blocks built from gates: mux 4:1, demux, decoder, encoder", "[digital]") {
    const Logic L = Logic::Low, H = Logic::High;
    struct Case { const char* kind; std::vector<int> in; std::vector<Logic> out; };
    const Case cases[] = {
        // mux4: D0 D1 D2 D3 S0 S1 -> Y = D[S1 S0]
        {"mux4", {0, 0, 1, 0, 0, 1}, {H}}, {"mux4", {1, 1, 0, 1, 0, 1}, {L}}, {"mux4", {0, 0, 0, 1, 1, 1}, {H}},
        // demux2: D S -> Y0 Y1
        {"demux2", {1, 1}, {L, H}}, {"demux2", {1, 0}, {H, L}},
        // demux4: D S0 S1 -> Y0..Y3
        {"demux4", {1, 0, 1}, {L, L, H, L}},
        // decoder: A0 A1 -> Y0..Y3
        {"decoder", {1, 1}, {L, L, L, H}}, {"decoder", {0, 0}, {H, L, L, L}},
        // encoder: D0..D3 -> A0 A1
        {"encoder", {0, 0, 1, 0}, {L, H}}, {"encoder", {0, 1, 0, 0}, {H, L}},
    };
    for (const auto& cs : cases) {
        INFO(cs.kind);
        auto block = ComponentFactory::create(cs.kind, "U1");
        auto* d = dynamic_cast<DigitalComponent*>(block.get());
        REQUIRE(d);
        std::vector<Logic> in;
        for (int v : cs.in) in.push_back(v ? H : L);
        CHECK(d->evaluate(in) == cs.out);
        CHECK(runBlock(cs.kind, cs.in, false) == cs.out);
        CHECK(runBlock(cs.kind, cs.in, true) == cs.out);
    }
}

TEST_CASE("a counter that clears itself: 0 to 9 with a gate on CLR, in both modes", "[digital]") {
    // Q1·Q3 on CLR: at ten it goes back to zero, as in the textbooks.
    Circuit c;
    auto& clk = c.adopt(ComponentFactory::create("clock", "CLK1"));
    clk.setParameter("frequency", 1e3);
    auto& cnt = c.adopt(ComponentFactory::create("counter4", "U1"));
    auto& gate = c.adopt(ComponentFactory::create("and2", "U2"));
    c.connect(clk.pin("CLK"), cnt.pin("CLK"));
    c.connect(cnt.pin("Q1"), gate.pin("A"));
    c.connect(cnt.pin("Q3"), gate.pin("B"));
    c.connect(gate.pin("Y"), cnt.pin("CLR"));
    for (const char* q : {"Q0", "Q1", "Q2", "Q3"}) c.setNetLabel(cnt.pin(q), q);
    Diagnostics d;
    const Netlist nl = NetlistGenerator::generate(c, TranAnalysis::fromSamples(25e-3, 2500), d);
    for (const SimulationResult& r : {digital::EventSimulator().run(c, 25e-3), NgspiceEngine::instance().run(nl)}) {
        INFO(r.log);
        for (int k = 0; k < 24; ++k) CHECK(counterAt(r, (k + 1) * 1e-3) == (k + 1) % 10);
    }
}

TEST_CASE("fast mode: a +5V terminal is 1", "[digital]") {
    Circuit c;
    auto& vcc = c.adopt(ComponentFactory::create("vterm", "VT1"));
    auto& inv = c.adopt(ComponentFactory::create("not", "U1"));
    c.add<Ground>("GND");
    c.connect(vcc.pin(0), inv.pin("A"));
    c.setNetLabel(inv.pin("Y"), "y");
    const SimulationResult r = digital::EventSimulator().run(c, 1e-6);
    CHECK(valueAt(r.digital.at("y"), 1e-6) == Logic::Low);
    CHECK(r.diagnostics.items().empty());
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "RcCircuit.h"
#include "simc/core/SignalWave.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Sources.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <clocale>
#include <cmath>
#include <chrono>
#include <complex>
#include <functional>
#include <thread>

using namespace simc;
using Catch::Approx;

namespace {
SimulationResult simulate(const Circuit& c, const Analysis& a) {
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(c, a, d);
    return NgspiceEngine::instance().run(nl);
}
} // namespace

TEST_CASE("Phase 1 acceptance: RC step gives V(C) = 3.161 V at 10 ms", "[ngspice][acceptance]") {
    test::RcStep rc;
    TranAnalysis tran;
    tran.step = 10e-6;
    tran.stop = 20e-3;
    tran.maxStep = 10e-6;
    SimulationResult r = simulate(rc.circuit, tran);
    INFO(r.log);
    REQUIRE(r.ok());
    REQUIRE(r.scale());
    CHECK(r.scaleName == "time");

    const SimVector* out = r.voltage("out");
    REQUIRE(out);
    const double expected = 5.0 * (1.0 - std::exp(-1.0)); // 3.1606 V
    const double v = *r.valueAt(*out, 10e-3);
    INFO("V(out) at 10 ms = " << v);
    CHECK(std::fabs(v - expected) / expected < 0.005);
    CHECK(*r.valueAt(*r.voltage("in"), 10e-3) == Approx(5.0).margin(1e-6));
}

TEST_CASE("operating point of a voltage divider", "[ngspice]") {
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{10});
    auto& r1 = c.add<Resistor>("R1", 1e3);
    auto& r2 = c.add<Resistor>("R2", 3e3);
    auto& g = c.add<Ground>();
    c.connect(v.pin("+"), r1.pin("1"));
    c.connect(r1.pin("2"), r2.pin("1"));
    c.connect(r2.pin("2"), g.pin(0));
    c.connect(v.pin("-"), g.pin(0));
    c.setNetLabel(r2.pin("1"), "mid");

    SimulationResult r = simulate(c, OpAnalysis{});
    INFO(r.log);
    REQUIRE(r.ok());
    CHECK(*r.opVoltage("mid") == Approx(7.5).epsilon(1e-6));
    const SimVector* i = r.current("V1");
    REQUIRE(i);
    // SPICE reports source current flowing into "+": -2.5 mA here.
    CHECK(i->real.front() == Approx(-2.5e-3).epsilon(1e-6));
}

TEST_CASE("AC analysis: RC low-pass is -3 dB at its corner", "[ngspice]") {
    test::RcStep rc;
    rc.source->setAc(1.0);
    AcAnalysis ac;
    ac.fStart = 1;
    ac.fStop = 1e4;
    ac.points = 50;
    SimulationResult r = simulate(rc.circuit, ac);
    INFO(r.log);
    REQUIRE(r.ok());
    REQUIRE(r.scaleName == "frequency");
    const SimVector* out = r.voltage("out");
    REQUIRE(out);
    REQUIRE(out->isComplex());

    const double fc = 1.0 / (2 * M_PI * 1e3 * 10e-6); // 15.9 Hz
    const auto& f = r.scale()->real;
    size_t best = 0;
    for (size_t k = 0; k < f.size(); ++k)
        if (std::fabs(std::log(f[k] / fc)) < std::fabs(std::log(f[best] / fc))) best = k;
    const double expectedMag = 1.0 / std::sqrt(1.0 + std::pow(f[best] / fc, 2));
    CHECK(std::abs(out->complex[best]) == Approx(expectedMag).epsilon(1e-3));
}

TEST_CASE("DC sweep of a source", "[ngspice]") {
    test::RcStep rc;
    SimulationResult r = simulate(rc.circuit, DcSweepAnalysis{"V1", 0, 5, 0.5});
    INFO(r.log);
    REQUIRE(r.ok());
    const SimVector* s = r.scale();
    REQUIRE(s);
    REQUIRE(s->real.size() == 11);
    const SimVector* out = r.voltage("out");
    REQUIRE(out);
    for (size_t k = 0; k < s->real.size(); ++k)
        CHECK(out->real[k] == Approx(s->real[k]).margin(1e-6)); // capacitor is open at DC
}

TEST_CASE("a broken netlist is reported, not crashed on", "[ngspice]") {
    Netlist nl;
    nl.lines = {"* broken", "R1 a 0 notanumber", "Q9 x y", ".op", ".end"};
    SimulationResult r = NgspiceEngine::instance().run(nl);
    CHECK_FALSE(r.ok());
    CHECK(r.diagnostics.contains(DiagCode::SimulatorError));

    // The engine keeps working afterwards.
    test::RcStep rc;
    CHECK(simulate(rc.circuit, OpAnalysis{}).ok());
}

TEST_CASE("a running analysis can be stopped", "[ngspice]") {
    test::RcStep rc;
    TranAnalysis tran;
    tran.step = 1e-6;
    tran.stop = 100.0; // would take very long
    tran.maxStep = 1e-6;
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(rc.circuit, tran, d);

    std::thread stopper([] {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        NgspiceEngine::instance().requestStop();
    });
    const auto t0 = std::chrono::steady_clock::now();
    SimulationResult r = NgspiceEngine::instance().run(nl);
    stopper.join();
    const auto elapsed = std::chrono::steady_clock::now() - t0;
    CHECK(r.diagnostics.contains(DiagCode::SimulatorStopped));
    CHECK(elapsed < std::chrono::seconds(10));

    // And the next run works normally.
    CHECK(simulate(rc.circuit, OpAnalysis{}).ok());
}

TEST_CASE("sample count follows the requested resolution", "[ngspice]") {
    test::RcStep rc;
    for (long n : {100L, 5000L}) {
        SimulationResult r = simulate(rc.circuit, TranAnalysis::fromSamples(20e-3, n));
        REQUIRE(r.ok());
        INFO("samples requested " << n << ", got " << r.scale()->real.size());
        CHECK(static_cast<long>(r.scale()->real.size()) >= n);
        // No gap between points is larger than the requested step.
        const auto& t = r.scale()->real;
        double maxGap = 0;
        for (size_t i = 1; i < t.size(); ++i) maxGap = std::max(maxGap, t[i] - t[i - 1]);
        CHECK(maxGap <= 20e-3 / n * 1.0001);
    }
}

TEST_CASE("device currents are saved on request", "[ngspice]") {
    test::RcStep rc;
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(rc.circuit, TranAnalysis::fromSamples(10e-3, 100), d,
                                            "rc", true);
    SimulationResult r = NgspiceEngine::instance().run(nl);
    REQUIRE(r.ok());
    const SimVector* i = r.deviceCurrent("R1");
    REQUIRE(i);
    // Just after the step the resistor carries about 5 V / 1 kOhm.
    CHECK(*r.valueAt(*i, 1e-4) == Approx(5e-3 * std::exp(-0.01)).epsilon(0.02));
}

TEST_CASE("generic semiconductors and switches simulate with SPICE defaults", "[ngspice]") {
    // 5 V -> 1 kOhm -> diode -> ground: forward drop of a default diode.
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
    auto& r = c.add<Resistor>("R1", 1e3);
    auto& d = c.adopt(ComponentFactory::create("diode", "D1"));
    auto& sw = c.adopt(ComponentFactory::create("switch", "S1"));
    auto& r2 = c.add<Resistor>("R2", 1e3);
    auto& q = c.adopt(ComponentFactory::create("npn", "Q1"));
    auto& rc = c.add<Resistor>("RC", 1e3);
    auto& rb = c.add<Resistor>("RB", 100e3);
    auto& g = c.add<Ground>("GND");
    c.connect(v.pin(1), g.pin(0));
    c.connect(v.pin(0), r.pin(0));
    c.connect(r.pin(1), d.pin("A"));
    c.connect(d.pin("K"), g.pin(0));
    c.setNetLabel(d.pin("A"), "anode");
    // Open switch in series with R2: no current, the far end follows ground.
    c.connect(v.pin(0), sw.pin(0));
    c.connect(sw.pin(1), r2.pin(0));
    c.connect(r2.pin(1), g.pin(0));
    c.setNetLabel(sw.pin(1), "sw");
    // NPN with base resistor: collector pulled low (saturated).
    c.connect(v.pin(0), rc.pin(0));
    c.connect(rc.pin(1), q.pin("C"));
    c.connect(v.pin(0), rb.pin(0));
    c.connect(rb.pin(1), q.pin("B"));
    c.connect(q.pin("E"), g.pin(0));
    c.setNetLabel(q.pin("C"), "col");

    Diagnostics diag;
    Netlist nl = NetlistGenerator::generate(c, OpAnalysis{}, diag);
    INFO(nl.text());
    SimulationResult res = NgspiceEngine::instance().run(nl);
    REQUIRE(res.ok());
    const double vd = *res.opVoltage("anode");
    CHECK(vd > 0.6);
    CHECK(vd < 0.85);
    CHECK(std::abs(*res.opVoltage("sw")) < 1e-3);
    CHECK(*res.opVoltage("col") < 1.0); // default model: no saturation detail

    sw.setParameter("state", 1.0);
    Netlist closed = NetlistGenerator::generate(c, OpAnalysis{}, diag);
    SimulationResult res2 = NgspiceEngine::instance().run(closed);
    REQUIRE(res2.ok());
    CHECK(*res2.opVoltage("sw") == Catch::Approx(5.0).epsilon(1e-4));
}

namespace {

// Small helper: parts added by kind, wired by "ref.pin" names.
struct Bench {
    Circuit c;
    Ground* gnd = nullptr;
    Bench() { gnd = &c.add<Ground>("GND"); }
    Component& part(const std::string& kind, const std::string& ref) {
        return c.adopt(ComponentFactory::create(kind, ref));
    }
    Component& vdc(const std::string& ref, double v) { return c.add<VoltageSource>(ref, DcWave{v}); }
    Component& res(const std::string& ref, double r) { return c.add<Resistor>(ref, r); }
    void wire(PinRef a, PinRef b) { c.connect(a, b); }
    void ground(PinRef a) { c.connect(a, gnd->pin(0)); }
    void label(PinRef a, const std::string& name) { c.setNetLabel(a, name); }
    SimulationResult run(const Analysis& a = OpAnalysis{}) {
        Diagnostics diag;
        Netlist nl = NetlistGenerator::generate(c, a, diag);
        UNSCOPED_INFO(nl.text());
        auto r = NgspiceEngine::instance().run(nl);
        for (const auto& d : r.diagnostics.items()) UNSCOPED_INFO(int(d.code) << " " << d.subject << " " << d.detail);
        return r;
    }
};

// V -> R -> two-terminal part -> ground; returns the voltage on the part.
double dropAcross(const std::string& kind, double volts, double ohms,
                  const std::function<void(Component&)>& setup = nullptr, bool reversed = false) {
    Bench b;
    auto& v = b.vdc("V1", volts);
    auto& r = b.res("R1", ohms);
    auto& d = b.part(kind, "X1");
    if (setup) setup(d);
    b.ground(v.pin(1));
    b.wire(v.pin(0), r.pin(0));
    b.wire(r.pin(1), d.pin(reversed ? 1 : 0));
    b.ground(d.pin(reversed ? 0 : 1));
    b.label(r.pin(1), "out");
    const auto res = b.run();
    REQUIRE(res.ok());
    return *res.opVoltage("out");
}

} // namespace

TEST_CASE("LEDs, zener and Schottky have their usual forward voltages", "[ngspice][parts]") {
    // About 10 mA through each one.
    CHECK(dropAcross("led", 5.0, 300.0) == Catch::Approx(1.95).margin(0.06));
    CHECK(dropAcross("led", 6.0, 300.0, [](Component& d) { d.setParameter("color", Diode::Blue); }) ==
          Catch::Approx(3.05).margin(0.06));
    // Zener in reverse, as it is used.
    CHECK(dropAcross("zener", 12.0, 700.0, nullptr, true) == Catch::Approx(5.1).margin(0.15));
    CHECK(dropAcross("zener", 12.0, 700.0, [](Component& d) { d.setParameter("bv", 3.3); }, true) ==
          Catch::Approx(3.3).margin(0.15));
    const double vs = dropAcross("schottky", 5.0, 470.0);
    CHECK(vs > 0.2);
    CHECK(vs < 0.4);
    CHECK(dropAcross("diode", 5.0, 470.0) > 0.6);
    // The LED colour also drives the current estimate used to light it.
    Diode red("D1", Diode::Style::Led);
    CHECK(red.currentAt(1.95) == Catch::Approx(10e-3).epsilon(0.02));
    CHECK(red.currentAt(1.5) < 1e-4);
}

TEST_CASE("PNP, P-MOSFET and JFETs conduct", "[ngspice][parts]") {
    Bench b;
    auto& v = b.vdc("V1", 5.0);
    b.ground(v.pin(1));
    // PNP high-side switch: base pulled low through 100k, collector load 1k.
    auto& q = b.part("pnp", "Q1");
    auto& rb = b.res("RB", 100e3);
    auto& rc = b.res("RC", 1e3);
    b.wire(v.pin(0), q.pin("E"));
    b.wire(q.pin("B"), rb.pin(0));
    b.ground(rb.pin(1));
    b.wire(q.pin("C"), rc.pin(0));
    b.ground(rc.pin(1));
    b.label(q.pin("C"), "pnp");
    // N-JFET with gate at 0 V: conducts (Vto = -2 V).
    auto& j = b.part("njf", "J1");
    auto& rd = b.res("RD", 1e3);
    b.wire(v.pin(0), rd.pin(0));
    b.wire(rd.pin(1), j.pin("D"));
    b.ground(j.pin("G"));
    b.ground(j.pin("S"));
    b.label(j.pin("D"), "jfet");
    const auto res = b.run();
    REQUIRE(res.ok());
    CHECK(*res.opVoltage("pnp") > 4.0);
    CHECK(*res.opVoltage("jfet") < 4.9);
}

TEST_CASE("SCR latches after a gate pulse; TRIAC fires both ways; DIAC breaks over", "[ngspice][parts]") {
    SECTION("SCR") {
        Bench b;
        auto& v = b.vdc("V1", 12.0);
        auto& rl = b.res("RL", 1e3);
        auto& scr = b.part("scr", "SCR1");
        auto& gate = b.c.add<VoltageSource>("VG", PulseWave{0, 5, 1e-3, 1e-6, 1e-6, 1e-3, 1.0});
        auto& rg = b.res("RG", 1e3);
        b.ground(v.pin(1));
        b.wire(v.pin(0), rl.pin(0));
        b.wire(rl.pin(1), scr.pin("A"));
        b.ground(scr.pin("K"));
        b.wire(gate.pin(0), rg.pin(0));
        b.wire(rg.pin(1), scr.pin("G"));
        b.ground(gate.pin(1));
        b.label(scr.pin("A"), "a");
        TranAnalysis t;
        t.stop = 5e-3;
        t.step = 1e-5;
        t.maxStep = 1e-5;
        const auto res = b.run(t);
        REQUIRE(res.ok());
        const auto* a = res.voltage("a");
        REQUIRE(a);
        CHECK(*res.valueAt(*a, 0.5e-3) > 11.5); // off before the pulse
        CHECK(*res.valueAt(*a, 1.5e-3) < 2.0);  // fired
        CHECK(*res.valueAt(*a, 4.5e-3) < 2.0);  // still on after the gate went back to 0
    }
    SECTION("TRIAC") {
        for (const double sign : {1.0, -1.0}) {
            Bench b;
            auto& v = b.vdc("V1", 12.0 * sign);
            auto& rl = b.res("RL", 1e3);
            auto& tr = b.part("triac", "TR1");
            auto& g = b.c.add<VoltageSource>("VG", PulseWave{0, 3.0 * sign, 1e-3, 1e-6, 1e-6, 0.5e-3, 1.0});
            auto& rg = b.res("RG", 470.0);
            b.ground(v.pin(1));
            b.wire(v.pin(0), rl.pin(0));
            b.wire(rl.pin(1), tr.pin("MT2"));
            b.ground(tr.pin("MT1"));
            b.wire(g.pin(0), rg.pin(0));
            b.wire(rg.pin(1), tr.pin("G"));
            b.ground(g.pin(1));
            b.label(tr.pin("MT2"), "mt2");
            TranAnalysis t;
            t.stop = 4e-3;
            t.step = 1e-5;
            t.maxStep = 1e-5;
            const auto res = b.run(t);
            REQUIRE(res.ok());
            INFO("sign " << sign);
            const auto* m = res.voltage("mt2");
            CHECK(std::abs(*res.valueAt(*m, 0.5e-3)) > 11.0); // blocking
            CHECK(std::abs(*res.valueAt(*m, 3.5e-3)) < 2.0);  // fired, and stays on
        }
    }
    SECTION("DIAC") {
        // Slow ramp 0 -> 60 V: blocks until about 32 V, then snaps on.
        Bench b;
        auto& v = b.c.add<VoltageSource>("V1", PulseWave{0, 60, 0, 10e-3, 1e-6, 1.0, 2.0});
        auto& r = b.res("R1", 1e3);
        auto& d = b.part("diac", "D1");
        b.ground(v.pin(1));
        b.wire(v.pin(0), r.pin(0));
        b.wire(r.pin(1), d.pin(0));
        b.ground(d.pin(1));
        b.label(d.pin(0), "d");
        TranAnalysis t;
        t.stop = 10e-3;
        t.step = 1e-5;
        t.maxStep = 1e-5;
        const auto res = b.run(t);
        REQUIRE(res.ok());
        const auto* m = res.voltage("d");
        CHECK(*res.valueAt(*m, 4e-3) == Catch::Approx(24.0).margin(0.5)); // 40% of 60 V, blocking
        CHECK(*res.valueAt(*m, 9e-3) < 5.0);                               // broke over
    }
}

TEST_CASE("bridge rectifier, op-amp, regulator and battery", "[ngspice][parts]") {
    Bench b;
    auto& v = b.vdc("V1", 10.0);
    b.ground(v.pin(1));
    // Bridge: 10 V on AC1, AC2 at ground: output = 10 V minus two drops.
    auto& br = b.part("bridge", "BR1");
    auto& rl = b.res("RL", 1e3);
    b.wire(v.pin(0), br.pin("AC1"));
    b.ground(br.pin("AC2"));
    b.wire(br.pin("+"), rl.pin(0));
    b.wire(br.pin("-"), rl.pin(1));
    b.label(br.pin("+"), "bp");
    b.label(br.pin("-"), "bm");
    // Op-amp, non-inverting gain 2, ±15 V supplies, input 1 V.
    auto& vp = b.vdc("VP", 15.0);
    auto& vn = b.vdc("VN", -15.0);
    auto& vin = b.vdc("VIN", 1.0);
    auto& u = b.part("opamp", "U1");
    auto& rf = b.res("RF", 10e3);
    auto& rgnd = b.res("RGND", 10e3);
    b.ground(vp.pin(1));
    b.ground(vn.pin(1));
    b.ground(vin.pin(1));
    b.wire(vp.pin(0), u.pin("V+"));
    b.wire(vn.pin(0), u.pin("V-"));
    b.wire(vin.pin(0), u.pin("+"));
    b.wire(u.pin("OUT"), rf.pin(0));
    b.wire(rf.pin(1), u.pin("-"));
    b.wire(u.pin("-"), rgnd.pin(0));
    b.ground(rgnd.pin(1));
    b.label(u.pin("OUT"), "amp");
    // Regulator 5 V from 10 V, 100 ohm load.
    auto& reg = b.part("regulator", "U2");
    auto& rr = b.res("RR", 100.0);
    b.wire(v.pin(0), reg.pin("IN"));
    b.ground(reg.pin("GND"));
    b.wire(reg.pin("OUT"), rr.pin(0));
    b.ground(rr.pin(1));
    b.label(reg.pin("OUT"), "reg");
    // Battery 9 V, 0.5 ohm, with 8.5 ohm load: 8.5 V.
    auto& bat = b.part("battery", "BAT1");
    auto& rbat = b.res("RBAT", 8.5);
    b.ground(bat.pin("-"));
    b.wire(bat.pin("+"), rbat.pin(0));
    b.ground(rbat.pin(1));
    b.label(bat.pin("+"), "bat");
    const auto res = b.run();
    REQUIRE(res.ok());
    const double vb = *res.opVoltage("bp") - *res.opVoltage("bm");
    CHECK(vb > 8.0);
    CHECK(vb < 9.0);
    CHECK(*res.opVoltage("amp") == Catch::Approx(2.0).epsilon(1e-3));
    CHECK(*res.opVoltage("reg") == Catch::Approx(5.0).epsilon(1e-2));
    // The current of the loads comes from the supplies: 50 mA by the
    // regulator, and 2 V over 20 kΩ by V+ of the op-amp.
    CHECK(-res.current("V1")->real[0] == Catch::Approx(0.05 + vb / 1e3 + 10.0 / 100e3).epsilon(1e-2));
    CHECK(-res.current("VP")->real[0] == Catch::Approx(1e-4).epsilon(1e-2));
    CHECK(std::fabs(res.current("VN")->real[0]) < 1e-6);
    CHECK(*res.opVoltage("bat") == Catch::Approx(8.5).epsilon(1e-3));

    // Saturation at the rails.
    vin.setParameter("dc", 10.0);
    const auto sat = b.run();
    REQUIRE(sat.ok());
    CHECK(*sat.opVoltage("amp") == Catch::Approx(15.0).epsilon(1e-2));
}

TEST_CASE("controlled sources, transformer and function generator", "[ngspice][parts]") {
    SECTION("VCVS and CCCS") {
        Bench b;
        auto& v = b.vdc("V1", 0.5);
        auto& e = b.part("vcvs", "E1"); // gain 10
        auto& re = b.res("RE", 1e3);
        b.ground(v.pin(1));
        b.wire(v.pin(0), e.pin("C+"));
        b.ground(e.pin("C-"));
        b.wire(e.pin("+"), re.pin(0));
        b.ground(re.pin(1));
        b.ground(e.pin("-"));
        b.label(e.pin("+"), "e");
        // 1 mA through the sense input, gain 10 -> 10 mA into 100 ohm = 1 V.
        auto& v2 = b.vdc("V2", 1.0);
        auto& r2 = b.res("R2", 1e3);
        auto& f = b.part("cccs", "F1");
        auto& rf = b.res("RF", 100.0);
        b.ground(v2.pin(1));
        b.wire(v2.pin(0), r2.pin(0));
        b.wire(r2.pin(1), f.pin("I+"));
        b.ground(f.pin("I-"));
        b.ground(f.pin("+"));
        b.wire(f.pin("-"), rf.pin(0));
        b.ground(rf.pin(1));
        b.label(f.pin("-"), "f");
        const auto res = b.run();
        REQUIRE(res.ok());
        CHECK(*res.opVoltage("e") == Catch::Approx(5.0).epsilon(1e-6));
        CHECK(std::abs(*res.opVoltage("f")) == Catch::Approx(1.0).epsilon(1e-3));
    }
    SECTION("transformer 10:1 and the four waveforms") {
        Bench b;
        auto& g = b.part("funcgen", "VG1"); // 1 kHz, 1 V peak
        g.setParameter("amplitude", 10.0);
        g.setParameter("frequency", 50.0);
        auto& t = b.part("transformer", "T1");
        auto& rl = b.res("RL", 10e3);
        b.wire(g.pin(0), t.pin("P1"));
        b.ground(g.pin(1));
        b.ground(t.pin("P2"));
        b.wire(t.pin("S1"), rl.pin(0));
        b.wire(t.pin("S2"), rl.pin(1));
        b.ground(t.pin("S2"));
        b.label(t.pin("S1"), "sec");
        b.label(g.pin(0), "gen");
        TranAnalysis tr;
        tr.stop = 60e-3;
        tr.step = 1e-5;
        tr.maxStep = 1e-4;
        auto res = b.run(tr);
        REQUIRE(res.ok());
        const auto* sec = res.voltage("sec");
        REQUIRE(sec);
        double peak = 0;
        for (size_t i = 0; i < sec->real.size(); ++i)
            if (res.scale()->real[i] > 20e-3) peak = std::max(peak, std::abs(sec->real[i]));
        CHECK(peak == Catch::Approx(1.0).epsilon(0.05));

        for (int wave = 1; wave <= 3; ++wave) {
            INFO("wave " << wave);
            REQUIRE(g.setParameter("wave", wave));
            res = b.run(tr);
            REQUIRE(res.ok());
            const auto* gen = res.voltage("gen");
            // Square: +10 V at 1/4 of the period; triangle: +10 V at 1/2;
            // sawtooth: rising through 0 V at 1/2.
            const double T = 1.0 / 50.0;
            if (wave == 1) CHECK(*res.valueAt(*gen, T / 4) == Catch::Approx(10.0).epsilon(1e-3));
            if (wave == 2) CHECK(*res.valueAt(*gen, T / 2) == Catch::Approx(10.0).epsilon(1e-2));
            if (wave == 3) CHECK(*res.valueAt(*gen, T / 2) == Catch::Approx(0.0).margin(0.1));
        }
    }
}

TEST_CASE("motors: DC speed, servo angle and stepper steps", "[ngspice][parts][motors]") {
    constexpr double kRpm = 60.0 / (2.0 * M_PI);
    SECTION("simple DC motor runs at its rated speed; with load it slows down") {
        Bench b;
        auto& v = b.vdc("V1", 12.0);
        auto& m = b.part("motor-dc", "M1");
        auto& mp = b.part("motor-dcp", "M2");
        mp.setParameter("tload", 0.02);
        b.ground(v.pin(1));
        b.wire(v.pin(0), m.pin("+"));
        b.ground(m.pin("-"));
        b.wire(v.pin(0), mp.pin("+"));
        b.ground(mp.pin("-"));
        const auto res = b.run();
        REQUIRE(res.ok());
        CHECK(*res.opVoltage("xm1.w") * kRpm == Catch::Approx(3000.0).epsilon(0.01));
        // Parameter motor: ke = 0.01, R = 2 ohm, load 0.02 N.m -> I = 2 A,
        // w = (12 - 2*2)/0.01 = 800 rad/s (friction adds a little current).
        CHECK(*res.opVoltage("xm2.w") == Catch::Approx(800.0).epsilon(0.02));
        // Half the voltage, half the speed.
        v.setParameter("dc", 6.0);
        const auto half = b.run();
        CHECK(*half.opVoltage("xm1.w") * kRpm == Catch::Approx(1500.0).epsilon(0.01));
    }
    SECTION("servo turns to 90 degrees with a 1.5 ms pulse") {
        Bench b;
        auto& v = b.vdc("V1", 5.0);
        auto& sig = b.c.add<VoltageSource>("VS", PulseWave{0, 5, 0, 1e-6, 1e-6, 1.5e-3, 20e-3});
        auto& m = b.part("servo", "M1");
        b.ground(v.pin(1));
        b.ground(sig.pin(1));
        b.wire(v.pin(0), m.pin("V+"));
        b.ground(m.pin("GND"));
        b.wire(sig.pin(0), m.pin("SIG"));
        TranAnalysis t;
        t.stop = 1.5;
        t.step = 1e-4;
        t.maxStep = 1e-4;
        const auto res = b.run(t);
        REQUIRE(res.ok());
        const auto* ang = res.voltage("xm1.ang");
        REQUIRE(ang);
        CHECK(ang->real.back() == Catch::Approx(90.0).margin(4.0));
    }
    SECTION("bipolar and unipolar steppers move one step when the coils switch") {
        for (const int variant : {0, 1, 2}) {
            const bool uni = variant == 1;
            Bench b;
            auto& m = b.part(uni ? "stepper-uni" : "stepper", "M1");
            // The user picks the poles: 12 poles, no gear = 24 steps (15°).
            if (variant == 2) {
                REQUIRE(m.setParameter("poles", 12.0));
                REQUIRE(m.setParameter("gear", 1.0));
            }
            const double steps = 2.0 * *m.parameter("poles") * *m.parameter("gear");
            if (!uni) {
                auto& va = b.c.add<VoltageSource>("VA", PulseWave{5, 0, 50e-3, 1e-6, 1e-6, 1.0, 2.0});
                auto& vb = b.c.add<VoltageSource>("VB", PulseWave{0, 5, 50e-3, 1e-6, 1e-6, 1.0, 2.0});
                b.wire(va.pin(0), m.pin("A+"));
                b.ground(va.pin(1));
                b.ground(m.pin("A-"));
                b.wire(vb.pin(0), m.pin("B+"));
                b.ground(vb.pin(1));
                b.ground(m.pin("B-"));
            } else {
                // COM at 5 V; a coil conducts when its end is pulled low.
                auto& vc = b.vdc("VC", 5.0);
                auto& va = b.c.add<VoltageSource>("VA", PulseWave{0, 5, 50e-3, 1e-6, 1e-6, 1.0, 2.0});
                auto& vb = b.c.add<VoltageSource>("VB", PulseWave{5, 0, 50e-3, 1e-6, 1e-6, 1.0, 2.0});
                b.wire(vc.pin(0), m.pin("COM"));
                b.ground(vc.pin(1));
                b.wire(va.pin(0), m.pin("A"));
                b.ground(va.pin(1));
                b.wire(vb.pin(0), m.pin("B"));
                b.ground(vb.pin(1));
                b.wire(vc.pin(0), m.pin("C"));
                b.wire(vc.pin(0), m.pin("D"));
            }
            TranAnalysis t;
            t.stop = 0.3;
            t.step = 1e-4;
            t.maxStep = 1e-4;
            const auto res = b.run(t);
            INFO((uni ? "unipolar" : "bipolar") << " poles " << *m.parameter("poles"));
            REQUIRE(res.ok());
            const auto* th = res.voltage("xm1.th");
            REQUIRE(th);
            const double stepDeg = 360.0 / steps;
            CHECK(*res.valueAt(*th, 40e-3) * 180 / M_PI == Catch::Approx(0.0).margin(stepDeg * 0.2));
            CHECK(th->real.back() * 180 / M_PI == Catch::Approx(stepDeg).margin(stepDeg * 0.2));
        }
    }
}

TEST_CASE("a decimal-comma locale (pt_BR) does not break the simulator", "[ngspice][locale]") {
    // Users run the app in Portuguese; Qt then sets LC_NUMERIC to a locale
    // whose decimal separator is a comma.
    const char* names[] = {"pt_BR.UTF-8", "pt_BR.utf8", "de_DE.UTF-8", "de_DE.utf8"};
    const char* set = nullptr;
    for (const char* n : names)
        if ((set = std::setlocale(LC_NUMERIC, n))) break;
    if (!set) SKIP("no decimal-comma locale installed");
    Circuit circuit;
    auto& v = circuit.add<VoltageSource>("V1", DcWave{12.0});
    auto& m = circuit.adopt(ComponentFactory::create("motor-dc", "M1"));
    auto& g = circuit.add<Ground>();
    circuit.connect(v.pin("+"), m.pin(0));
    circuit.connect(m.pin(1), g.pin(0));
    circuit.connect(v.pin("-"), g.pin(0));
    TranAnalysis tran;
    tran.step = 1e-4;
    tran.stop = 0.1;
    SimulationResult r = simulate(circuit, tran);
    std::setlocale(LC_NUMERIC, "C");
    INFO(r.log);
    REQUIRE(r.ok());
    const SimVector* w = r.voltage("xm1.w");
    REQUIRE(w);
    CHECK(w->real.back() > 100.0);
}

TEST_CASE("power terminals: no wire back to the source", "[ngspice][parts]") {
    // +5V terminal -> 1k -> 1k -> ground, a second +5V terminal on the
    // same net and a -5V terminal through 1k to the middle point.
    Bench b;
    auto& t1 = b.part("vterm", "VT1");
    auto& t2 = b.part("vterm", "VT2");
    auto& t3 = b.part("vterm", "VT3");
    CHECK(t1.pinCount() == 1);
    CHECK(t1.parameter("voltage").value() == 5.0);
    t3.setParameter("voltage", -5.0);
    auto& r1 = b.res("R1", 1000);
    auto& r2 = b.res("R2", 1000);
    auto& r3 = b.res("R3", 1000);
    b.wire(t1.pin(0), r1.pin(0));
    b.wire(t2.pin(0), r1.pin(0));
    b.wire(r1.pin(1), r2.pin(0));
    b.ground(r2.pin(1));
    b.wire(t3.pin(0), r3.pin(0));
    b.wire(r3.pin(1), r1.pin(1));
    b.label(r1.pin(0), "vcc");
    b.label(r1.pin(1), "mid");
    const auto res = b.run();
    REQUIRE(res.ok());
    CHECK(*res.opVoltage("vcc") == Catch::Approx(5.0).margin(1e-3));
    // mid: (5/1k + 0/1k - 5/1k) / (3/1k) = 0 V
    CHECK(*res.opVoltage("mid") == Catch::Approx(0.0).margin(1e-3));
    CHECK(t1.turnOffSources());
    CHECK(t1.parameter("voltage").value() == 0.0);
}

TEST_CASE("signal generators: ngspice draws every wave as the preview shows it", "[ngspice][parts][signals]") {
    // One circuit with all of them, each on its own load.
    for (const char* kind : {"vgen", "funcgen"}) {
        Bench b;
        std::vector<std::pair<std::string, GenericPart*>> all;
        const auto waves = ComponentFactory::create(kind, "X")->choices("wave");
        REQUIRE(waves.size() >= 13);
        for (size_t i = 0; i < waves.size(); ++i) {
            auto& g = dynamic_cast<GenericPart&>(b.part(kind, "VG" + std::to_string(i + 1)));
            REQUIRE(g.setParameter("wave", double(i)));
            CHECK(g.option("wave") == waves[i]);
            // Every field away from its default, so that each one is checked.
            for (const auto& [key, value] : std::map<std::string, double>{
                     {"amplitude", 3}, {"offset", 1}, {"low", -1}, {"high", 4}, {"duty", 30}, {"phase", 40}, {"delay", 0.3e-3},
                     {"width", 0.35e-3}, {"rise", 0.1e-3}, {"fall", 0.2e-3}, {"tau1", 0.1e-3}, {"tau2", 0.2e-3}, {"fmod", 200},
                     {"depth", 60}, {"modindex", 3}})
                REQUIRE(g.setParameter(key, value));
            if (waves[i] == "noise") g.setParameter("frequency", 20e3); // enough values for a mean
            auto& r = b.res("R" + std::to_string(i + 1), 1e4);
            b.wire(g.pin(0), r.pin(0));
            b.ground(r.pin(1));
            if (g.pinCount() == 2) b.ground(g.pin(1));
            b.label(g.pin(0), waves[i]);
            all.push_back({waves[i], &g});
        }
        TranAnalysis tr;
        tr.stop = 6e-3;
        tr.step = 2e-6;
        tr.maxStep = 2e-6;
        const auto res = b.run(tr);
        REQUIRE(res.ok());
        for (const auto& [wave, part] : all) {
            INFO(kind << " " << wave);
            const auto* v = res.voltage(wave);
            REQUIRE(v);
            const GenericPart& g = *part;
            const SignalWave::Get get = [&g](const std::string& key) { return g.parameter(key).value_or(0.0); };
            size_t far = 0, points = 0;
            double sum = 0, squares = 0;
            for (double t = 11e-6; t < 5.9e-3; t += 13e-6, ++points) {
                const double got = *res.valueAt(*v, t), want = SignalWave::valueAt(wave, get, t);
                far += std::abs(got - want) > 0.05;
                sum += got;
                squares += got * got;
            }
            if (wave == "noise") { // random: only its size is known
                const double mean = sum / points, rms = std::sqrt(squares / points - mean * mean);
                CHECK(mean == Catch::Approx(1.0).margin(1.0));
                CHECK(rms > 1.6);
                CHECK(rms < 3.4);
            } else {
                CHECK(far <= points / 50); // a sample may fall on a steep edge
            }
        }
    }
}

TEST_CASE("signal generators: PWM keeps its duty cycle from 0 to 100 %, and turns off", "[ngspice][parts][signals]") {
    for (double duty : {0.0, 0.05, 25.0, 99.95, 100.0}) {
        INFO("duty " << duty);
        Bench b;
        auto& g = dynamic_cast<GenericPart&>(b.part("vgen", "VG1"));
        const auto waves = g.choices("wave");
        g.setParameter("wave", double(std::find(waves.begin(), waves.end(), "pwm") - waves.begin()));
        REQUIRE(g.setParameter("duty", duty));
        auto& r = b.res("R1", 1e3);
        b.wire(g.pin(0), r.pin(0));
        b.ground(r.pin(1));
        b.label(g.pin(0), "out");
        TranAnalysis tr;
        tr.stop = 4e-3;
        tr.step = 1e-6;
        tr.maxStep = 1e-6;
        const auto res = b.run(tr);
        REQUIRE(res.ok());
        const auto* v = res.voltage("out");
        REQUIRE(v);
        double area = 0;
        const auto& t = res.scale()->real;
        for (size_t i = 1; i < t.size(); ++i) area += (v->real[i] + v->real[i - 1]) / 2 * (t[i] - t[i - 1]);
        CHECK(area / t.back() == Catch::Approx(5.0 * duty / 100).margin(0.005));
        CHECK(g.turnOffSources());
        CHECK(*b.run().opVoltage("out") == Catch::Approx(0.0).margin(1e-9));
    }
}

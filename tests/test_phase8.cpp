// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/AvrClock.h"
#include "simc/core/BoxPart.h"
#include "simc/core/GenericParts.h"
#include "simc/core/Circuit.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Sources.h"
#include "simc/mcu/AvrBackend.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <atomic>
#include <set>

using namespace simc;

namespace {

// 5 V supply, the ATmega328P, and PB5 (D13) -> 220 Ω -> LED -> GND.
struct BlinkCircuit {
    Circuit circuit;
    BoxPart* mcu = nullptr;
    Diode* led = nullptr;
    explicit BlinkCircuit(BoxDefinition def = atmega328pDefinition()) {
        auto& v = circuit.add<VoltageSource>("V1", DcWave{5.0});
        mcu = &circuit.add<BoxPart>("U1", def);
        auto& r = circuit.add<Resistor>("R1", 220.0);
        led = &circuit.add<Diode>("D1", Diode::Style::Led);
        auto& g = circuit.add<Ground>();
        circuit.connect(v.pin("+"), mcu->pin("VCC"));
        circuit.connect(v.pin("-"), g.pin(0));
        circuit.connect(mcu->pin("GND"), g.pin(0));
        const bool chip = std::any_of(def.pins.begin(), def.pins.end(), [](const BoxPinDef& p) { return p.name == "PB5"; });
        circuit.connect(mcu->pin(chip ? "PB5" : "D13"), r.pin("1"));
        circuit.connect(r.pin("2"), led->pin("A"));
        circuit.connect(led->pin("K"), g.pin(0));
        circuit.setNetLabel(r.pin("1"), "d13");
        circuit.setNetLabel(r.pin("2"), "led");
    }
};

std::vector<std::string> nodesOf(const Netlist& nl, const Component& c) {
    std::vector<std::string> nodes;
    for (int i = 0; i < c.pinCount(); ++i) nodes.push_back(nl.nets.netOf(c.pin(i)));
    return nodes;
}

SimulationResult runBlink(BlinkCircuit& b, double stop, const std::string& program, McuCoSim** out = nullptr) {
    Diagnostics diag;
    TranAnalysis tran = TranAnalysis::fromSamples(stop, 2000);
    tran.maxStep = b.mcu->definition().syncStep;
    Diagnostics netDiag;
    markOpenPins(b.circuit, b.circuit.resolveNets(netDiag));
    Netlist nl = NetlistGenerator::generate(b.circuit, tran, diag, "blink");
    static McuCoSim* keep = nullptr;
    auto cosim = std::make_unique<McuCoSim>(b.mcu->definition().syncStep);
    std::unique_ptr<mcu::McuBackend> backend;
    if (!program.empty()) {
        auto sim = std::make_unique<mcu::AvrBackend>(uint32_t(b.mcu->definition().clock), b.mcu->definition().chip);
        std::string error;
        REQUIRE(sim->load(program, error));
        backend = std::move(sim);
    }
    cosim->addChip(*b.mcu, nodesOf(nl, *b.mcu), std::move(backend));
    SimulationResult r = NgspiceEngine::instance().run(nl, {}, cosim.get());
    delete keep;
    keep = cosim.release();
    if (out) *out = keep;
    return r;
}

// Times where the LED current crosses 1 mA.
std::vector<double> ledEdges(const SimulationResult& r) {
    const SimVector* t = r.find("time");
    const SimVector* led = r.voltage("led");
    REQUIRE(t);
    REQUIRE(led);
    std::vector<double> edges;
    bool on = led->real.front() > 1.5;
    for (size_t i = 0; i < t->real.size(); ++i) {
        const bool now = led->real[i] > 1.5;
        if (now != on) edges.push_back(t->real[i]);
        on = now;
    }
    return edges;
}

std::string exampleHex(const std::string& chip) {
    const std::string folder = chip == "atmega328" ? std::string("atmega328p") : chip;
    return std::string(SIMC_SOURCE_DIR) + "/data/biblioteca-basica/" + folder + "/exemplos/pisca-led.hex";
}

} // namespace

TEST_CASE("Every AVR the app offers runs its own example", "[phase8]") {
    // Checked, not assumed (spec 4.4): every chip offered loads its own
    // example; the 328PB has other peripherals and is not described.
    for (const auto& chip : supportedChips()) {
        if (chip.ownClock) continue; // tests/test_esp32.cpp, tests/test_stm32.cpp
        INFO(chip.id);
        mcu::AvrBackend sim(uint32_t(chip.clock), chip.id);
        std::string error;
        CHECK(sim.load(exampleHex(chip.id), error));
        CHECK(error.empty());
    }
    mcu::AvrBackend pb(16000000, "atmega328pb");
    std::string error;
    CHECK_FALSE(pb.load(SIMC_EXAMPLES_DIR "/mcu/blink.hex", error));
}

TEST_CASE("A box part lays out its pins on the four sides", "[phase8]") {
    const BoxDefinition d = atmega328pDefinition();
    const SymbolShape s = boxShape(d);
    REQUIRE(s.pins.size() == d.pins.size());
    for (size_t i = 0; i < s.pins.size(); ++i) {
        if (d.pins[i].side == 'L') CHECK(s.pins[i].x < s.bodyMin.x);
        if (d.pins[i].side == 'R') CHECK(s.pins[i].x > s.bodyMax.x);
        if (d.pins[i].side == 'T') CHECK(s.pins[i].y < s.bodyMin.y);
        if (d.pins[i].side == 'B') CHECK(s.pins[i].y > s.bodyMax.y);
    }
    // No two pins on the same point.
    auto pts = s.pins;
    std::sort(pts.begin(), pts.end());
    CHECK(std::adjacent_find(pts.begin(), pts.end()) == pts.end());

    // The chip is drawn like its PDIP-28 package seen from above: pin 1 top
    // left, 14 bottom left, 15 bottom right, 28 top right.
    REQUIRE(d.pins.size() == 28);
    CHECK(isDipLayout(d));
    auto at = [&](int number) {
        for (size_t i = 0; i < d.pins.size(); ++i)
            if (d.pins[i].number == number) return s.pins[i];
        return GridPoint{999, 999};
    };
    for (int n = 1; n < 14; ++n) {
        CHECK(at(n).x == at(n + 1).x);
        CHECK(at(n).y < at(n + 1).y);
        CHECK(at(29 - n).y == at(n).y); // across the chip
    }
    CHECK(at(1).x < 0);
    CHECK(at(28).x > 0);
    CHECK(d.pins[6].name == "VCC");
    CHECK(d.pins[6].number == 7);
    // Two GND pins are fine (same name, same place); only one must be wired.
    const auto checks = checkBox(d);
    CHECK(std::none_of(checks.begin(), checks.end(), [](const BoxCheckItem& c) { return !c.ok && c.code != BoxCheck::FootprintMissing; }));
    BoxPart part("U1", d);
    CHECK_FALSE(part.pins()[7].optional);  // GND, pin 8
    CHECK(part.pins()[20].optional);       // GND, pin 22
    CHECK(part.pinIndex("19") == part.pinIndex("PB5"));
    CHECK_FALSE(isDipLayout(BoxDefinition{}));
}

TEST_CASE("Checks of a new part are warnings with a reason", "[phase8]") {
    BoxDefinition d = atmega328pDefinition();
    auto has = [](const std::vector<BoxCheckItem>& v, BoxCheck c) {
        return std::any_of(v.begin(), v.end(), [&](const BoxCheckItem& i) { return i.code == c; });
    };
    auto ok = checkBox(d);
    CHECK(has(ok, BoxCheck::PinsNamed));
    CHECK(has(ok, BoxCheck::TargetsUnique));
    CHECK(has(ok, BoxCheck::ChipKnown));
    CHECK(has(ok, BoxCheck::PowerOk));
    CHECK(has(ok, BoxCheck::FootprintMissing)); // PCB comes later

    d.pins[3].target = "PD0"; // two pins on PD0
    d.pins[2].name = "";
    d.chip = "atmega328pb";
    auto bad = checkBox(d);
    CHECK(has(bad, BoxCheck::TargetRepeated));
    CHECK(has(bad, BoxCheck::PinNameMissing));
    CHECK(has(bad, BoxCheck::ChipUnknown));

    BoxDefinition sub;
    sub.behavior = BoxDefinition::Behavior::Subcircuit;
    sub.modelName = "DIV";
    sub.modelText = ".subckt DIV in out gnd\nR1 in out 1k\nR2 out gnd 1k\n.ends\n";
    sub.pins = {{"IN", "", "in", 'L'}, {"OUT", "", "out", 'R'}};
    auto s = checkBox(sub);
    CHECK(has(s, BoxCheck::NodeWithoutPin));
    sub.pins.push_back({"GND", "", "gnd", 'B'});
    CHECK(has(checkBox(sub), BoxCheck::ModelOk));
}

TEST_CASE("A user part from a .subckt simulates through its pins", "[phase8]") {
    BoxDefinition sub;
    sub.behavior = BoxDefinition::Behavior::Subcircuit;
    sub.title = "Divisor";
    sub.modelName = "DIV";
    sub.modelText = ".subckt DIV in out gnd\nR1 in out 1k\nR2 out gnd 3k\n.ends DIV\n";
    sub.pins = {{"IN", "", "in", 'L'}, {"OUT", "", "out", 'R'}, {"GND", "", "gnd", 'B'}};
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{8.0});
    auto& u = c.add<BoxPart>("U1", sub);
    auto& g = c.add<Ground>();
    c.connect(v.pin("+"), u.pin("IN"));
    c.connect(v.pin("-"), g.pin(0));
    c.connect(u.pin("GND"), g.pin(0));
    c.setNetLabel(u.pin("OUT"), "out");
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(c, OpAnalysis{}, d, "div");
    const auto r = NgspiceEngine::instance().run(nl);
    REQUIRE(r.ok());
    REQUIRE(r.voltage("out"));
    CHECK(r.voltage("out")->real.back() == Catch::Approx(6.0).margin(1e-6));
}

TEST_CASE("Free pins of the chip get no driver in the netlist", "[phase8]") {
    BlinkCircuit b;
    Diagnostics d;
    markOpenPins(b.circuit, b.circuit.resolveNets(d));
    CHECK(b.mcu->drivenPins() == std::vector<std::string>{"PB5"});
    Netlist nl = NetlistGenerator::generate(b.circuit, TranAnalysis::fromSamples(1e-3, 10), d, "t");
    const std::string text = nl.text();
    CHECK(text.find("VU1_PB5F") != std::string::npos);
    CHECK(text.find("external") != std::string::npos);
    CHECK(text.find("VU1_PD0F") == std::string::npos);
    // Open pins and AREF/AVCC/RESET give no "pino sem ligação" warning.
    for (const auto& item : d.items()) CHECK(item.code != DiagCode::UnconnectedPin);
}

TEST_CASE("Phase 8 acceptance: blink.hex blinks an LED in the circuit", "[phase8][acceptance]") {
    BlinkCircuit b;
    const auto r = runBlink(b, 1.6, SIMC_EXAMPLES_DIR "/mcu/blink.hex");
    REQUIRE(r.ok());
    const auto edges = ledEdges(r);
    // blink.c toggles PB5, prints "LED ligado" (12 characters at 9600 baud,
    // about 12,5 ms, waiting for the UART) and waits 500 × 1 ms: one edge
    // every ~513 ms, exactly what the real chip does.
    REQUIRE(edges.size() >= 3);
    for (size_t i = 1; i < edges.size(); ++i) {
        CHECK(edges[i] - edges[i - 1] > 0.505);
        CHECK(edges[i] - edges[i - 1] < 0.525);
    }
    // While it is on, the LED current is what 5 V, 220 Ω and an LED give.
    const SimVector* d13 = r.voltage("d13");
    const SimVector* led = r.voltage("led");
    const SimVector* t = r.find("time");
    double maxI = 0;
    for (size_t i = 0; i < t->real.size(); ++i) maxI = std::max(maxI, (d13->real[i] - led->real[i]) / 220.0);
    CHECK(maxI > 8e-3);
    CHECK(maxI < 20e-3);
}

TEST_CASE("Without supply the chip does not run, and says so", "[phase8]") {
    BlinkCircuit b;
    dynamic_cast<VoltageSource*>(b.circuit.findByReference("V1"))->setParameter("dc", 0.0);
    const auto r = runBlink(b, 0.05, SIMC_EXAMPLES_DIR "/mcu/blink.hex");
    REQUIRE(r.ok());
    CHECK(ledEdges(r).empty());
    CHECK(r.diagnostics.contains(DiagCode::McuUnpowered));
}

TEST_CASE("The sync step bounds how late an output reaches the circuit", "[phase8]") {
    BoxDefinition d = atmega328pDefinition();
    d.syncStep = 20e-6;
    BlinkCircuit b(d);
    const auto r = runBlink(b, 0.06, SIMC_EXAMPLES_DIR "/mcu/blink.hex");
    REQUIRE(r.ok());
    // blink.c prints a 29-character greeting at 9600 baud, then sets PB5: the
    // last character finds room in the buffer when the 27th has left, after
    // 27 x 10 bits of 104 us.
    const auto edges = ledEdges(r);
    REQUIRE_FALSE(edges.empty());
    CHECK(edges.front() > 0.0280);
    CHECK(edges.front() < 0.0283);
    CHECK(r.serial.count("U1"));
}

namespace {
const char* kExamples = SIMC_SOURCE_DIR "/data/biblioteca-basica/atmega328p/exemplos/";

std::vector<double> edgesOf(const SimulationResult& r, const std::string& net, double threshold = 2.5) {
    const SimVector* t = r.find("time");
    const SimVector* v = r.voltage(net);
    REQUIRE(t);
    REQUIRE(v);
    std::vector<double> e;
    bool high = v->real.front() > threshold;
    for (size_t i = 0; i < v->real.size(); ++i) {
        const bool now = v->real[i] > threshold;
        if (now != high) e.push_back(t->real[i]);
        high = now;
    }
    return e;
}
} // namespace

TEST_CASE("A button read by the program changes while it runs (live input)", "[phase8]") {
    // botao-led.hex: PD2 with pull-up; pressed (to GND) lights the LED on PB5.
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
    auto& u = c.add<BoxPart>("U1", atmega328pDefinition());
    auto& sw = c.add<AnalogSwitch>("S1", true);
    auto& r = c.add<Resistor>("R1", 220.0);
    auto& led = c.add<Diode>("D1", Diode::Style::Led);
    auto& g = c.add<Ground>();
    c.connect(v.pin("+"), u.pin("VCC"));
    c.connect(v.pin("-"), g.pin(0));
    c.connect(u.pin("GND"), g.pin(0));
    c.connect(u.pin("PD2"), sw.pin(0));
    c.connect(sw.pin(1), g.pin(0));
    c.connect(u.pin("PB5"), r.pin("1"));
    c.connect(r.pin("2"), led.pin("A"));
    c.connect(led.pin("K"), g.pin(0));
    c.setNetLabel(u.pin("PB5"), "d13");
    c.setNetLabel(u.pin("PD2"), "d2");
    sw.setLiveSource("vlive_s1");

    Diagnostics d;
    markOpenPins(c, c.resolveNets(d));
    TranAnalysis tran = TranAnalysis::fromSamples(0.2, 400);
    tran.maxStep = 1e-3;
    Netlist nl = NetlistGenerator::generate(c, tran, d, "botao");
    REQUIRE(nl.text().find("vlive_s1") != std::string::npos);
    McuCoSim cosim(50e-6);
    auto sim = std::make_unique<mcu::AvrBackend>();
    std::string err;
    REQUIRE(sim->load(std::string(kExamples) + "botao-led.hex", err));
    std::vector<std::string> nodes;
    for (int i = 0; i < u.pinCount(); ++i) nodes.push_back(nl.nets.netOf(u.pin(i)));
    cosim.addChip(u, nodes, std::move(sim));
    // The "user" presses the button at t = 0,1 s.
    std::atomic<bool> pressed{false};
    cosim.setLiveCallback([&](double t, const std::map<std::string, double>&) { if (t > 0.1) pressed = true; }, 0.0);
    cosim.setExternalValues([&](const std::string& s) -> std::optional<double> {
        if (s == "vlive_s1") return pressed ? 1.0 : 0.0;
        return std::nullopt;
    });
    const auto res = NgspiceEngine::instance().run(nl, {}, &cosim);
    REQUIRE(res.ok());
    const auto e13 = edgesOf(res, "d13");
    REQUIRE(e13.size() == 1); // the LED lights once, when pressed, and not at start-up
    CHECK(e13.front() > 0.1);
    CHECK(e13.front() < 0.102); // within a few sync steps
    const auto e2 = edgesOf(res, "d2");
    REQUIRE_FALSE(e2.empty());
    CHECK(res.voltage("d2")->real.front() == Catch::Approx(0.0).margin(0.1)); // reset: no pull-up yet
}

TEST_CASE("Turning the pull-ups on is not a button press for the pin interrupts", "[phase8][pullup]") {
    // pcint-botoes.hex: buttons to GND on PC2 (LED on) and PC3 (LED off), both
    // read in PCINT1_vect. Closed from the start: a pin that never moved asks
    // for no interrupt either.
    const bool heldAtStart = GENERATE(false, true);
    INFO("PC2 held at start: " << heldAtStart);
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
    auto& u = c.add<BoxPart>("U1", atmega328pDefinition());
    auto& on = c.add<AnalogSwitch>("S1", true);
    auto& off = c.add<AnalogSwitch>("S2", true);
    auto& r = c.add<Resistor>("R1", 220.0);
    auto& led = c.add<Diode>("D1", Diode::Style::Led);
    auto& g = c.add<Ground>();
    c.connect(v.pin("+"), u.pin("VCC"));
    c.connect(v.pin("-"), g.pin(0));
    c.connect(u.pin("GND"), g.pin(0));
    c.connect(u.pin("PC2"), on.pin(0));
    c.connect(on.pin(1), g.pin(0));
    c.connect(u.pin("PC3"), off.pin(0));
    c.connect(off.pin(1), g.pin(0));
    c.connect(u.pin("PD0"), r.pin("1"));
    c.connect(r.pin("2"), led.pin("A"));
    c.connect(led.pin("K"), g.pin(0));
    c.setNetLabel(u.pin("PD0"), "d0");
    on.setLiveSource("vlive_s1");
    off.setLiveSource("vlive_s2");

    Diagnostics d;
    markOpenPins(c, c.resolveNets(d));
    TranAnalysis tran = TranAnalysis::fromSamples(0.4, 400);
    tran.maxStep = 1e-3;
    Netlist nl = NetlistGenerator::generate(c, tran, d, "pcint");
    McuCoSim cosim(50e-6);
    auto sim = std::make_unique<mcu::AvrBackend>();
    std::string err;
    REQUIRE(sim->load(SIMC_SOURCE_DIR "/tests/data/pcint-botoes.hex", err));
    cosim.addChip(u, nodesOf(nl, u), std::move(sim));
    // PC2 pressed from 0,1 to 0,15 s (or held since the start and released at
    // 0,05 s first), PC3 from 0,25 to 0,3 s.
    std::atomic<double> now{0.0};
    cosim.setLiveCallback([&](double t, const std::map<std::string, double>&) { now = t; }, 0.0);
    cosim.setExternalValues([&](const std::string& s) -> std::optional<double> {
        const double t = now;
        if (s == "vlive_s1") return (heldAtStart && t < 0.05) || (t > 0.1 && t < 0.15) ? 1.0 : 0.0;
        if (s == "vlive_s2") return t > 0.25 && t < 0.3 ? 1.0 : 0.0;
        return std::nullopt;
    });
    const auto res = NgspiceEngine::instance().run(nl, {}, &cosim);
    REQUIRE(res.ok());
    const auto edges = edgesOf(res, "d0");
    CAPTURE(edges);
    REQUIRE(edges.size() == 2);
    CHECK(edges[0] == Catch::Approx(0.1).margin(0.002));
    CHECK(edges[1] == Catch::Approx(0.25).margin(0.002));
}

TEST_CASE("The ADC reads the circuit: a potentiometer sets the blink speed", "[phase8]") {
    // pot-pisca.hex: half period = 50 ms + ADC0 reading (0..1023) ms.
    auto halfPeriod = [](double position) {
        Circuit c;
        auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
        auto& u = c.add<BoxPart>("U1", atmega328pDefinition());
        auto& pot = c.add<Potentiometer>("RV1", 10e3, position);
        auto& g = c.add<Ground>();
        c.connect(v.pin("+"), u.pin("VCC"));
        c.connect(v.pin("+"), u.pin("AVCC"));
        c.connect(v.pin("-"), g.pin(0));
        c.connect(u.pin("GND"), g.pin(0));
        c.connect(pot.pin(0), g.pin(0));
        c.connect(pot.pin(2), v.pin("+"));
        c.connect(pot.pin(1), u.pin("PC0"));
        c.setNetLabel(u.pin("PB5"), "d13");
        Diagnostics d;
        markOpenPins(c, c.resolveNets(d), {"d13"});
        TranAnalysis tran = TranAnalysis::fromSamples(1.0, 1000);
        tran.maxStep = 1e-3;
        Netlist nl = NetlistGenerator::generate(c, tran, d, "pot");
        McuCoSim cosim(50e-6);
        auto sim = std::make_unique<mcu::AvrBackend>();
        std::string err;
        REQUIRE(sim->load(std::string(kExamples) + "pot-pisca.hex", err));
        std::vector<std::string> nodes;
        for (int i = 0; i < u.pinCount(); ++i) nodes.push_back(nl.nets.netOf(u.pin(i)));
        cosim.addChip(u, nodes, std::move(sim));
        const auto res = NgspiceEngine::instance().run(nl, {}, &cosim);
        REQUIRE(res.ok());
        const auto e = edgesOf(res, "d13");
        REQUIRE(e.size() >= 3);
        return e[2] - e[1];
    };
    // 25 % of 5 V -> ADC ≈ 256 -> ≈ 306 ms; 5 % -> ADC ≈ 51 -> ≈ 101 ms.
    CHECK(halfPeriod(25.0) == Catch::Approx(0.306).margin(0.01));
    CHECK(halfPeriod(5.0) == Catch::Approx(0.101).margin(0.01));
}

TEST_CASE("Joystick: wiper voltages and button, the same with fixed and with live values", "[phase8][joystick]") {
    const bool live = GENERATE(false, true);
    CAPTURE(live);
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
    auto& j = c.add<Joystick>("JS1");
    auto& up = c.add<Resistor>("R1", 10e3);
    auto& g = c.add<Ground>();
    c.connect(v.pin("+"), j.pin("+5V"));
    c.connect(v.pin("-"), g.pin(0));
    c.connect(j.pin("GND"), g.pin(0));
    c.connect(up.pin("1"), v.pin("+"));
    c.connect(up.pin("2"), j.pin("SW"));
    c.setNetLabel(j.pin("VRx"), "vrx");
    c.setNetLabel(j.pin("VRy"), "vry");
    c.setNetLabel(j.pin("SW"), "sw");
    REQUIRE(j.setParameter("x", 20.0));
    REQUIRE(j.setParameter("y", 100.0));
    CHECK_FALSE(j.setParameter("y", 101.0));
    if (live) j.setLiveSource("vlive_js1");
    auto measure = [&](bool pressed, double sw) {
        REQUIRE(j.setParameter("state", pressed ? 1.0 : 0.0));
        Diagnostics d;
        Netlist nl = NetlistGenerator::generate(c, TranAnalysis::fromSamples(1e-3, 20), d, "joystick");
        McuCoSim cosim(50e-6);
        cosim.setExternalValues([&](const std::string& s) -> std::optional<double> {
            const auto values = j.liveValues();
            for (size_t i = 0; i < values.size(); ++i)
                if (s == Component::liveSourceName("vlive_js1", i)) return values[i];
            return std::nullopt;
        });
        const auto r = NgspiceEngine::instance().run(nl, {}, live ? &cosim : nullptr);
        REQUIRE(r.ok());
        CHECK(r.voltage("vrx")->real.back() == Catch::Approx(1.0).margin(0.01));
        CHECK(r.voltage("vry")->real.back() == Catch::Approx(5.0).margin(0.01));
        CHECK(r.voltage("sw")->real.back() == Catch::Approx(sw).margin(0.01));
    };
    measure(false, 5.0);
    measure(true, 0.0);
}

TEST_CASE("A live potentiometer starts and stays at its own position", "[phase8]") {
    // ngspice adds a "dc" value to the external one: 30 % would read as 60 %.
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
    auto& pot = c.add<Potentiometer>("RV1", 10e3, 30.0);
    auto& g = c.add<Ground>();
    c.connect(v.pin("-"), g.pin(0));
    c.connect(pot.pin(0), g.pin(0));
    c.connect(pot.pin(2), v.pin("+"));
    c.setNetLabel(pot.pin(1), "w");
    pot.setLiveSource("vlive_rv1");
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(c, TranAnalysis::fromSamples(1e-3, 20), d, "pot");
    McuCoSim cosim(50e-6);
    cosim.setExternalValues([&](const std::string&) -> std::optional<double> { return pot.liveValue(); });
    const auto r = NgspiceEngine::instance().run(nl, {}, &cosim);
    REQUIRE(r.ok());
    CHECK(r.voltage("w")->real.front() == Catch::Approx(1.5).margin(0.01));
    CHECK(r.voltage("w")->real.back() == Catch::Approx(1.5).margin(0.01));
}

TEST_CASE("A joystick sets the angle of a servo through the program", "[phase8][joystick]") {
    // joystick-servos.hex: PC0/PC1 -> pulses of 1 to 2 ms on PB1/PB2.
    // The pulse must follow the ADC much finer than the 50 us sync step.
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
    auto& u = c.add<BoxPart>("U1", atmega328pDefinition());
    auto& j = c.add<Joystick>("JS1");
    auto& mx = c.add<GenericPart>(*GenericPart::spec("servo"), "M1");
    auto& my = c.add<GenericPart>(*GenericPart::spec("servo"), "M2");
    auto& g = c.add<Ground>();
    c.connect(v.pin("-"), g.pin(0));
    c.connect(v.pin("+"), u.pin("VCC"));
    c.connect(u.pin("GND"), g.pin(0));
    c.connect(v.pin("+"), j.pin("+5V"));
    c.connect(j.pin("GND"), g.pin(0));
    for (auto* m : {&mx, &my}) {
        c.connect(v.pin("+"), m->pin("V+"));
        c.connect(m->pin("GND"), g.pin(0));
    }
    c.connect(j.pin("VRx"), u.pin("PC0"));
    c.connect(j.pin("VRy"), u.pin("PC1"));
    c.connect(j.pin("SW"), u.pin("PD2"));
    c.connect(u.pin("PB1"), mx.pin("SIG"));
    c.connect(u.pin("PB2"), my.pin("SIG"));
    c.setNetLabel(u.pin("PB1"), "sx");
    c.setNetLabel(u.pin("PB2"), "sy");
    const auto [x, y, pressed] = GENERATE(std::tuple{0.0, 100.0, false}, std::tuple{33.0, 71.0, false}, std::tuple{10.0, 90.0, true});
    CAPTURE(x, y, pressed);
    REQUIRE(j.setParameter("x", x));
    REQUIRE(j.setParameter("y", y));
    REQUIRE(j.setParameter("state", pressed ? 1.0 : 0.0));
    Diagnostics d;
    markOpenPins(c, c.resolveNets(d));
    TranAnalysis tran = TranAnalysis::fromSamples(1.2, 2000);
    tran.maxStep = 1e-3;
    Netlist nl = NetlistGenerator::generate(c, tran, d, "joystick");
    McuCoSim cosim(50e-6);
    auto sim = std::make_unique<mcu::AvrBackend>();
    std::string err;
    REQUIRE(sim->load(std::string(kExamples) + "joystick-servos.hex", err));
    cosim.addChip(u, nodesOf(nl, u), std::move(sim));
    const auto r = NgspiceEngine::instance().run(nl, {}, &cosim);
    REQUIRE(r.ok());
    const auto check = [&](const char* net, const char* angle, double percent) {
        const auto e = edgesOf(r, net);
        REQUIRE(e.size() > 8);
        const double width = e[e.size() - 1] - e[e.size() - 2] < 5e-3 ? e[e.size() - 1] - e[e.size() - 2] : e[e.size() - 2] - e[e.size() - 3];
        CHECK(width == Catch::Approx(1e-3 + percent * 1e-5).margin(8e-6));
        // Mean of the last 0.2 s and how much it shakes.
        const SimVector* t = r.find("time");
        const SimVector* a = r.voltage(angle);
        REQUIRE(a);
        double sum = 0, lo = 1e9, hi = -1e9;
        int n = 0;
        for (size_t i = 0; i < a->real.size(); ++i) {
            if (t->real[i] < 1.0) continue;
            sum += a->real[i];
            lo = std::min(lo, a->real[i]);
            hi = std::max(hi, a->real[i]);
            ++n;
        }
        UNSCOPED_INFO(angle << " mean " << sum / n << " from " << lo << " to " << hi << " width " << width);
        CHECK(sum / n == Catch::Approx(1.8 * percent).margin(3.0));
        CHECK(hi - lo < 3.0);
    };
    check("sx", "xm1.ang", pressed ? 50.0 : x);
    check("sy", "xm2.ang", pressed ? 50.0 : y);
}

TEST_CASE("Every chip of the batch is drawn from its datasheet pin map", "[phase8][chips]") {
    for (const auto& chip : supportedChips()) {
        INFO(chip.id);
        const BoxDefinition d = chipDefinition(chip.id);
        CHECK(isPackageLayout(d));
        if (!chip.esp) CHECK(isDipLayout(d) == (chip.package.rfind("PDIP", 0) == 0));
        // Numbers 1..N, each once; N matches the package name.
        std::set<int> numbers;
        for (const auto& p : d.pins) numbers.insert(p.number);
        CHECK(numbers.size() == d.pins.size());
        CHECK(*numbers.begin() == 1);
        CHECK(*numbers.rbegin() == int(d.pins.size()));
        CHECK(chip.package.find(std::to_string(d.pins.size())) != std::string::npos);
        // Every I/O pin is on the package exactly once; ADC pins are I/O pins.
        // (with the internal oscillator, the ones that a crystal takes)
        BoxDefinition bare = d;
        if (const AvrClockChip* clocks = avrClockChip(chip.id)) setLowFuse(bare, clocks->factoryFuse);
        for (const auto& io : chip.io)
            CHECK(std::count_if(bare.pins.begin(), bare.pins.end(), [&](const BoxPinDef& p) { return p.target == io; }) == 1);
        for (const auto& [pin, ch] : chip.adc) {
            CHECK(std::find(chip.io.begin(), chip.io.end(), pin) != chip.io.end());
            CHECK(ch >= 0);
            CHECK(ch <= (chip.esp ? 39 : 15));
        }
        // No warning on the bare chip (PCB is always a note).
        for (const auto& c : checkBox(d))
            CHECK((c.ok || c.code == BoxCheck::FootprintMissing));
        // No two pins on one point of the symbol.
        auto pts = boxShape(d).pins;
        std::sort(pts.begin(), pts.end());
        CHECK(std::adjacent_find(pts.begin(), pts.end()) == pts.end());
    }
    // A few pins checked one by one against the datasheets.
    auto pinOf = [](const std::string& chip, int number) {
        for (const auto& p : chipDefinition(chip).pins)
            if (p.number == number) return p.target;
        return std::string();
    };
    CHECK(pinOf("attiny85", 8) == "VCC");
    CHECK(pinOf("attiny85", 5) == "PB0");
    CHECK(pinOf("attiny84", 13) == "PA0");
    CHECK(pinOf("attiny2313", 12) == "PB0");
    CHECK(pinOf("atmega32", 40) == "PA0");
    CHECK(pinOf("atmega32", 13) == "XTAL1");
    CHECK(pinOf("atmega2560", 26) == "PB7");
    CHECK(pinOf("atmega2560", 97) == "PF0");
    CHECK(pinOf("atmega2560", 100) == "AVCC");
    CHECK(pinOf("atmega8", 22) == "GND");
    CHECK(pinOf("esp32", 2) == "VCC");
    CHECK(pinOf("esp32", 24) == "GPIO2");
    CHECK(pinOf("esp32", 35) == "GPIO1");
    CHECK(pinOf("stm32f103c8", 2) == "PC13");
    CHECK(pinOf("stm32f103c8", 10) == "PA0");
    CHECK(pinOf("stm32f103c8", 30) == "PA9");
    CHECK(pinOf("stm32f103c8", 46) == "PB9");
}

TEST_CASE("Every chip of the batch blinks an LED in the circuit", "[phase8][chips]") {
    for (const auto& chip : supportedChips()) {
        if (chip.ownClock) continue; // tests/test_esp32.cpp, tests/test_stm32.cpp
        INFO(chip.id);
        Circuit circuit;
        auto& v = circuit.add<VoltageSource>("V1", DcWave{5.0});
        auto& u = circuit.add<BoxPart>("U1", chipDefinition(chip.id));
        auto& r = circuit.add<Resistor>("R1", 220.0);
        auto& led = circuit.add<Diode>("D1", Diode::Style::Led);
        auto& g = circuit.add<Ground>();
        circuit.connect(v.pin("-"), g.pin(0));
        const auto& pins = u.definition().pins;
        for (size_t i = 0; i < pins.size(); ++i) {
            if (pins[i].target == "VCC" || pins[i].target == "AVCC") circuit.connect(v.pin("+"), u.pin(int(i)));
            if (pins[i].target == "GND") circuit.connect(g.pin(0), u.pin(int(i)));
            if (pins[i].target == chip.examplePin) circuit.connect(u.pin(int(i)), r.pin("1"));
        }
        circuit.connect(r.pin("2"), led.pin("A"));
        circuit.connect(led.pin("K"), g.pin(0));
        circuit.setNetLabel(r.pin("2"), "led");

        Diagnostics diag, netDiag;
        TranAnalysis tran = TranAnalysis::fromSamples(1.2, 1200);
        tran.maxStep = 20 * u.definition().syncStep;
        markOpenPins(circuit, circuit.resolveNets(netDiag));
        Netlist nl = NetlistGenerator::generate(circuit, tran, diag, "chip");
        McuCoSim cosim(u.definition().syncStep);
        auto sim = std::make_unique<mcu::AvrBackend>(uint32_t(u.definition().clock), chip.id);
        std::string error;
        REQUIRE(sim->load(exampleHex(chip.id), error));
        cosim.addChip(u, nodesOf(nl, u), std::move(sim));
        const SimulationResult res = NgspiceEngine::instance().run(nl, {}, &cosim);
        REQUIRE(res.ok());
        const auto edges = ledEdges(res);
        REQUIRE(edges.size() >= 2);
        // The example toggles every 500 ms (8 MHz ATtiny, 16 MHz ATmega).
        CHECK(edges[1] - edges[0] == Catch::Approx(0.5).margin(0.02));
    }
}

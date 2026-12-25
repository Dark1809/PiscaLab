// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


// Phase 3 acceptance: the four cases of telas/Imagem 2 (9 V, R1 = 1 kOhm and
// R2 = 2 kOhm in series; voltmeter 10 MOhm, ammeter 0.05 Ohm), plus the fuse
// and the oscilloscope measurements.

#include "simc/core/Meters.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"
#include "simc/instruments/InstrumentEngine.h"
#include "simc/instruments/Multimeter.h"
#include "simc/instruments/Scope.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Semiconductors.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace simc;
using namespace simc::instruments;
using Catch::Approx;

namespace {

// Nodes: "top" (V1 +), "mid" (R1-R2), "bot" (R2 bottom), ground.
// `wire` connects the meters for each case.
CircuitBuilder seriesCircuit(std::function<void(Circuit&, const Component& v1, const Component& r1,
                                                const Component& r2, const Component& gnd)> wire,
                             bool r2ToGround) {
    return [wire, r2ToGround] {
        auto c = std::make_unique<Circuit>();
        auto& v1 = c->add<VoltageSource>("V1", DcWave{9.0});
        auto& r1 = c->add<Resistor>("R1", 1e3);
        auto& r2 = c->add<Resistor>("R2", 2e3);
        auto& gnd = c->add<Ground>("GND");
        c->connect(v1.pin(1), gnd.pin(0));
        c->connect(v1.pin(0), r1.pin(0));
        c->connect(r1.pin(1), r2.pin(0));
        if (r2ToGround) c->connect(r2.pin(1), gnd.pin(0));
        wire(*c, v1, r1, r2, gnd);
        return c;
    };
}

const MeterReading& reading(const SimulationResult& r, const std::string& ref) {
    const MeterReading* m = r.meter(ref);
    REQUIRE(m);
    return *m;
}

} // namespace

TEST_CASE("Imagem 2, case 1: correct wiring reads 3 mA and 6 V", "[instruments][acceptance]") {
    auto build = seriesCircuit(
        [](Circuit& c, const Component&, const Component& r1, const Component& r2, const Component& gnd) {
            auto& am = c.add<Ammeter>("AM1");
            auto& vm = c.add<Voltmeter>("VM1");
            c.connect(am.pin(0), r2.pin(1)); // in series, + towards R2
            c.connect(am.pin(1), gnd.pin(0));
            c.connect(vm.pin(0), r1.pin(1)); // across R2
            c.connect(vm.pin(1), r2.pin(1));
        },
        false);
    const SimulationResult r = InstrumentEngine::run(build, OpAnalysis{});
    REQUIRE(r.ok());
    const MeterReading a = reading(r, "AM1");
    const MeterReading v = reading(r, "VM1");
    CHECK(a.status == MeterStatus::Ok);
    CHECK(v.status == MeterStatus::Ok);
    CHECK(*a.value == Approx(3e-3).epsilon(0.002));
    CHECK(*v.value == Approx(6.0).epsilon(0.002));
}

TEST_CASE("Imagem 2, case 2: ammeter in parallel shorts R2 and warns", "[instruments][acceptance]") {
    auto build = seriesCircuit(
        [](Circuit& c, const Component&, const Component& r1, const Component& r2, const Component& gnd) {
            auto& am = c.add<Ammeter>("AM1");
            auto& vm = c.add<Voltmeter>("VM1");
            c.connect(am.pin(0), r1.pin(1));
            c.connect(am.pin(1), gnd.pin(0));
            c.connect(vm.pin(0), r2.pin(0));
            c.connect(vm.pin(1), r2.pin(1));
        },
        true);
    const SimulationResult r = InstrumentEngine::run(build, OpAnalysis{});
    REQUIRE(r.ok());
    const MeterReading a = reading(r, "AM1");
    CHECK(a.status == MeterStatus::Warning);
    CHECK(a.issue == MeterIssue::AmmeterInParallel);
    REQUIRE(a.others == std::vector<std::string>{"R2"});
    CHECK(*a.value == Approx(9e-3).epsilon(0.002));    // 9 V / 1 kOhm: R2 shorted
    REQUIRE(a.original);
    CHECK(*a.original == Approx(3e-3).epsilon(0.002)); // what R2 carried before
    CHECK(std::abs(*reading(r, "VM1").value) < 1e-3);  // V(R2) = 0,00 V
}

TEST_CASE("Imagem 2, case 3: voltmeter in series reads the source and blocks the current", "[instruments][acceptance]") {
    auto build = seriesCircuit(
        [](Circuit& c, const Component&, const Component&, const Component& r2, const Component& gnd) {
            auto& vm = c.add<Voltmeter>("VM1");
            c.connect(vm.pin(0), r2.pin(1));
            c.connect(vm.pin(1), gnd.pin(0));
        },
        false);
    const SimulationResult r = InstrumentEngine::run(build, OpAnalysis{});
    REQUIRE(r.ok());
    const MeterReading v = reading(r, "VM1");
    CHECK(v.status == MeterStatus::Error);
    CHECK(v.issue == MeterIssue::VoltmeterInSeries);
    CHECK(*v.value == Approx(9.0).epsilon(0.001));
    REQUIRE(v.circuitCurrent);
    CHECK(*v.circuitCurrent == Approx(0.9e-6).epsilon(0.002)); // I ≈ 0,9 µA
    CHECK(v.others == std::vector<std::string>{"R1", "R2"});
}

TEST_CASE("Imagem 2, case 4: reversed polarity reads -6 V, information only", "[instruments][acceptance]") {
    auto build = seriesCircuit(
        [](Circuit& c, const Component&, const Component& r1, const Component& r2, const Component&) {
            auto& vm = c.add<Voltmeter>("VM1");
            c.connect(vm.pin(0), r2.pin(1)); // + below
            c.connect(vm.pin(1), r1.pin(1));
        },
        true);
    const SimulationResult r = InstrumentEngine::run(build, OpAnalysis{});
    REQUIRE(r.ok());
    const MeterReading v = reading(r, "VM1");
    CHECK(v.status == MeterStatus::Info);
    CHECK(v.issue == MeterIssue::ReversedPolarity);
    CHECK(*v.value == Approx(-6.0).epsilon(0.002));
}

TEST_CASE("ammeter straight across the source blows its 500 mA fuse and reads OL", "[instruments]") {
    auto build = seriesCircuit(
        [](Circuit& c, const Component& v1, const Component& r1, const Component& r2, const Component& gnd) {
            auto& am = c.add<Ammeter>("AM1");
            auto& vm = c.add<Voltmeter>("VM1");
            c.connect(am.pin(0), v1.pin(0));
            c.connect(am.pin(1), gnd.pin(0));
            c.connect(vm.pin(0), r1.pin(1));
            c.connect(vm.pin(1), r2.pin(1));
        },
        true);
    const SimulationResult r = InstrumentEngine::run(build, OpAnalysis{});
    REQUIRE(r.ok());
    const MeterReading a = reading(r, "AM1");
    CHECK(a.status == MeterStatus::Error);
    CHECK(a.issue == MeterIssue::AmmeterOnSource);
    CHECK(a.overload);
    CHECK_FALSE(a.value);
    // With the fuse open the rest of the circuit works normally again.
    CHECK(*reading(r, "VM1").value == Approx(6.0).epsilon(0.002));
}

TEST_CASE("oscilloscope measurements of a square wave", "[instruments]") {
    std::vector<double> t, y;
    const double f = 20.0;
    for (int i = 0; i <= 10000; ++i) {
        const double tt = i * 1e-5; // 100 ms, 2 periods
        t.push_back(tt);
        y.push_back(std::fmod(tt * f, 1.0) < 0.5 ? 0.0 : 5.0);
    }
    const Measurements m = measure(t, y);
    CHECK(m.max == 5.0);
    CHECK(m.min == 0.0);
    CHECK(m.average == Approx(2.5).epsilon(0.01));
    REQUIRE(m.frequency);
    CHECK(*m.frequency == Approx(20.0).epsilon(0.01));
}

// --- Multimeter panel (telas/Imagem 1) ---

TEST_CASE("multimeter display: auto range, decimals, OL and manual ranges", "[instruments][dmm]") {
    auto d = dmmFormat(DmmMode::VoltsDc, 3.3);
    CHECK(d.state == DmmState::Reading);
    CHECK(d.digits == "3,30"); // 20 V range, as in Imagem 1
    CHECK(d.unit == "V");
    CHECK(dmmFormat(DmmMode::VoltsDc, 0.0123).digits == "12,3");
    CHECK(dmmFormat(DmmMode::VoltsDc, 0.0123).unit == "mV");
    CHECK(dmmFormat(DmmMode::VoltsDc, 1.5).digits == "1,500");
    CHECK(dmmFormat(DmmMode::VoltsDc, -6.0).digits == "-6,00");
    CHECK(dmmFormat(DmmMode::VoltsDc, 1500.0).digits == "OL");
    CHECK(dmmFormat(DmmMode::AmpsDc, 3e-3).digits == "3,00");
    CHECK(dmmFormat(DmmMode::AmpsDc, 3e-3).unit == "mA");
    CHECK(dmmFormat(DmmMode::Ohms, 4700.0).digits == "4,70");
    CHECK(dmmFormat(DmmMode::Ohms, 4700.0).unit == "k\xCE\xA9");
    CHECK(dmmFormat(DmmMode::Ohms, 1.5e6).unit == "M\xCE\xA9");
    CHECK(dmmFormat(DmmMode::Ohms, INFINITY).digits == "OL");
    // Manual range 2 V: 3,3 V does not fit.
    CHECK(dmmFormat(DmmMode::VoltsDc, 3.3, 2).state == DmmState::Overload);
    CHECK(dmmFormat(DmmMode::VoltsDc, 3.3, 4).digits == "3,3"); // 200 V range
    CHECK(dmmFormat(DmmMode::VoltsDc, -0.0001, 3).digits == "0,00");
}

TEST_CASE("multimeter: DC reads the instant, AC the true RMS", "[instruments][dmm]") {
    std::vector<double> t, v;
    for (int k = 0; k <= 4000; ++k) {
        t.push_back(k * 1e-5);                                   // 40 ms = 2 periods of 50 Hz
        v.push_back(2.0 + 10.0 * std::sin(2 * M_PI * 50 * t.back()));
    }
    CHECK(acRms(t, v) == Approx(10.0 / std::sqrt(2.0)).epsilon(1e-3));
    CHECK(*valueAtTime(t, v, 0.005) == Approx(12.0).epsilon(1e-4)); // the peak, 5 ms in
    CHECK(*valueAtTime(t, v, 1.0) == Approx(v.back()));
    CHECK(acRms({0.0}, {3.0}) == 0.0);
}

TEST_CASE("ohmmeter measures with the sources off, like on the bench", "[instruments][dmm]") {
    // 9 V on R1 = 1 k in series with R2 = 2 k. Across R2 the meter sees
    // R2 // R1 (the source becomes a short): 666,7 Ω.
    auto c = seriesCircuit([](Circuit&, const Component&, const Component&, const Component&, const Component&) {},
                           true)();
    const Component* r2 = c->findByReference("R2");
    const auto v = ohmmeterTest(*c, r2->pin(0), r2->pin(1));
    REQUIRE(v);
    CHECK(ohmsFromTest(*v) == Approx(2000.0 / 3.0).epsilon(1e-3));
    CHECK(dmmFormat(DmmMode::Ohms, ohmsFromTest(*v)).digits == "0,667"); // 2 kΩ range
    CHECK(dmmFormat(DmmMode::Ohms, 150.0).digits == "150,0");
}

TEST_CASE("ohmmeter: open circuit shows OL; diode test forward and reversed", "[instruments][dmm]") {
    {
        Circuit c;
        auto& r = c.add<Resistor>("R1", 1e3);
        auto& g = c.add<Ground>("GND");
        c.connect(r.pin(1), g.pin(0));
        auto& r2 = c.add<Resistor>("R2", 1e3); // floating: nothing between its pins and R1
        (void)r2;
        const auto v = ohmmeterTest(c, r.pin(0), r2.pin(0));
        REQUIRE(v);
        CHECK(dmmFormat(DmmMode::Ohms, ohmsFromTest(*v)).digits == "OL");
    }
    auto diodeCircuit = [] {
        auto c = std::make_unique<Circuit>();
        c->adopt(ComponentFactory::create("diode", "D1"));
        return c;
    };
    {
        auto c = diodeCircuit();
        const Component* d = c->findByReference("D1");
        const auto v = ohmmeterTest(*c, d->pin(0), d->pin(1)); // red on the anode
        REQUIRE(v);
        CHECK(*v > 0.5);
        CHECK(*v < 0.9);
        CHECK(dmmFormat(DmmMode::Diode, *v).state == DmmState::Reading);
    }
    {
        auto c = diodeCircuit();
        const Component* d = c->findByReference("D1");
        const auto v = ohmmeterTest(*c, d->pin(1), d->pin(0)); // reversed
        REQUIRE(v);
        CHECK(dmmFormat(DmmMode::Diode, *v).digits == "OL");
    }
}

TEST_CASE("sources turn off for the ohmmeter, other parts do not", "[instruments][dmm]") {
    auto v = ComponentFactory::create("vac", "V1");
    CHECK(v->turnOffSources());
    auto* src = dynamic_cast<IndependentSource*>(v.get());
    REQUIRE(src);
    CHECK(src->dcValue() == 0.0);
    CHECK(src->acMagnitude() == 0.0);
    auto b = ComponentFactory::create("battery", "B1");
    CHECK(b->turnOffSources());
    CHECK(b->parameter("voltage").value_or(1) == 0.0);
    auto r = ComponentFactory::create("resistor", "R1");
    CHECK_FALSE(r->turnOffSources());
}

// --- Oscilloscope (telas/Imagem 1) ---

TEST_CASE("scope: 1-2-5 steps and auto scale", "[instruments][scope]") {
    CHECK(niceStep(0.8) == Approx(1.0));
    CHECK(niceStep(1.2) == Approx(2.0));
    CHECK(niceStep(3.0) == Approx(5.0));
    CHECK(niceStep(0.004) == Approx(0.005));
    CHECK(stepsBetween(1e-3, 1.0).size() == 10);
    // 0..5 V square wave: 1 V/div, centred (0 V 2,5 div below the centre).
    const auto cs = autoScale({0.0, 5.0, 0.0, 5.0}, false);
    CHECK(cs.perDiv == Approx(1.0));
    CHECK(cs.position == Approx(-2.5));
    // AC coupling removes the 2,5 V average.
    CHECK(autoScale({0.0, 5.0, 0.0, 5.0}, true).position == Approx(0.0));
    std::vector<double> t{0.0, 0.1};
    CHECK(autoTimePerDiv(t, std::nullopt) == Approx(0.01));
    CHECK(autoTimePerDiv(t, 0.002) == Approx(0.001)); // three periods of 500 Hz
}

TEST_CASE("scope trigger: single takes the first edge, auto the latest", "[instruments][scope]") {
    // 100 Hz square wave 0/5 V for 50 ms; rising edges at 0, 10, 20, 30, 40 ms.
    std::vector<double> t, v;
    for (int k = 0; k <= 5000; ++k) {
        t.push_back(k * 1e-5);
        v.push_back(std::fmod(t.back() + 1e-9, 0.01) < 0.005 && k > 0 ? 5.0 : 0.0);
    }
    const double span = 0.01; // 1 ms/div
    const auto single = triggerStart(t, v, 2.5, true, TriggerMode::Single, span);
    REQUIRE(single);
    CHECK(*single == Approx(0.0 - 0.001).margin(2e-5));
    const auto latest = triggerStart(t, v, 2.5, true, TriggerMode::Auto, span);
    REQUIRE(latest);
    CHECK(*latest == Approx(0.040 - 0.001).margin(2e-5));
    // Falling edge, single shot: 5 ms.
    CHECK(*triggerStart(t, v, 2.5, false, TriggerMode::Single, span) == Approx(0.005 - 0.001).margin(2e-5));
    // Level never crossed: single waits, auto shows the last screen.
    CHECK_FALSE(triggerStart(t, v, 9.0, true, TriggerMode::Single, span));
    CHECK(*triggerStart(t, v, 9.0, true, TriggerMode::Auto, span) == Approx(0.040));
}

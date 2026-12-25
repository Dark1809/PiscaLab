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
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace simc;

namespace {
// RC circuit of telas/Imagem 1 and 9: source -> R1 -> C1 -> ground.
struct Rc {
    Circuit c;
    VoltageSource* v1;
    Resistor* r1;
    Capacitor* c1;
    Rc() {
        v1 = &c.add<VoltageSource>("V1", PulseWave{0, 5, 0, 1e-9, 1e-9, 1, 2});
        r1 = &c.add<Resistor>("R1", 1e3);
        c1 = &c.add<Capacitor>("C1", 10e-6);
        auto& g = c.add<Ground>();
        c.connect(v1->pin("+"), r1->pin("1"));
        c.connect(r1->pin("2"), c1->pin("1"));
        c.connect(c1->pin("2"), g.pin(0));
        c.connect(v1->pin("-"), g.pin(0));
        c.setNetLabel(v1->pin("+"), "Vin");
        c.setNetLabel(c1->pin("1"), "Vout");
    }
};
} // namespace

TEST_CASE("RC netlist text", "[netlist]") {
    Rc rc;
    Diagnostics d;
    TranAnalysis tran;
    tran.step = 1e-5;
    tran.stop = 20e-3;
    Netlist nl = NetlistGenerator::generate(rc.c, tran, d, "rc");
    CHECK(d.items().empty());
    CHECK(nl.text() ==
          "* rc\n"
          "V1 vin 0 DC 0 PULSE(0 5 0 1e-09 1e-09 1 2)\n"
          "R1 vin vout 1000\n"
          "C1 vout 0 1e-05\n"
          ".tran 1e-05 0.02 0\n"
          ".end\n");
}

TEST_CASE("netlist follows the symbol-to-model pin mapping", "[netlist]") {
    Rc rc;
    rc.c1->setModelPinOrder({1, 0}); // model expects pin 2 first
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(rc.c, OpAnalysis{}, d);
    CHECK(nl.lines[3] == "C1 0 vout 1e-05");
}

TEST_CASE("analysis cards", "[netlist]") {
    Rc rc;
    Diagnostics d;
    AcAnalysis ac;
    ac.points = 10;
    ac.fStart = 1;
    ac.fStop = 1e5;
    CHECK(NetlistGenerator::analysisCard(rc.c, ac, d) == ".ac dec 10 1 100000");
    CHECK(NetlistGenerator::analysisCard(rc.c, DcSweepAnalysis{"V1", 0, 5, 0.5}, d) ==
          ".dc V1 0 5 0.5");
    TranAnalysis t{1e-6, 1e-3, 0, 1e-6, true};
    CHECK(NetlistGenerator::analysisCard(rc.c, t, d) == ".tran 1e-06 0.001 0 1e-06 uic");
    CHECK(d.items().empty());

    NetlistGenerator::analysisCard(rc.c, DcSweepAnalysis{"R1", 0, 1, 0.1}, d);
    CHECK(d.contains(DiagCode::UnknownSource));
}

TEST_CASE("sources emit AC and initial conditions", "[netlist]") {
    Circuit c;
    auto& v = c.add<VoltageSource>("1", SineWave{0, 1, 50});
    v.setAc(1);
    CHECK(v.spiceName() == "V1");
    CHECK(v.spiceLine({"a", "0"}) == "V1 a 0 DC 0 SIN(0 1 50 0 0 0) AC 1 0");
    auto& cap = c.add<Capacitor>("C2", 1e-6);
    cap.setInitialVoltage(2.5);
    CHECK(cap.spiceLine({"a", "b"}) == "C2 a b 1e-06 IC=2.5");
}

TEST_CASE("transient from total time and sample count", "[netlist]") {
    TranAnalysis t = TranAnalysis::fromSamples(100e-3, 10000);
    CHECK(t.step == Catch::Approx(10e-6));
    CHECK(t.maxStep == t.step);
    CHECK(t.samples() == 10000);
    Rc rc;
    Diagnostics d;
    CHECK(NetlistGenerator::analysisCard(rc.c, t, d) == ".tran 1e-05 0.1 0 1e-05");
}

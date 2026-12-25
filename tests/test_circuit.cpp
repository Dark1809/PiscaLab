// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Circuit.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"

#include <algorithm>

#include <catch2/catch_test_macros.hpp>

using namespace simc;

TEST_CASE("pins joined by wires share a net; ground is node 0", "[circuit]") {
    Circuit c;
    auto& v1 = c.add<VoltageSource>("V1", DcWave{5});
    auto& r1 = c.add<Resistor>("R1", 1e3);
    auto& gnd = c.add<Ground>();
    REQUIRE(c.connect(v1.pin("+"), r1.pin("1")));
    REQUIRE(c.connect(r1.pin("2"), gnd.pin(0)));
    REQUIRE(c.connect(v1.pin("-"), gnd.pin(0)));

    Diagnostics d;
    NetMap nets = c.resolveNets(d);
    CHECK(d.items().empty());
    CHECK(nets.netOf(r1.pin("2")) == "0");
    CHECK(nets.netOf(v1.pin("-")) == "0");
    CHECK(nets.netOf(v1.pin("+")) == nets.netOf(r1.pin("1")));
    CHECK(nets.netOf(v1.pin("+")) != "0");
    CHECK(nets.netNames().front() == "0");
}

TEST_CASE("net labels name nodes and join separate wires", "[circuit]") {
    Circuit c;
    auto& r1 = c.add<Resistor>("R1");
    auto& r2 = c.add<Resistor>("R2");
    auto& gnd = c.add<Ground>();
    c.connect(r1.pin("1"), gnd.pin(0));
    c.connect(r2.pin("1"), gnd.pin(0));
    c.setNetLabel(r1.pin("2"), "Vout");
    c.setNetLabel(r2.pin("2"), "Vout");

    Diagnostics d;
    NetMap nets = c.resolveNets(d);
    CHECK(nets.netOf(r1.pin("2")) == "vout");
    CHECK(nets.netOf(r2.pin("2")) == "vout");
    CHECK_FALSE(d.contains(DiagCode::UnconnectedPin));
}

TEST_CASE("a net with two names joins every point with either name", "[circuit]") {
    // Ground symbol and "0V" on one wire: the other "0V" is ground too.
    Circuit c;
    auto& r1 = c.add<Resistor>("R1");
    auto& r2 = c.add<Resistor>("R2");
    auto& r3 = c.add<Resistor>("R3");
    auto& gnd = c.add<Ground>();
    c.setNetLabel(gnd.pin(0), "0V");
    c.setNetLabel(r1.pin("1"), "0V");
    c.setNetLabel(r2.pin("1"), "0V");
    // "A" and "B" on the same pin, a "C" of another net.
    c.addNetLabel(r1.pin("2"), "A");
    c.addNetLabel(r1.pin("2"), "B");
    c.setNetLabel(r2.pin("2"), "A");
    c.setNetLabel(r3.pin("1"), "B");
    c.setNetLabel(r3.pin("2"), "C");

    Diagnostics d;
    const NetMap nets = c.resolveNets(d);
    CHECK(nets.netOf(r1.pin("1")) == "0");
    CHECK(nets.netOf(r2.pin("1")) == "0");
    CHECK(nets.netOf(r1.pin("2")) == nets.netOf(r2.pin("2")));
    CHECK(nets.netOf(r1.pin("2")) == nets.netOf(r3.pin("1")));
    CHECK(nets.netOf(r3.pin("2")) == "c");
    CHECK_FALSE(d.contains(DiagCode::NoGround));
    const auto told = std::count_if(d.items().begin(), d.items().end(),
                                    [](const Diagnostic& i) { return i.code == DiagCode::ConflictingLabels; });
    CHECK(told == 2); // GND and 0V, A and B: once each
}

TEST_CASE("problems are warnings, never errors", "[circuit]") {
    Circuit c;
    auto& r1 = c.add<Resistor>("R1");
    c.add<Resistor>("R1"); // duplicate reference
    auto& r3 = c.add<Resistor>("R3");
    c.connect(r1.pin("2"), r3.pin("1"));

    Diagnostics d;
    c.resolveNets(d);
    CHECK(d.contains(DiagCode::NoGround));
    CHECK(d.contains(DiagCode::UnconnectedPin));
    CHECK(d.contains(DiagCode::DuplicateReference));
    CHECK_FALSE(d.hasErrors());
}

TEST_CASE("a GND label counts as ground", "[circuit]") {
    Circuit c;
    auto& r1 = c.add<Resistor>("R1");
    c.setNetLabel(r1.pin("1"), "GND");
    Diagnostics d;
    NetMap nets = c.resolveNets(d);
    CHECK(nets.netOf(r1.pin("1")) == "0");
    CHECK_FALSE(d.contains(DiagCode::NoGround));
}

TEST_CASE("removing a component drops its connections", "[circuit]") {
    Circuit c;
    auto& r1 = c.add<Resistor>("R1");
    auto& r2 = c.add<Resistor>("R2");
    c.connect(r1.pin("2"), r2.pin("1"));
    const auto id = r2.id();
    REQUIRE(c.remove(id));
    CHECK(c.connections().empty());
    CHECK(c.find(id) == nullptr);
}

TEST_CASE("model pin order must be a permutation", "[circuit]") {
    Resistor r("R1");
    CHECK(r.setModelPinOrder({1, 0}));
    CHECK(r.modelPinOrder() == std::vector<int>{1, 0});
    CHECK_FALSE(r.setModelPinOrder({0, 0}));
    CHECK_FALSE(r.setModelPinOrder({0}));
    CHECK(r.modelPinOrder() == std::vector<int>{1, 0});
}

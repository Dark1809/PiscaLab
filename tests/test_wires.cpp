// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Chips that talk to each other over the wires of the circuit.
#include "simc/core/BoxPart.h"
#include "simc/core/Circuit.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/sim/McuCoSim.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdlib>
#include <filesystem>

using namespace simc;

namespace {
const std::string kData = SIMC_SOURCE_DIR "/tests/data/";

// Two ATmega328P on one supply.
struct Pair {
    Circuit c;
    BoxPart *a, *b;
    Component *v, *gnd;
    McuCoSim sim{50e-6};
    std::vector<Component*> resistors;
    Pair() {
        gnd = &c.add<Ground>();
        v = &c.add<VoltageSource>("V1", DcWave{5.0});
        c.connect(v->pin("-"), gnd->pin(0));
        a = &c.add<BoxPart>("U1", atmega328pDefinition());
        b = &c.add<BoxPart>("U2", atmega328pDefinition());
        for (BoxPart* u : {a, b})
            for (int i = 0; i < u->pinCount(); ++i) {
                const std::string t = u->definition().pins[size_t(i)].target;
                if (t == "GND") c.connect(u->pin(i), gnd->pin(0));
                if (t == "VCC" || t == "AVCC" || t == "RESET") c.connect(u->pin(i), v->pin("+"));
            }
    }
    static PinRef pin(BoxPart* u, const std::string& target) {
        for (int i = 0; i < u->pinCount(); ++i)
            if (u->definition().pins[size_t(i)].target == target) return u->pin(i);
        FAIL(target);
        return u->pin(0);
    }
    std::map<std::string, std::string> serial;
    void run(double time, const std::string& programA, const std::string& programB) {
        Diagnostics d;
        markOpenPins(c, c.resolveNets(d));
        TranAnalysis tran = TranAnalysis::fromSamples(time, 1000);
        tran.maxStep = 50e-6;
        const Netlist nl = NetlistGenerator::generate(c, tran, d, "wires");
        for (BoxPart* u : {a, b}) {
            std::vector<std::string> nodes;
            for (int i = 0; i < u->pinCount(); ++i) nodes.push_back(nl.nets.netOf(u->pin(i)));
            std::string error;
            auto backend = mcu::createBackend("atmega328p", 16e6, (std::filesystem::path(kData) / (u == a ? programA : programB)).string(), error);
            INFO(error);
            REQUIRE(backend);
            sim.addChip(*u, nodes, std::move(backend));
        }
        for (Component* r : resistors) sim.addResistor(nl.nets.netOf(r->pin(0)), nl.nets.netOf(r->pin(1)), 1e3);
        auto r = NgspiceEngine::instance().run(nl, {}, &sim);
        REQUIRE(r.ok());
        serial = r.serial;
    }
    // What a program left in its EEPROM, -1 when nothing.
    int left(const char* chip, int address) {
        const ChipMemory m = sim.memories().at(chip);
        return m.empty() ? -1 : m.blocks.at(0)[size_t(address)];
    }
};
} // namespace

TEST_CASE("Two AVR talk over TX and RX, from 9600 to 2 Mbaud", "[wires][circuit]") {
    const std::string speed = GENERATE("207", "16", "0");
    INFO(speed);
    Pair p;
    p.c.connect(Pair::pin(p.a, "PD1"), Pair::pin(p.b, "PD0"));
    p.c.connect(Pair::pin(p.b, "PD1"), Pair::pin(p.a, "PD0"));
    p.run(speed == "207" ? 0.16 : 0.03, "conversa-serial-" + speed + "-1.hex", "conversa-serial-" + speed + "-2.hex");
    CHECK(p.left("U1", 0) == 64);
    CHECK(p.left("U1", 1) == 0); // no frame errors
}

TEST_CASE("Two AVR with different speeds do not understand each other", "[wires][circuit]") {
    Pair p;
    p.c.connect(Pair::pin(p.a, "PD1"), Pair::pin(p.b, "PD0"));
    p.c.connect(Pair::pin(p.b, "PD1"), Pair::pin(p.a, "PD0"));
    p.run(0.05, "conversa-serial-16-1.hex", "conversa-serial-207-2.hex");
    CHECK(p.left("U1", 0) != 64);
}

TEST_CASE("The receiver of an AVR: nine bits, parity, lost bytes and a broken frame", "[wires][circuit]") {
    Pair p;
    p.c.connect(Pair::pin(p.a, "PD1"), Pair::pin(p.a, "PD0"));
    p.run(0.06, "laco-serial.hex", "conversa-serial-16-2.hex");
    CHECK(p.left("U1", 0) == 0);
    CHECK(p.left("U1", 1) == 1);
    CHECK(p.left("U1", 2) == 0xA5);
    CHECK(p.left("U1", 3) == 1);
    CHECK(p.left("U1", 4) == 2);
    CHECK(p.left("U1", 5) == 0x08); // DOR
    CHECK(p.left("U1", 6) == 0x10); // FE
    CHECK(p.left("U1", 7) == 0);
}

TEST_CASE("Two AVR talk through a resistor on each wire", "[wires][circuit]") {
    Pair p;
    auto& r1 = p.c.add<Resistor>("R1", 1e3);
    auto& r2 = p.c.add<Resistor>("R2", 1e3);
    p.c.connect(Pair::pin(p.a, "PD1"), r1.pin(0));
    p.c.connect(r1.pin(1), Pair::pin(p.b, "PD0"));
    p.c.connect(Pair::pin(p.b, "PD1"), r2.pin(0));
    p.c.connect(r2.pin(1), Pair::pin(p.a, "PD0"));
    p.resistors = {&r1, &r2};
    p.run(0.03, "conversa-serial-16-1.hex", "conversa-serial-16-2.hex");
    CHECK(p.left("U1", 0) == 64);
    CHECK(p.left("U1", 1) == 0);
}

namespace {
void joinI2c(Pair& p) {
    p.c.connect(Pair::pin(p.a, "PC4"), Pair::pin(p.b, "PC4"));
    p.c.connect(Pair::pin(p.a, "PC5"), Pair::pin(p.b, "PC5"));
}
} // namespace

TEST_CASE("I2C between two AVR: write, read back, and a slave that takes its time", "[wires][circuit]") {
    Pair p;
    joinI2c(p);
    p.run(0.08, "conversa-i2c-1.hex", "conversa-i2c-2.hex");
    const int expected[] = {0x08, 0x20, 0x18, 0x28, 0x10, 0x40, 0x58, 16};
    for (int i = 0; i < 8; ++i) {
        INFO(i);
        CHECK(p.left("U1", i) == expected[i]);
    }
    CHECK(p.left("U2", 0) == 2);
}

TEST_CASE("I2C between two AVR needs the pull-up resistors", "[wires][circuit]") {
    const bool resistors = GENERATE(false, true);
    Pair p;
    joinI2c(p);
    if (resistors)
        for (const char* pin : {"PC4", "PC5"}) {
            auto& r = p.c.add<Resistor>(std::string("R") + pin, 4.7e3);
            p.c.connect(r.pin(0), Pair::pin(p.a, pin));
            p.c.connect(r.pin(1), p.v->pin("+"));
        }
    p.run(0.08, "conversa-i2c-solto-1.hex", "conversa-i2c-solto-2.hex");
    CHECK(p.left("U1", 2) == (resistors ? 0x18 : 0x20));
    if (resistors) CHECK(p.left("U1", 7) == 16);
}

// To try programs made with somebody's library: SIMC_WIRES_A=one.hex
// SIMC_WIRES_B=two.hex build/bin/test_wires "[outside]" prints what they write.
TEST_CASE("Outside programs on two chips with every bus joined", "[.][outside]") {
    const char *one = std::getenv("SIMC_WIRES_A"), *two = std::getenv("SIMC_WIRES_B");
    if (!one || !two) SKIP("SIMC_WIRES_A e SIMC_WIRES_B dizem os programas");
    Pair p;
    joinI2c(p);
    for (const char* pin : {"PB2", "PB3", "PB4", "PB5"}) p.c.connect(Pair::pin(p.a, pin), Pair::pin(p.b, pin));
    p.run(0.5, one, two);
    WARN(p.serial.at("U1") << "\n---\n" << p.serial.at("U2"));
}

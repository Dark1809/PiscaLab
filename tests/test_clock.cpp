// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Where the clock of an AVR comes from: the CKSEL fuses of the datasheets, the
// crystal of the circuit, and the program that divides it.
#include "simc/core/AvrClock.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Netlist.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/Firmware.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace simc;
using Catch::Approx;
using Source = AvrClockSource;

namespace {

const std::string kFuses = SIMC_SOURCE_DIR "/tests/data/fuses.elf";
const std::string kDivider = SIMC_SOURCE_DIR "/data/biblioteca-basica/atmega328p/exemplos/divide-clock.hex";

std::string targetOf(const BoxDefinition& d, int number) {
    for (const auto& p : d.pins)
        if (p.number == number) return p.name == p.target ? p.target : p.name + "=" + p.target;
    return {};
}

// A chip with its supply, and what each test wires to it.
struct Bench {
    Circuit c;
    BoxPart* chip = nullptr;
    Component* ground = nullptr;
    Diagnostics diag;
    std::map<std::string, ChipClock> clocks;

    explicit Bench(const std::string& id, int fuse, const std::string& program = {}) {
        BoxDefinition d = chipDefinition(id);
        d.program = program;
        setLowFuse(d, fuse);
        chip = &c.add<BoxPart>("U1", d);
        ground = &c.adopt(ComponentFactory::create("ground", "GND"));
        auto& supply = c.adopt(ComponentFactory::create("vterm", "VT1"));
        c.connect(pin("GND"), ground->pin(0));
        c.connect(pin("VCC"), supply.pin(0));
    }
    PinRef pin(const std::string& target) const {
        for (size_t i = 0; i < chip->definition().pins.size(); ++i)
            if (chip->definition().pins[i].target == target) return chip->pin(int(i));
        FAIL("no pin " << target);
        return {};
    }
    Component& add(const std::string& kind, const std::string& ref, const std::string& key, double value) {
        Component& part = c.adopt(ComponentFactory::create(kind, ref));
        REQUIRE(part.setParameter(key, value));
        return part;
    }
    void crystal(double hz, double farads = 22e-12) {
        auto& y = add("crystal", "Y1", "frequency", hz);
        c.connect(y.pin(1), pin("XTAL1")); // either way round
        c.connect(y.pin(0), pin("XTAL2"));
        if (farads <= 0) return;
        for (int i : {0, 1}) {
            auto& k = add("capacitor", "C" + std::to_string(i + 1), "value", farads);
            c.connect(k.pin(0), y.pin(i));
            c.connect(k.pin(1), ground->pin(0));
        }
    }
    ChipClock clock() {
        Diagnostics ignored;
        diag.clear();
        clocks = prepareClocks(c, c.resolveNets(ignored), diag, [](const BoxDefinition& d) { return mcu::programLowFuse(d.program); });
        return clocks.at("U1");
    }
    // Rising edges of a pin of the chip, in seconds.
    std::vector<double> edges(const std::string& target, double stop) {
        const ChipClock clock = this->clock();
        REQUIRE(clock.runs);
        c.setNetLabel(pin(target), "out");
        Diagnostics d;
        markOpenPins(c, c.resolveNets(d), {"out"});
        TranAnalysis tran = TranAnalysis::fromSamples(stop, 2000);
        tran.maxStep = 1e-3;
        const Netlist nl = NetlistGenerator::generate(c, tran, d, "clock");
        std::vector<std::string> nodes;
        for (int i = 0; i < chip->pinCount(); ++i) nodes.push_back(nl.nets.netOf(chip->pin(i)));
        std::string error;
        auto backend = mcu::createBackend(chip->definition().chip, clock.oscillator, chip->definition().program, error, nullptr, clock.divideBy8);
        INFO(error);
        REQUIRE(backend);
        McuCoSim sim(chip->definition().syncStep);
        sim.addChip(*chip, nodes, std::move(backend));
        const SimulationResult r = NgspiceEngine::instance().run(nl, {}, &sim);
        REQUIRE(r.ok());
        const auto &t = r.find("time")->real, &v = r.voltage("out")->real;
        std::vector<double> out;
        for (size_t i = 1; i < t.size(); ++i)
            if (v[i - 1] < 2.5 && v[i] >= 2.5) out.push_back(t[i]);
        return out;
    }
};

} // namespace

TEST_CASE("clock sources of each chip, as in the datasheets", "[clock]") {
    const auto is = [](const char* chip, int fuse, Source source, double hz) {
        INFO(chip << " " << fuse);
        const AvrClockOption o = avrClockOption(chip, fuse);
        CHECK(o.source == source);
        CHECK(o.low == hz);
    };
    // From the factory: 1 MHz in all of them, except for the bits of start-up.
    for (const char* id : {"atmega88p", "atmega168p", "atmega328", "atmega328p", "atmega644p", "atmega1284p", "atmega2560", "attiny85", "attiny84", "attiny2313"}) {
        const int fuse = avrClockChip(id)->factoryFuse;
        is(id, fuse, Source::Internal, 8e6);
        CHECK(avrDividesBy8(id, fuse));
        CHECK_FALSE(avrDividesBy8(id, fuse | 0x80));
    }
    for (const char* id : {"atmega8", "atmega16", "atmega32"}) {
        is(id, avrClockChip(id)->factoryFuse, Source::Internal, 1e6);
        CHECK_FALSE(avrDividesBy8(id, 0x01));
        is(id, 0xE4, Source::Internal, 8e6);
        is(id, 0xE9, Source::LowCrystal, 30e3);
        is(id, 0xE6, Source::ExternalRc, 0);
        is(id, 0xFE, Source::Crystal, 3e6);
    }
    is("atmega328p", 0xFF, Source::Crystal, 8e6);
    is("atmega328p", 0xFE, Source::Crystal, 8e6);
    is("atmega328p", 0xF7, Source::FullSwing, 0.4e6);
    is("atmega328p", 0xF6, Source::FullSwing, 0.4e6);
    is("atmega328p", 0xE4, Source::LowCrystal, 30e3);
    is("atmega328p", 0xE3, Source::Internal, 128e3);
    is("atmega328p", 0xE0, Source::External, 0);
    is("atmega328p", 0xE1, Source::Reserved, 0);
    is("attiny85", 0xF1, Source::Internal, 16e6);
    is("attiny85", 0xE4, Source::Internal, 128e3);
    is("attiny85", 0xE6, Source::LowCrystal, 30e3);
    is("attiny85", 0xE5, Source::Reserved, 0);
    is("attiny84", 0xE1, Source::Reserved, 0);
    is("attiny2313", 0xE2, Source::Internal, 4e6);
    is("attiny2313", 0xE6, Source::Internal, 128e3);
    CHECK_FALSE(avrClockChip("esp32"));
    CHECK_FALSE(avrClockChip("stm32f103c8"));
    // What the panel writes chooses what it says, in every chip.
    for (const auto& info : supportedChips())
        if (const AvrClockChip* chip = avrClockChip(info.id))
            for (const auto& o : chip->options) {
                const AvrClockOption back = avrClockOption(info.id, avrLowFuse(o, 0xFF, false));
                CHECK(back.cksel == o.cksel);
                CHECK(back.source == o.source);
            }
        else CHECK((info.esp || info.id.rfind("stm32", 0) == 0));
}

TEST_CASE("the crystal pins are I/O pins with the internal oscillator", "[clock]") {
    BoxDefinition d = chipDefinition("atmega328p");
    CHECK(targetOf(d, 9) == "XTAL1");
    setLowFuse(d, 0xE2);
    CHECK(targetOf(d, 9) == "PB6");
    CHECK(targetOf(d, 10) == "PB7");
    setLowFuse(d, 0xE0); // a signal: only XTAL1
    CHECK(targetOf(d, 9) == "XTAL1");
    CHECK(targetOf(d, 10) == "PB7");
    setLowFuse(d, 0xFF);
    CHECK(targetOf(d, 10) == "XTAL2");
    setLowFuse(d, 0xE2);
    setLowFuse(d, -1);
    CHECK(targetOf(d, 9) == "XTAL1");

    BoxDefinition t = chipDefinition("attiny85");
    setLowFuse(t, 0xFF);
    CHECK(targetOf(t, 2) == "XTAL1");
    CHECK(targetOf(t, 3) == "XTAL2");
    setLowFuse(t, -1);
    CHECK(targetOf(t, 2) == "PB3");
    BoxDefinition s = chipDefinition("attiny2313");
    setLowFuse(s, 0xFF);
    CHECK(targetOf(s, 5) == "XTAL1");
    CHECK(targetOf(s, 4) == "XTAL2");
    BoxDefinition m = chipDefinition("atmega32"); // pins of their own
    setLowFuse(m, 0xE1);
    CHECK(targetOf(m, 13) == "XTAL1");
    // A name of the user stays.
    BoxDefinition own = chipDefinition("atmega328p");
    own.pins[8].name = "Quartz";
    setLowFuse(own, 0xE2);
    CHECK(targetOf(own, 9) == "Quartz=PB6");
}

TEST_CASE("the frequency comes from what is wired to the chip", "[clock]") {
    SECTION("no fuses: the Clock field") {
        Bench b("atmega328p", -1);
        CHECK(b.clock().oscillator == 16e6);
        CHECK(b.diag.items().empty());
    }
    SECTION("internal oscillator, divided") {
        Bench b("atmega328p", 0x62);
        CHECK(b.clock().oscillator == 8e6);
        CHECK(b.clock().divideBy8);
        CHECK(b.diag.items().empty());
    }
    SECTION("crystal with its capacitors") {
        Bench b("atmega328p", 0xFF);
        b.crystal(12e6);
        CHECK(b.clock().runs);
        CHECK(b.clock().oscillator == 12e6);
        CHECK(b.diag.items().empty());
    }
    SECTION("no crystal drawn: the Clock field, inside the range of the fuses") {
        Bench b("atmega328p", 0xFF);
        CHECK(b.clock().runs);
        CHECK(b.clock().oscillator == 16e6);
        REQUIRE(b.chip->setParameter("clock", 12e6));
        CHECK(b.clock().oscillator == 12e6);
        CHECK(b.diag.items().empty());
        // Capacitors without a crystal change nothing.
        auto& k = b.add("capacitor", "C1", "value", 22e-12);
        b.c.connect(k.pin(0), b.pin("XTAL1"));
        b.c.connect(k.pin(1), b.ground->pin(0));
        CHECK(b.clock().oscillator == 12e6);
        CHECK(b.diag.items().empty());
        Bench w("atmega328p", 0xE5);
        CHECK(w.clock().oscillator == 32768);
        Bench m("atmega328p", 0xFD); // 3 to 8 MHz
        CHECK(m.clock().oscillator == 8e6);
    }
    SECTION("a crystal on one pin only: it does not run") {
        Bench b("atmega328p", 0xFF);
        auto& y = b.add("crystal", "Y1", "frequency", 16e6);
        b.c.connect(y.pin(0), b.pin("XTAL1"));
        CHECK_FALSE(b.clock().runs);
        CHECK(b.diag.contains(DiagCode::McuCrystalWiring));
    }
    SECTION("no capacitors, or wrong ones: it runs, with a warning") {
        for (double farads : {0.0, 100e-9}) {
            Bench b("atmega328p", 0xFF);
            b.crystal(16e6, farads);
            CHECK(b.clock().runs);
            CHECK(b.diag.contains(DiagCode::McuCrystalCaps));
        }
    }
    SECTION("a crystal of another range") {
        Bench b("atmega328p", 0xFF);
        b.crystal(4e6);
        CHECK(b.clock().runs);
        CHECK(b.diag.contains(DiagCode::McuCrystalRange));
        Bench w("atmega328p", 0xFF);
        w.crystal(32768);
        CHECK_FALSE(w.clock().runs);
        CHECK(w.diag.contains(DiagCode::McuWrongCrystal));
        Bench r("atmega328p", 0xE5);
        r.crystal(32768, 0);
        CHECK(r.clock().oscillator == 32768);
        CHECK(r.diag.items().empty());
    }
    SECTION("faster than the chip") {
        Bench b("atmega2560", 0xF7);
        b.crystal(20e6);
        CHECK(b.clock().runs);
        CHECK(b.diag.contains(DiagCode::McuTooFast));
    }
    SECTION("signal at XTAL1") {
        Bench none("attiny85", 0xE0);
        CHECK(none.clock().runs);
        CHECK(none.clock().oscillator == 8e6);
        CHECK(none.diag.items().empty());
        for (const char* kind : {"clock", "vgen", "vpulse"}) {
            INFO(kind);
            Bench b("attiny85", 0xE0);
            auto& g = b.c.adopt(ComponentFactory::create(kind, "G1"));
            if (std::string(kind) == "vgen") g.setParameter("wave", 3); // square
            if (!g.setParameter("frequency", 4e6)) REQUIRE(g.setParameter("period", 0.25e-6));
            if (std::string(kind) == "vpulse") b.c.connect(g.pin(1), b.ground->pin(0));
            b.c.connect(g.pin(0), b.pin("XTAL1"));
            const ChipClock clock = b.clock();
            CHECK(clock.runs);
            CHECK(clock.oscillator == Approx(4e6));
            CHECK(b.diag.items().empty());
        }
        Bench r("attiny85", 0xE0);
        auto& R = r.add("resistor", "R1", "value", 1e3);
        r.c.connect(R.pin(0), r.pin("XTAL1"));
        CHECK(r.clock().runs);
        CHECK(r.diag.contains(DiagCode::McuClockGuessed));
    }
    SECTION("a value that does not exist") {
        Bench b("atmega328p", 0xE1);
        CHECK_FALSE(b.clock().runs);
        CHECK(b.diag.contains(DiagCode::McuBadFuse));
    }
    SECTION("a board has its own crystal") {
        BoxDefinition d = chipDefinition("atmega328p");
        d.pins.erase(d.pins.begin() + 8, d.pins.begin() + 10);
        setLowFuse(d, 0xFF);
        CHECK(hasOwnCrystal(d));
        Circuit c;
        auto& u = c.add<BoxPart>("U1", d);
        CHECK(u.parameters().size() == 2); // Clock is still there
        Diagnostics diag;
        const NetMap nets = c.resolveNets(diag);
        diag.clear();
        const auto clocks = prepareClocks(c, nets, diag);
        CHECK(clocks.at("U1").runs);
        CHECK(clocks.at("U1").oscillator == 16e6);
        CHECK(diag.items().empty());
    }
}

TEST_CASE("fuses written in the program", "[clock]") {
    mcu::Firmware f;
    std::string error;
    REQUIRE(mcu::readFirmware(kFuses, f, error));
    REQUIRE(f.fuses.size() == 3);
    CHECK(f.fuses[0] == 0x62);
    CHECK(mcu::programLowFuse(kFuses) == 0x62);
    CHECK(mcu::programLowFuse(kDivider) == -1); // a .hex does not carry them
    CHECK(mcu::programLowFuse("") == -1);

    // They win over the drawing, which asks for a crystal that is not there.
    Bench b("atmega328p", 0xFF, kFuses);
    CHECK(b.clock().runs);
    CHECK(b.clock().oscillator == 8e6);
    CHECK(b.chip->definition().lowFuse == 0x62);
}

TEST_CASE("the program runs at the speed of its clock, and PB6 is a pin", "[clock]") {
    // Compiled for 1 MHz, it turns the pin over every 50 ms.
    Bench factory("atmega328p", 0x62, kFuses);
    auto e = factory.edges("PB6", 0.35);
    REQUIRE(e.size() >= 3);
    CHECK(e[1] - e[0] == Approx(0.1).epsilon(0.01));

    // The blink for 16 MHz: right with that crystal, twice as slow with half.
    Bench fast("atmega328p", 0xFF, kDivider);
    fast.crystal(16e6);
    e = fast.edges("PB5", 1.2);
    REQUIRE(e.size() >= 2);
    CHECK(e[1] - e[0] == Approx(0.5).epsilon(0.01));
    Bench slow("atmega328p", 0xFF, kDivider);
    slow.crystal(8e6);
    e = slow.edges("PB5", 1.8);
    REQUIRE(e.size() >= 2);
    CHECK(e[1] - e[0] == Approx(1.0).epsilon(0.01));
}

TEST_CASE("a program that divides the clock keeps the time of the circuit", "[clock]") {
    // The button held from the start: the program divides by 2 after 10 ms.
    std::string error;
    auto chip = mcu::createBackend("atmega328p", 16e6, kDivider, error);
    REQUIRE(chip);
    chip->setSupply(5, 5);
    chip->setInput("PD2", false);
    for (int i = 0; i < 20000; ++i) REQUIRE(chip->runFor(50e-6));
    CHECK(chip->time() == Approx(1.0).epsilon(1e-6));
    // Not one cycle is lost in small steps, at 128 kHz either.
    auto lazy = mcu::createBackend("atmega328p", 128e3, kDivider, error, nullptr, true);
    REQUIRE(lazy);
    for (int i = 0; i < 20000; ++i) REQUIRE(lazy->runFor(50e-6));
    CHECK(lazy->time() == Approx(1.0).epsilon(1e-3));
}

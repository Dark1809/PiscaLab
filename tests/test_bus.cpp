// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Modules on the I2C bus: their registers, and programs that read them.
#include "simc/core/BoxPart.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Modules.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>

using namespace simc;
using Catch::Approx;
using Bytes = std::vector<int>;

namespace {
const std::string kData = SIMC_SOURCE_DIR "/tests/data/";

// A module alone, with its registers at hand.
struct Module {
    std::unique_ptr<Component> part;
    double time = 0.0;
    std::unique_ptr<BusModule> m;
    explicit Module(const char* kind) : part(ComponentFactory::create(kind, "M1")) {
        REQUIRE(part);
        m = BusModule::create(*part, [this](const std::string& key) { return part->parameter(key).value_or(0.0); }, [this] { return time; });
        REQUIRE(m);
        m->supply(5.0);
    }
    bool write(std::initializer_list<int> bytes) {
        bool ok = m->called(false);
        for (int b : bytes) ok = ok && m->write(std::uint8_t(b));
        m->stopped();
        return ok;
    }
    Bytes read(int count) {
        REQUIRE(m->called(true));
        Bytes out;
        for (int i = 0; i < count; ++i) out.push_back(m->read());
        m->stopped();
        return out;
    }
    Bytes read(int reg, int count) {
        REQUIRE(write({reg}));
        return read(count);
    }
    int word(int reg) { // the high byte first, with sign
        const Bytes b = read(reg, 2);
        return std::int16_t(b[0] << 8 | b[1]);
    }
};
} // namespace

TEST_CASE("BMP280: identity, sleep, a forced measurement and what is skipped", "[bus]") {
    Module b("bmp280");
    CHECK(b.read(0xD0, 1) == Bytes{0x58});
    CHECK(b.read(0x88, 2) == Bytes{27504 & 255, 27504 >> 8});
    CHECK(b.read(0xF7, 6) == Bytes{0x80, 0, 0, 0x80, 0, 0});
    REQUIRE(b.write({0xF4, 0x25, 0xF5, 0xA0})); // both once, forced; two registers in one go
    CHECK(b.read(0xF5, 1) == Bytes{0xA0});
    CHECK(b.read(0xF3, 1) == Bytes{8});
    CHECK(b.read(0xF7, 6) == Bytes{0x80, 0, 0, 0x80, 0, 0});
    b.time = 0.01;
    CHECK(b.read(0xF3, 1) == Bytes{0});
    CHECK(b.read(0xF4, 1) == Bytes{0x24}); // asleep again
    const Bytes r = b.read(0xF7, 6);
    CHECK((r[2] | r[5]) == 0); // 16 bits
    // The formula of the datasheet with integers of 32 bits, for the temperature.
    const std::int32_t adc = r[3] << 12 | r[4] << 4 | r[5] >> 4;
    const std::int32_t one = ((adc >> 3) - (27504 << 1)) * 26435 >> 11, half = (adc >> 4) - 27504, two = ((half * half >> 12) * -1000) >> 14;
    CHECK(((one + two) * 5 + 128) >> 8 == Approx(2500).margin(2));
    b.part->setParameter("ambient", -10.0);
    CHECK(b.read(0xF7, 6) == r); // asleep: the old reading
    REQUIRE(b.write({0xF4, 0x03})); // normal mode with nothing to measure
    b.time = 0.1;
    CHECK(b.read(0xF7, 6) == Bytes{0x80, 0, 0, 0x80, 0, 0});
}

TEST_CASE("MPU6050: asleep at first, gravity, scale and the turn that it feels", "[bus]") {
    Module m("mpu6050");
    CHECK(m.read(0x75, 1) == Bytes{0x68});
    CHECK(m.read(0x6B, 1) == Bytes{0x40});
    CHECK(m.word(0x3F) == 0);
    REQUIRE(m.write({0x6B, 0}));
    m.time = 0.1;
    CHECK(m.word(0x3F) == 16384);
    m.time = 0.2;
    CHECK(m.read(0x3A, 1) == Bytes{1});
    CHECK(m.read(0x3A, 1) == Bytes{0});
    CHECK(m.word(0x41) / 340.0 + 36.53 == Approx(25).margin(0.01));
    m.part->setParameter("roll", 30.0);
    double turned = 0;
    for (int i = 0; i < 50; ++i) {
        m.time += 0.01;
        turned += m.word(0x43) / 131.0 * 0.01;
    }
    CHECK(turned == Approx(30).margin(0.3));
    REQUIRE(m.write({0x1C, 0x18})); // 16 g
    m.time += 0.01;
    CHECK(m.word(0x3D) == Approx(1024).margin(1));
    CHECK(m.word(0x3F) == Approx(2048 * std::cos(30 * 3.14159265 / 180)).margin(1));
    REQUIRE(m.write({0x6B, 0x80}));
    CHECK(m.read(0x6B, 1) == Bytes{0x40});
    CHECK(m.read(0x1C, 1) == Bytes{0});
}

TEST_CASE("BH1750: modes, their times and the count per lux", "[bus]") {
    Module l("bh1750");
    l.part->setParameter("lux", 1000.0);
    CHECK(l.read(2) == Bytes{0, 0});
    REQUIRE(l.write({0x10}));
    l.time = 0.1;
    CHECK(l.read(2) == Bytes{0, 0}); // 120 ms
    l.time = 0.13;
    CHECK(l.read(2) == Bytes{1200 >> 8, 1200 & 255});
    REQUIRE(l.write({0x21}));
    l.part->setParameter("lux", 10.0);
    l.time = 0.3;
    CHECK(l.read(2) == Bytes{0, 24});
    l.part->setParameter("lux", 20.0);
    l.time = 0.6;
    CHECK(l.read(2) == Bytes{0, 24}); // it measured once
    REQUIRE(l.write({0x42})); // 01000_010 and 011_01010: 74
    REQUIRE(l.write({0x6A}));
    REQUIRE(l.write({0x13}));
    l.time = 0.7;
    CHECK(l.read(2) == Bytes{0, int(std::lround(20 * 1.2 * 74 / 69))});
    REQUIRE(l.write({0x07}));
    CHECK(l.read(2)[1] != 0); // the reading goes on
}

TEST_CASE("DS3231: the time of the computer, the calendar, alarms and the battery", "[bus]") {
    const auto wall = BusModule::wallClock;
    BusModule::wallClock = [] { return 1861919998LL; }; // 2028-12-31 23:59:58 (a Sunday)
    Module r("ds3231");
    CHECK(r.read(0, 7) == Bytes{0x58, 0x59, 0x23, 7, 0x31, 0x12, 0x28});
    CHECK(r.read(0x0E, 2) == Bytes{0x1C, 0x08}); // the oscillator never stopped
    CHECK(r.read(0x11, 2) == Bytes{25, 0});
    r.time = 2.5;
    CHECK(r.read(0, 7) == Bytes{0, 0, 0, 1, 1, 1, 0x29});
    CHECK(r.m->memory().empty());
    // 28 February of a leap year, in 12 hours, on a Wednesday by its count.
    REQUIRE(r.write({0, 0x58, 0x59, 0x71, 3, 0x28, 0x02, 0x28}));
    REQUIRE(r.write({7, 0, 0x80, 0x80, 0x80}));
    r.time = 3.4;
    CHECK(r.read(0, 7) == Bytes{0x58, 0x59, 0x71, 3, 0x28, 2, 0x28}); // the second began with the writing
    CHECK(r.read(0x0F, 1) == Bytes{0x08});
    r.time = 4.6;
    CHECK(r.read(0, 7) == Bytes{0, 0, 0x52, 4, 0x29, 2, 0x28});
    CHECK((r.read(0x0F, 1)[0] & 1) == 1);
    REQUIRE(r.write({0x0F, 0}));
    CHECK(r.read(0x0F, 1) == Bytes{0});
    // Another run, ten seconds later.
    const ChipMemory kept = r.m->memory();
    REQUIRE_FALSE(kept.empty());
    BusModule::wallClock = [] { return 1861919998LL + 14; };
    Module again("ds3231");
    auto m = BusModule::create(*again.part, [](const std::string&) { return 25.0; }, [] { return 0.0; });
    m->setMemory(kept);
    m->supply(3.3);
    REQUIRE(m->called(false));
    m->write(0);
    REQUIRE(m->called(true));
    CHECK(int(m->read()) == Approx(0x10).margin(1));
    BusModule::wallClock = wall;
}

TEST_CASE("24C32: pages, the time to write and what stays", "[bus]") {
    Module e("eeprom24c32");
    CHECK(e.read(1) == Bytes{0xFF});
    REQUIRE(e.write({0x0F, 0xFE, 1, 2, 3})); // goes round the page of 32
    CHECK_FALSE(e.m->called(false));         // busy
    e.time = 0.006;
    REQUIRE(e.write({0x0F, 0xFE}));
    CHECK(e.read(3) == Bytes{1, 2, 0xFF}); // round the whole memory
    REQUIRE(e.write({0x0F, 0xE0}));
    CHECK(e.read(1) == Bytes{3});
    CHECK(e.read(1) == Bytes{0xFF}); // where it was
    const ChipMemory kept = e.m->memory();
    Module other("eeprom24c32");
    CHECK(other.m->memory().empty());
    other.m->setMemory(kept);
    CHECK(other.m->memory() == kept);
}

namespace {
// An ATmega328P with modules on its I2C pins.
struct Board {
    Circuit c;
    BoxPart* chip;
    VoltageSource* v;
    Ground* gnd;
    std::vector<Component*> modules;
    McuCoSim sim{50e-6};
    std::string serial;
    Diagnostics said;
    explicit Board(std::initializer_list<const char*> kinds, bool swapped = false) {
        gnd = &c.add<Ground>();
        v = &c.add<VoltageSource>("V1", DcWave{5.0});
        c.connect(v->pin("-"), gnd->pin(0));
        chip = &c.add<BoxPart>("U1", atmega328pDefinition());
        const auto& pins = chip->definition().pins;
        PinRef sda, scl;
        for (int i = 0; i < chip->pinCount(); ++i) {
            const std::string t = pins[size_t(i)].target;
            if (t == "GND") c.connect(chip->pin(i), gnd->pin(0));
            if (t == "VCC" || t == "AVCC" || t == "RESET") c.connect(chip->pin(i), v->pin("+"));
            if (t == "PC4") sda = chip->pin(i);
            if (t == "PC5") scl = chip->pin(i);
        }
        if (swapped) std::swap(sda, scl);
        for (const char* kind : kinds) {
            auto part = ComponentFactory::create(kind, std::string("M") + std::to_string(modules.size()));
            if (std::string(kind) == "mpu6050") part->setParameter("address", 1);
            Component& m = c.adopt(std::move(part));
            c.connect(m.pin(0), v->pin("+"));
            c.connect(m.pin(1), gnd->pin(0));
            c.connect(m.pin(2), scl);
            c.connect(m.pin(3), sda);
            modules.push_back(&m);
        }
    }
    void run(double time, const std::string& program) {
        Diagnostics d;
        markOpenPins(c, c.resolveNets(d));
        TranAnalysis tran = TranAnalysis::fromSamples(time, 1000);
        tran.maxStep = 1e-3;
        const Netlist nl = NetlistGenerator::generate(c, tran, d, "bus");
        const auto nodes = [&](const Component& p) {
            std::vector<std::string> n;
            for (int i = 0; i < p.pinCount(); ++i) n.push_back(nl.nets.netOf(p.pin(i)));
            return n;
        };
        for (Component* m : modules) sim.addBusModule(*m, nodes(*m));
        std::string error;
        auto backend = mcu::createBackend("atmega328p", 16e6, (std::filesystem::path(kData) / program).string(), error);
        INFO(error);
        REQUIRE(backend);
        sim.addChip(*chip, nodes(*chip), std::move(backend));
        auto r = NgspiceEngine::instance().run(nl, {}, &sim);
        REQUIRE(r.ok());
        serial = r.serial["U1"];
        said = r.diagnostics;
    }
    bool says(DiagCode code, const std::string& detail = {}) const {
        for (const auto& d : said.items())
            if (d.code == code && (detail.empty() || d.detail == detail)) return true;
        return false;
    }
};
} // namespace

TEST_CASE("Modules that no program finds: wrong address, swapped wires, silence and no supply", "[bus][circuit]") {
    const std::string lcd = SIMC_SOURCE_DIR "/data/biblioteca-basica/atmega328p/exemplos/lcd-i2c.hex"; // calls 0x27
    const std::string blink = SIMC_SOURCE_DIR "/data/biblioteca-basica/atmega328p/exemplos/pisca-led.hex";
    {
        Board b{"bmp280"};
        b.run(1.2, lcd);
        CHECK(b.says(DiagCode::BusWrongAddress, "0x27|0x76"));
    }
    {
        Board b({"bmp280"}, true);
        b.run(1.2, lcd);
        CHECK(b.says(DiagCode::BusSwappedWires));
    }
    {
        Board b{"ds3231"};
        b.run(1.2, blink);
        CHECK(b.says(DiagCode::BusSilent));
    }
    Board b{"bh1750"};
    b.v->setParameter("dc", 2.8);
    b.run(0.4, blink);
    CHECK(b.says(DiagCode::SensorUnpowered, "3.3"));
}

// To try a library: SIMC_BUS_PROGRAM=one.hex build/bin/test_bus "[outside]"
TEST_CASE("An outside program with every module", "[.][outside]") {
    const char* program = std::getenv("SIMC_BUS_PROGRAM");
    if (!program) SKIP("SIMC_BUS_PROGRAM diz o programa");
    Board b{"bmp280", "mpu6050", "bh1750", "ds3231", "eeprom24c32"};
    b.modules[1]->setParameter("roll", 30.0);
    b.run(4.0, program);
    WARN(b.serial);
}

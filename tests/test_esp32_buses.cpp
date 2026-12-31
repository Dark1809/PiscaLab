// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The ESP32 family with what answers on its wires: modules, another chip and an
// SD card (tests/data/fala.ino). Skipped until "make esp32".
#include "simc/core/BoxPart.h"
#include "simc/core/CardDisk.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/QemuBackend.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <cstdlib>
#include <sstream>

using namespace simc;

namespace {
const std::string kData = SIMC_SOURCE_DIR "/tests/data/";

struct Pins {
    const char *id, *sda, *scl, *rx, *tx, *sck, *miso, *mosi, *card, *chip;
};
const Pins kEsp32{"esp32", "GPIO21", "GPIO22", "GPIO16", "GPIO17", "GPIO18", "GPIO19", "GPIO23", "GPIO5", "GPIO4"};
const Pins kC3{"esp32c3", "GPIO4", "GPIO5", "GPIO1", "GPIO0", "GPIO6", "GPIO2", "GPIO7", "GPIO10", "GPIO3"};
const Pins kS3{"esp32s3", "GPIO8", "GPIO9", "GPIO18", "GPIO17", "GPIO12", "GPIO13", "GPIO11", "GPIO10", "GPIO4"};

// Chips on 3.3 V, and what the test puts on their wires.
struct Bench {
    Circuit c;
    Component *v, *gnd;
    std::vector<BoxPart*> chips;
    std::vector<std::string> programs;
    std::vector<Component*> modules;
    Component* card = nullptr;
    McuCoSim sim{50e-6};
    SimulationResult result;
    double pace = 0.0; // seconds on the wall for one of the simulation

    Bench() {
        gnd = &c.add<Ground>();
        v = &c.add<VoltageSource>("V1", DcWave{3.3});
        c.connect(v->pin("-"), gnd->pin(0));
    }
    BoxPart& chip(BoxDefinition def, const std::string& program) {
        BoxPart& u = c.add<BoxPart>("U" + std::to_string(chips.size() + 1), std::move(def));
        chips.push_back(&u);
        programs.push_back(program);
        for (int i = 0; i < u.pinCount(); ++i) {
            const std::string t = u.definition().pins[size_t(i)].target;
            if (t == "GND") c.connect(u.pin(i), gnd->pin(0));
            if (t == "VCC" || t == "AVCC" || t == "RESET") c.connect(u.pin(i), v->pin("+"));
        }
        return u;
    }
    PinRef pin(BoxPart& u, const std::string& target) {
        for (int i = 0; i < u.pinCount(); ++i)
            if (u.definition().pins[size_t(i)].target == target) return u.pin(i);
        FAIL(target);
        return u.pin(0);
    }
    void pullUp(PinRef p) {
        auto& r = c.add<Resistor>("R" + std::to_string(++resistors_), 4.7e3);
        c.connect(r.pin(0), v->pin("+"));
        c.connect(r.pin(1), p);
    }
    void module(const char* kind, PinRef scl, PinRef sda) {
        Component& m = c.adopt(ComponentFactory::create(kind, "X" + std::to_string(modules.size() + 1)));
        c.connect(m.pin(0), v->pin("+"));
        c.connect(m.pin(1), gnd->pin(0));
        c.connect(m.pin(2), scl);
        c.connect(m.pin(3), sda);
        modules.push_back(&m);
    }
    void putCard(PinRef miso, PinRef mosi, PinRef sck, PinRef cs) {
        card = &c.adopt(ComponentFactory::create("sdcard", "SD1"));
        c.connect(card->pin("GND"), gnd->pin(0));
        c.connect(card->pin("VCC"), v->pin("+"));
        c.connect(card->pin("MISO"), miso);
        c.connect(card->pin("MOSI"), mosi);
        c.connect(card->pin("SCK"), sck);
        c.connect(card->pin("CS"), cs);
    }
    void run(double time) {
        Diagnostics d;
        markOpenPins(c, c.resolveNets(d));
        TranAnalysis tran = TranAnalysis::fromSamples(time, 20000);
        tran.maxStep = 50e-6;
        const Netlist nl = NetlistGenerator::generate(c, tran, d, "buses");
        const auto nodes = [&](const Component& part) {
            std::vector<std::string> out;
            for (int i = 0; i < part.pinCount(); ++i) out.push_back(nl.nets.netOf(part.pin(i)));
            return out;
        };
        for (size_t k = 0; k < chips.size(); ++k) {
            std::string error;
            const std::string path = programs[k][0] == '/' ? programs[k] : kData + programs[k];
            auto backend = mcu::createBackend(chips[k]->definition().chip, 16e6, path, error);
            INFO(error);
            REQUIRE(backend);
            sim.addChip(*chips[k], nodes(*chips[k]), std::move(backend));
        }
        for (Component* m : modules) sim.addBusModule(*m, nodes(*m));
        if (card) sim.addSdCard(*card, nodes(*card));
        const auto start = std::chrono::steady_clock::now();
        result = NgspiceEngine::instance().run(nl, {}, &sim);
        pace = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() / time;
        REQUIRE(result.ok());
    }
    // What the first chip said after `name`, up to the end of the line.
    std::string said(const std::string& name) {
        std::istringstream in(result.serial["U1"]);
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind(name + " ", 0) == 0) return line.substr(name.size() + 1);
        }
        return "?";
    }

private:
    int resistors_ = 0;
};

bool ready() { return !mcu::QemuBackend::installFolder().empty(); }
} // namespace

TEST_CASE("ESP32 family: I2C modules, a chip on every wire and an SD card", "[esp32][qemu][circuit]") {
    if (!ready()) SKIP("simulador do ESP32 não compilado (make esp32)");
    const Pins p = GENERATE(values({kEsp32, kC3, kS3}));
    INFO(p.id);
    Bench b;
    BoxPart& u = b.chip(chipDefinition(p.id), std::string("fala-") + p.id + ".bin");
    BoxPart& a = b.chip(atmega328pDefinition(), "ecoa.hex");
    const auto on = [&](const char* name) { return b.pin(u, name); };
    b.pullUp(on(p.sda));
    b.pullUp(on(p.scl));
    for (const char* kind : {"bmp280", "ds3231", "eeprom24c32"}) b.module(kind, on(p.scl), on(p.sda));
    b.modules[2]->setParameter("address", 7.0); // A0 to A2 high: 0x57
    b.c.connect(on(p.sda), b.pin(a, "PC4"));
    b.c.connect(on(p.scl), b.pin(a, "PC5"));
    b.c.connect(on(p.tx), b.pin(a, "PD0"));
    b.c.connect(on(p.rx), b.pin(a, "PD1"));
    b.c.connect(on(p.mosi), b.pin(a, "PB3"));
    b.c.connect(on(p.miso), b.pin(a, "PB4"));
    b.c.connect(on(p.sck), b.pin(a, "PB5"));
    b.c.connect(on(p.chip), b.pin(a, "PB2"));
    b.putCard(on(p.miso), on(p.mosi), on(p.sck), on(p.card));
    const char* time = std::getenv("SIMC_BUSES_TIME");
    b.run(time ? std::atof(time) : 1.2);
    INFO("pace " << b.pace << "\n" << b.result.serial["U1"]);
    CHECK(b.said("serial") == "BCDEFGHIJK");
    CHECK(b.said("bmp280") == "0 58");
    CHECK(b.said("ds3231") == "0 1");
    CHECK(b.said("24c32") == "0 1 32");
    CHECK(b.said("ninguem") == "2");
    CHECK(b.said("chip i2c") == "0 3 1a 1b 1c");
    CHECK(b.said("chip spi") == "31 52 93");
    std::string file; // what the sketch writes in the card and reads back
    for (int i = 0; i < 300; ++i) file += std::to_string(i) + "," + std::to_string(i * i) + "\n";
    long sum = 0;
    for (const char ch : file) sum += ch;
    CHECK(b.said("cartao") == "64 " + std::to_string(file.size()) + " " + std::to_string(sum));
    const int flush = std::atoi(b.said("flush").c_str());
    CHECK((flush > 2500 && flush < 3100)); // 110 bits at 38400
}

TEST_CASE("Two ESP32 boards talk over their serial wires", "[esp32][qemu][circuit]") {
    if (!ready()) SKIP("simulador do ESP32 não compilado (make esp32)");
    const std::string program = SIMC_SOURCE_DIR "/data/biblioteca-basica/placa-esp32/exemplos/conversa-serial.bin";
    Bench b;
    BoxPart& u1 = b.chip(chipDefinition("esp32"), program);
    BoxPart& u2 = b.chip(chipDefinition("esp32"), program);
    b.c.connect(b.pin(u1, "GPIO17"), b.pin(u2, "GPIO16"));
    b.c.connect(b.pin(u2, "GPIO17"), b.pin(u1, "GPIO16"));
    b.c.connect(b.pin(u1, "GPIO4"), b.gnd->pin(0)); // the button of the first is held
    b.run(1.5);
    INFO("pace " << b.pace << "\n" << b.result.serial["U1"] << "---\n" << b.result.serial["U2"]);
    CHECK(b.result.serial["U1"].find("chegou botao:0") != std::string::npos);
    CHECK(b.result.serial["U1"].find("botao:1") == std::string::npos);
    CHECK(b.result.serial["U2"].find("chegou botao:1") != std::string::npos);
    CHECK(b.result.serial["U2"].find("botao:0") == std::string::npos);
}

// Any program with the modules of docs/modulos.md and a card on the usual pins
// of the ESP32. SIMC_BUSES_PROGRAM=/path/program.bin, and "[outside]".
TEST_CASE("ESP32: a program from outside with modules and a card", "[.][outside]") {
    const char* program = std::getenv("SIMC_BUSES_PROGRAM");
    if (!ready() || !program) SKIP("sem SIMC_BUSES_PROGRAM");
    const Pins& p = kEsp32;
    Bench b;
    BoxPart& u = b.chip(chipDefinition(p.id), program);
    const auto on = [&](const char* name) { return b.pin(u, name); };
    if (std::getenv("SIMC_BUSES_ALONE")) {
        b.run(2.0);
        WARN("pace alone " << b.pace);
        return;
    }
    b.pullUp(on(p.sda));
    b.pullUp(on(p.scl));
    for (const char* kind : {"bmp280", "mpu6050", "bh1750", "ds3231"}) b.module(kind, on(p.scl), on(p.sda));
    b.modules[1]->setParameter("address", 1.0);
    b.putCard(on(p.miso), on(p.mosi), on(p.sck), on(p.card));
    const char* time = std::getenv("SIMC_BUSES_TIME");
    b.run(time ? std::atof(time) : 2.0);
    std::string told;
    for (const auto& d : b.result.diagnostics.items()) told += d.subject + ": " + std::to_string(int(d.code)) + "\n";
    WARN("pace " << b.pace << "\n" << told << b.result.serial["U1"]);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Serial monitor: the text of a program, its numbers for the graph, and the
// conversation with a chip that is running.
#include "simc/core/BoxPart.h"
#include "simc/core/Circuit.h"
#include "simc/core/Passives.h"
#include "simc/core/Netlist.h"
#include "simc/core/Sources.h"
#include "simc/instruments/SerialText.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/QemuBackend.h"
#include "simc/sim/McuCoSim.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace simc;
using namespace simc::instruments;

namespace {
std::string shown(const std::string& line) {
    std::string s;
    for (const auto& v : serialValues(line)) {
        char b[64];
        std::snprintf(b, sizeof b, "%g", v.value);
        s += (s.empty() ? "" : "|") + v.label + "=" + b;
    }
    return s;
}
} // namespace

TEST_CASE("The numbers of a serial line, with and without names", "[serial]") {
    CHECK(shown("512") == "=512");
    CHECK(shown("  -3.5e2 ") == "=-350");
    CHECK(shown("512,300") == "=512|=300");
    CHECK(shown("10 20\t30") == "=10|=20|=30");
    CHECK(shown("pot:512,limite:300") == "pot=512|limite=300");
    CHECK(shown("pot: 512, limite: 300") == "pot=512|limite=300");
    CHECK(shown("a:1 b:2") == "a=1|b=2");
    CHECK(shown("Temperatura = 25.3 C") == "Temperatura=25.3");
    CHECK(shown("Temperatura: 25.3 °C, Umidade: 60%") == "Temperatura=25.3|Umidade=60");
    CHECK(shown("PA0 = 1023") == "PA0=1023");
    CHECK(shown("temp ar:20 temp agua:18") == "temp ar=20|temp agua=18");
    CHECK(shown("3.30 V") == "=3.3");
    CHECK(shown("I (312) main: pot: 512") == "pot=512");
}

TEST_CASE("Messages are not data", "[serial]") {
    for (const char* line : {"", "LED ligado", "Ola do ATmega328P!", "12:30:45", "faltam 5 de 10", "valor: alto", "0x3f",
                             "load:0x3fff0030,len:1184", "mode:DIO, clock div:2", "rst:0x1 (POWERON_RESET),boot:0x13",
                             "I (35) boot.esp32: SPI Speed      : 40MHz", "I (60) cpu_start: cpu freq: 160000000 Hz",
                             "1.2.3", "5V ligado agora"}) {
        INFO(line);
        CHECK(shown(line) == "");
    }
}

TEST_CASE("Colour codes and carriage returns do not reach the screen, even cut in two", "[serial]") {
    SerialFilter f;
    CHECK(f.clean("\x1b[0;3") == "");
    CHECK(f.clean("2mI (1) main: ok\x1b[0m\r\n") == "I (1) main: ok\n");
    CHECK(f.clean("a\tb\x07\x7f") == "a\tb");
    CHECK(f.clean("temperatura °C") == "temperatura °C");
}

TEST_CASE("Curves keep one value per point", "[serial]") {
    SerialSeries s;
    CHECK_FALSE(s.add(0.1, "pot:1"));
    CHECK(s.add(0.2, "0\nola\npot:20,lim:5\n"));
    CHECK(s.add(0.3, "lim:6\n"));
    REQUIRE(s.curves().size() == 2);
    CHECK(s.times() == std::vector<double>{0.2, 0.2, 0.3});
    CHECK(s.curves()[0].y == std::vector<double>{10, 20, 20});
    CHECK(s.curves()[1].y == std::vector<double>{5, 5, 6});
    for (int i = 0; i < 60000; ++i) s.add(i, "1,2\n");
    CHECK(s.times().size() <= SerialSeries::kMaxPoints * 5 / 4);
    REQUIRE(s.curves().size() == 4);
    for (const auto& c : s.curves()) CHECK(c.y.size() == s.times().size());
    s.clear();
    CHECK(s.curves().empty());
}

TEST_CASE("Typing for a program that runs, and the time of each line it writes", "[serial][circuit]") {
    struct Chip { const char *id, *program, *analog, *supply; double volts; int half; };
    const Chip chips[] = {{"atmega328p", "atmega328p/exemplos/monitor-serial.hex", "PC0", "VCC", 5.0, 512},
                          {"esp32", "placa-esp32/exemplos/monitor-serial.bin", "GPIO34", "VIN", 5.0, 0}};
    for (const Chip& k : chips) {
        DYNAMIC_SECTION(k.id) {
            const bool esp = k.id == std::string("esp32");
            if (esp && mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
            Circuit c;
            auto& u = c.add<BoxPart>("U1", esp ? esp32BoardDefinition() : atmega328pDefinition());
            auto& gnd = c.add<Ground>();
            auto& v = c.add<VoltageSource>("V1", DcWave{k.volts});
            auto& a = c.add<VoltageSource>("V2", DcWave{esp ? 1.0 : 2.5});
            c.connect(v.pin("-"), gnd.pin(0));
            c.connect(a.pin("-"), gnd.pin(0));
            const auto& pins = u.definition().pins;
            for (size_t i = 0; i < pins.size(); ++i) {
                if (pins[i].target == "GND") c.connect(u.pin(int(i)), gnd.pin(0));
                if (pins[i].target == k.supply) c.connect(u.pin(int(i)), v.pin("+"));
                if (pins[i].target == k.analog) c.connect(u.pin(int(i)), a.pin("+"));
            }
            Diagnostics d;
            markOpenPins(c, c.resolveNets(d));
            const double step = u.definition().syncStep;
            TranAnalysis tran = TranAnalysis::fromSamples(1.6, 1000);
            tran.maxStep = 20 * step;
            const Netlist nl = NetlistGenerator::generate(c, tran, d, "serial");
            std::vector<std::string> nodes;
            for (int i = 0; i < u.pinCount(); ++i) nodes.push_back(nl.nets.netOf(u.pin(i)));
            std::string error;
            auto backend = mcu::createBackend(u.definition().chip, u.definition().clock,
                                              SIMC_SOURCE_DIR "/data/biblioteca-basica/" + std::string(k.program), error);
            INFO(error);
            REQUIRE(backend);
            McuCoSim sim(step);
            sim.addChip(u, nodes, std::move(backend));
            CHECK_FALSE(sim.sendSerial("U9", "1\n"));
            std::string text;
            SerialSeries series;
            bool sent = false;
            sim.setSerialCallback([&](const std::vector<McuCoSim::SerialPiece>& pieces) {
                for (const auto& p : pieces) {
                    CHECK(p.reference == "U1");
                    text += p.text;
                    series.add(p.time, p.text);
                }
                // Typed once the program has begun to write its lines.
                if (!sent && series.times().size() >= 3) sent = sim.sendSerial("U1", "777\n");
            });
            const SimulationResult r = NgspiceEngine::instance().run(nl, {}, &sim);
            REQUIRE(r.ok());
            CHECK(sent);
            CHECK(text == r.serial.at("U1")); // nothing lost, nothing twice
            INFO(text);
            REQUIRE(series.curves().size() == 2);
            CHECK(series.curves()[0].label == "pot");
            CHECK(series.curves()[1].label == "limite");
            CHECK(series.curves()[1].y.front() == (esp ? 1500 : 500));
            CHECK(series.curves()[1].y.back() == 777);
            if (!esp) CHECK(series.curves()[0].y.back() == Catch::Approx(k.half).margin(2));
            // Ten lines a second, each at its own time.
            const auto& t = series.times();
            REQUIRE(t.size() >= 8);
            for (size_t i = 1; i < t.size(); ++i) {
                CHECK(t[i] - t[i - 1] > 0.095);
                CHECK(t[i] - t[i - 1] < 0.135);
            }
        }
    }
}

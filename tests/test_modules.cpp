// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Keypad, HC-SR04 and DHT11 (docs/modulos.md): the parts in the circuit, the
// instants of their pulses, and real programs that read them.
#include "simc/core/BoxPart.h"
#include "simc/core/Circuit.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Modules.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"
#include "simc/displays/Display.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/QemuBackend.h"
#include "simc/sim/McuCoSim.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <functional>
#include <sstream>

using namespace simc;
using Catch::Approx;

namespace {

const std::string kLibrary = SIMC_SOURCE_DIR "/data/biblioteca-basica/";

// A circuit with at most one chip, its supplies and the modules.
struct Bench {
    Circuit c;
    Diagnostics d;
    Ground& gnd = c.add<Ground>();
    BoxPart* chip = nullptr;
    std::unique_ptr<McuCoSim> sim;
    double step = 50e-6;
    std::map<std::string, double> live; // by source
    std::string serial;

    Component& part(const std::string& kind, const std::string& ref) { return c.adopt(ComponentFactory::create(kind, ref)); }
    VoltageSource& supply(const std::string& ref, double volts) {
        auto& v = c.add<VoltageSource>(ref, DcWave{volts});
        c.connect(v.pin("-"), gnd.pin(0));
        return v;
    }
    // Pins of the chip by what they are ("PB1", "GND").
    PinRef at(const std::string& target) {
        const auto& pins = chip->definition().pins;
        for (size_t i = 0; i < pins.size(); ++i)
            if (pins[i].target == target) return chip->pin(int(i));
        FAIL("no pin " + target);
        return chip->pin(0);
    }
    void addChip(const BoxDefinition& def, const std::string& power, PinRef from) {
        chip = &c.add<BoxPart>("U1", def);
        c.connect(at(power), from);
        const auto& pins = def.pins;
        for (size_t i = 0; i < pins.size(); ++i)
            if (pins[i].target == "GND") c.connect(chip->pin(int(i)), gnd.pin(0));
    }
    SimulationResult run(const std::string& program, double seconds, std::function<void(double)> during = {}) {
        for (const auto& p : c.components())
            if (isSensorKind(p->kindId()) || isKeypadKind(p->kindId())) {
                std::string name = "vlive_" + p->reference();
                for (char& ch : name) ch = char(std::tolower(ch));
                p->setLiveSource(name);
                const auto values = p->liveValues();
                for (size_t i = 0; i < values.size(); ++i) live[Component::liveSourceName(name, i)] = values[i];
            }
        if (chip) markOpenPins(c, c.resolveNets(d));
        TranAnalysis tran = TranAnalysis::fromSamples(seconds, 1000);
        tran.maxStep = 20 * step;
        const Netlist nl = NetlistGenerator::generate(c, tran, d, "modules", {}, true);
        sim = std::make_unique<McuCoSim>(step);
        sim->setExternalValues([this](const std::string& s) -> std::optional<double> {
            const auto it = live.find(s);
            return it == live.end() ? std::nullopt : std::optional<double>(it->second);
        });
        const auto nodes = [&](const Component& p) {
            std::vector<std::string> n;
            for (int i = 0; i < p.pinCount(); ++i) n.push_back(nl.nets.netOf(p.pin(i)));
            return n;
        };
        for (const auto& p : c.components()) {
            if (isSensorKind(p->kindId())) sim->addSensor(*p, nodes(*p));
            if (isKeypadKind(p->kindId())) sim->addKeypad(*p, nodes(*p));
            if (isDisplayKind(p->kindId())) sim->addDisplay(*p, nodes(*p));
        }
        if (chip) {
            std::string error;
            auto backend = mcu::createBackend(chip->definition().chip, chip->definition().clock, program, error);
            INFO(error);
            REQUIRE(backend);
            sim->addChip(*chip, nodes(*chip), std::move(backend));
        }
        if (during) sim->setLiveCallback([during](double t, const std::map<std::string, double>&) { during(t); }, 0.0);
        auto r = NgspiceEngine::instance().run(nl, {}, sim.get());
        if (chip) serial = r.serial["U1"];
        return r;
    }
    int count(const std::string& what) const {
        int n = 0;
        for (size_t at = 0; (at = serial.find(what, at)) != std::string::npos; at += what.size()) ++n;
        return n;
    }
};

std::vector<double> numbers(const std::string& serial, const std::string& label) {
    std::vector<double> out;
    for (size_t at = 0; (at = serial.find(label, at)) != std::string::npos;) {
        at += label.size();
        out.push_back(std::strtod(serial.c_str() + at, nullptr));
    }
    return out;
}

void sensorsOnEsp(Bench& b) {
    auto& v = b.supply("V1", 5.0);
    b.addChip(esp32BoardDefinition(), "VIN", v.pin("+"));
}

} // namespace

TEST_CASE("The modules in the library list, their limits and what stays quiet without a chip", "[modules]") {
    for (const char* kind : {"keypad4x4", "hcsr04", "dht11"}) {
        INFO(kind);
        auto p = ComponentFactory::create(kind, "M1");
        REQUIRE(p);
        CHECK(p->supportsLiveControl());
        CHECK(int(symbolShape(kind).pins.size()) == p->pinCount());
        CHECK(isKeypadKind(kind) != isSensorKind(kind));
    }
    auto us = ComponentFactory::create("hcsr04", "M1");
    CHECK_FALSE(us->setParameter("distance", 1.0));
    CHECK(us->setParameter("distance", 410.0));
    auto pad = ComponentFactory::create("keypad4x4", "M1");
    CHECK_FALSE(pad->setParameter("keys", 0.5));
    CHECK(pad->setParameter("keys", 0b10001));
    CHECK(pad->liveValues().size() == 16);
    CHECK(pad->liveValues()[4] == 1.0);
    CHECK(keypadLabels().size() == 16);
}

TEST_CASE("HC-SR04 with a pulse generator: ECHO lasts 58 us for each centimetre", "[modules][circuit]") {
    const double cm = 100.0;
    Bench b;
    auto& v = b.supply("V1", 5.0);
    auto& t = b.c.add<VoltageSource>("V2", PulseWave{0.0, 5.0, 1e-3, 1e-7, 1e-7, 10e-6, 50e-3});
    auto& us = b.part("hcsr04", "US1");
    us.setParameter("distance", cm);
    b.c.connect(t.pin("-"), b.gnd.pin(0));
    b.c.connect(us.pin("VCC"), v.pin("+"));
    b.c.connect(us.pin("GND"), b.gnd.pin(0));
    b.c.connect(us.pin("TRIG"), t.pin("+"));
    auto& load = b.c.add<Resistor>("R1", 10e3);
    b.c.connect(us.pin("ECHO"), load.pin(0));
    b.c.connect(load.pin(1), b.gnd.pin(0));
    b.step = 1e-3;
    const auto r = b.run("", 20e-3);
    REQUIRE(r.ok());
    REQUIRE(r.find("time"));
    const auto* out = r.find(b.c.resolveNets(b.d).netOf(us.pin("ECHO")));
    REQUIRE(out);
    const auto& time = r.find("time")->real;
    const auto& echo = out->real;
    double up = 0, down = 0;
    for (size_t i = 1; i < time.size(); ++i) {
        const double f = (2.5 - echo[i - 1]) / (echo[i] - echo[i - 1]);
        if (echo[i - 1] < 2.5 && echo[i] >= 2.5) up = time[i - 1] + f * (time[i] - time[i - 1]);
        if (echo[i - 1] >= 2.5 && echo[i] < 2.5) down = time[i - 1] + f * (time[i] - time[i - 1]);
    }
    CHECK(down - up == Approx(cm * 58e-6).margin(1e-6));
    CHECK(up == Approx(1.01e-3 + 450e-6).margin(3e-6));
}

TEST_CASE("ATmega328P measures the distance, also while it changes", "[modules][circuit][avr]") {
    Bench b;
    auto& v = b.supply("V1", 5.0);
    b.addChip(atmega328pDefinition(), "VCC", v.pin("+"));
    auto& us = b.part("hcsr04", "US1");
    us.setParameter("distance", 7.0);
    b.c.connect(us.pin("VCC"), v.pin("+"));
    b.c.connect(us.pin("GND"), b.gnd.pin(0));
    b.c.connect(us.pin("TRIG"), b.at("PB2"));
    b.c.connect(us.pin("ECHO"), b.at("PB1"));
    const auto r = b.run(kLibrary + "atmega328p/exemplos/distancia.hex", 0.9, [&](double t) {
        b.live["vlive_us1"] = t < 0.3 ? 7.0 : t < 0.6 ? 153.0 : 405.0;
    });
    REQUIRE(r.ok());
    INFO(b.serial);
    const auto cm = numbers(b.serial, "distancia:");
    REQUIRE(cm.size() >= 6);
    for (double x : cm) CHECK((x == 7.0 || x == 153.0));
    CHECK(cm.front() == 7.0);
    CHECK(cm.back() == 153.0);
    CHECK(b.count("nada na frente") >= 2);
    CHECK(b.count("sem resposta") == 0);
}

TEST_CASE("A sensor without its supply does not answer, and says why", "[modules][circuit][avr]") {
    Bench b;
    auto& v = b.supply("V1", 5.0);
    auto& low = b.supply("V2", 3.3);
    b.addChip(atmega328pDefinition(), "VCC", v.pin("+"));
    auto& us = b.part("hcsr04", "US1");
    b.c.connect(us.pin("VCC"), low.pin("+"));
    b.c.connect(us.pin("GND"), b.gnd.pin(0));
    b.c.connect(us.pin("TRIG"), b.at("PB2"));
    b.c.connect(us.pin("ECHO"), b.at("PB1"));
    const auto r = b.run(kLibrary + "atmega328p/exemplos/distancia.hex", 0.4);
    INFO(b.serial);
    CHECK(b.count("sem resposta") >= 3);
    CHECK(r.diagnostics.contains(DiagCode::SensorUnpowered));
}

TEST_CASE("ATmega328P reads the DHT11 and writes on the LCD", "[modules][circuit][avr]") {
    Bench b;
    auto& v = b.supply("V1", 5.0);
    b.addChip(atmega328pDefinition(), "VCC", v.pin("+"));
    auto& dht = b.part("dht11", "DHT1");
    b.c.connect(dht.pin("VCC"), v.pin("+"));
    b.c.connect(dht.pin("GND"), b.gnd.pin(0));
    b.c.connect(dht.pin("DATA"), b.at("PB1"));
    auto& lcd = b.part("lcd1602i2c", "LCD1");
    b.c.connect(lcd.pin("VCC"), v.pin("+"));
    b.c.connect(lcd.pin("GND"), b.gnd.pin(0));
    b.c.connect(lcd.pin("SDA"), b.at("PC4"));
    b.c.connect(lcd.pin("SCL"), b.at("PC5"));
    const auto r = b.run(kLibrary + "atmega328p/exemplos/dht11-lcd.hex", 2.9, [&](double t) {
        b.live["vlive_dht1"] = t < 1.8 ? 25.0 : 37.0;
        b.live["vlive_dht1_1"] = 85.0;
    });
    REQUIRE(r.ok());
    REQUIRE(r.displays.at("LCD1").text.size() == 2);
    CHECK(r.displays.at("LCD1").text[0].find("Temp.:   37") == 0);
    CHECK(r.displays.at("LCD1").text[1].find("Umidade: 85 %") == 0);
}

TEST_CASE("ATmega328P and the keypad: each key once, and the password", "[modules][circuit][avr]") {
    Bench b;
    auto& v = b.supply("V1", 5.0);
    b.addChip(atmega328pDefinition(), "VCC", v.pin("+"));
    auto& pad = b.part("keypad4x4", "KP1");
    const char* pins[] = {"PC3", "PC2", "PC1", "PC0", "PB4", "PB3", "PB2", "PB1"};
    for (int i = 0; i < 8; ++i) b.c.connect(pad.pin(i), b.at(pins[i]));
    const std::string typed = "123*456789ABCD0#1234#";
    const auto r = b.run(kLibrary + "atmega328p/exemplos/teclado-senha.hex", 0.1 * double(typed.size()) + 0.15, [&](double t) {
        const int n = int((t - 0.05) / 0.1);
        const bool down = t > 0.05 && n < int(typed.size()) && t - 0.05 - 0.1 * n < 0.06;
        for (int i = 0; i < 16; ++i)
            b.live[Component::liveSourceName("vlive_kp1", size_t(i))] = down && keypadLabels()[size_t(i)][0] == typed[size_t(n)];
    });
    REQUIRE(r.ok());
    std::string keys = b.serial;
    for (const std::string word : {"Digite a senha e aperte #", " senha certa", " senha errada", " apagado", "\r", "\n"})
        for (size_t at; (at = keys.find(word)) != std::string::npos;) keys.erase(at, word.size());
    INFO(b.serial);
    CHECK(keys == typed);
    CHECK(b.count("senha errada") == 1);
    CHECK(b.count("senha certa") == 1);
}

TEST_CASE("ESP32 with both sensors, ECHO through a divider", "[modules][circuit][esp32]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
    Bench b;
    sensorsOnEsp(b);
    auto& us = b.part("hcsr04", "US1");
    us.setParameter("distance", 50.0);
    auto& dht = b.part("dht11", "DHT1");
    auto& r1 = b.c.add<Resistor>("R1", 1e3);
    auto& r2 = b.c.add<Resistor>("R2", 2e3);
    b.c.connect(us.pin("VCC"), b.at("VIN"));
    b.c.connect(us.pin("GND"), b.gnd.pin(0));
    b.c.connect(us.pin("TRIG"), b.at("GPIO5"));
    b.c.connect(us.pin("ECHO"), r1.pin(0));
    b.c.connect(r1.pin(1), b.at("GPIO17"));
    b.c.connect(r2.pin(0), b.at("GPIO17"));
    b.c.connect(r2.pin(1), b.gnd.pin(0));
    b.c.connect(dht.pin("VCC"), b.at("VCC"));
    b.c.connect(dht.pin("GND"), b.gnd.pin(0));
    b.c.connect(dht.pin("DATA"), b.at("GPIO4"));
    const auto r = b.run(kLibrary + "placa-esp32/exemplos/sensores.bin", 2.6);
    REQUIRE(r.ok());
    INFO(b.serial);
    const auto cm = numbers(b.serial, "distancia:");
    REQUIRE(cm.size() >= 3);
    for (double x : cm) CHECK(x == Approx(50.0).margin(0.2));
    CHECK(numbers(b.serial, "temperatura:").back() == 25.0);
    CHECK(numbers(b.serial, "umidade:").back() == 60.0);
    CHECK(b.count("sem resposta") == 0);
    CHECK_FALSE(r.diagnostics.contains(DiagCode::McuOvervoltage));
}

// Any other program: SIMC_ESP32_PROGRAM with a DHT11 on GPIO4 and the keypad on
// GPIO 13 12 14 27 (rows) and 26 25 33 32 (columns).
TEST_CASE("ESP32 with a program from outside", "[.][modules][outside]") {
    const char* program = std::getenv("SIMC_ESP32_PROGRAM");
    if (!program) SKIP("SIMC_ESP32_PROGRAM");
    Bench b;
    sensorsOnEsp(b);
    auto& dht = b.part("dht11", "DHT1");
    b.c.connect(dht.pin("VCC"), b.at("VCC"));
    b.c.connect(dht.pin("GND"), b.gnd.pin(0));
    b.c.connect(dht.pin("DATA"), b.at("GPIO4"));
    auto& pad = b.part("keypad4x4", "KP1");
    const char* pins[] = {"GPIO13", "GPIO12", "GPIO14", "GPIO27", "GPIO26", "GPIO25", "GPIO33", "GPIO32"};
    for (int i = 0; i < 8; ++i) b.c.connect(pad.pin(i), b.at(pins[i]));
    const auto r = b.run(program, 5.0, [&](double t) {
        for (int i = 0; i < 16; ++i) b.live[Component::liveSourceName("vlive_kp1", size_t(i))] = t > 1 + 0.2 * i && t < 1.1 + 0.2 * i;
    });
    WARN(b.serial);
    CHECK(b.count("key ") == 16);
    CHECK(b.count("t=25 h=60") == 2);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The ESP32 (docs/esp32-qemu.md). The tests that run the chip need the
// simulator that "make esp32" builds; without it they are skipped.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "simc/core/BoxPart.h"
#include "simc/core/Circuit.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Sources.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/Esp32Image.h"
#include "simc/mcu/QemuBackend.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>

using namespace simc;
namespace fs = std::filesystem;

namespace {

const std::string kLibrary = std::string(SIMC_SOURCE_DIR) + "/data/biblioteca-basica/";
const std::string kBlink = kLibrary + "esp32-wroom-32/exemplos/pisca-led.bin";
const std::string kButton = kLibrary + "esp32-wroom-32/exemplos/botao-led.bin";
const std::string kC3Blink = kLibrary + "esp32-c3-wroom-02/exemplos/pisca-led.bin";
const std::string kC3Button = kLibrary + "placa-esp32-c3/exemplos/botao-rgb.bin";
const std::string kC3Mini = kLibrary + "placa-esp32-c3-mini/exemplos/pisca-led.bin";
const std::string kS3Blink = kLibrary + "esp32-s3-wroom-1/exemplos/pisca-led.bin";
const std::string kS3Pot = kLibrary + "placa-esp32-s3/exemplos/pot-rgb.bin";
const std::string kPot = kLibrary + "placa-esp32/exemplos/pot-pwm.bin";

// The build folder of an ESP-IDF 5.5 project (main.c beside it).
const std::string kIdfBlink = std::string(SIMC_SOURCE_DIR) + "/tests/data/esp-idf-blink/blink.bin";

#define NEEDS_SIMULATOR() \
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32")

const mcu::EspChip& kClassic = *mcu::espChip("esp32");

using Bytes = std::vector<uint8_t>;

Bytes read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(in), {});
}

void write(const fs::path& p, const Bytes& b, size_t from, size_t to) {
    std::ofstream out(p, std::ios::binary);
    out.write(reinterpret_cast<const char*>(b.data()) + from, std::streamsize(to - from));
}

struct TempFolder {
    fs::path path;
    TempFolder() {
        std::string name = (fs::temp_directory_path() / "simc-esp32-test-XXXXXX").string();
        path = ::mkdtemp(name.data());
    }
    ~TempFolder() { fs::remove_all(path); }
};

// A chip or board wired to a supply; the test adds the rest.
struct Rig {
    Circuit circuit;
    BoxPart* u = nullptr;
    Ground* gnd = nullptr;

    Rig(BoxDefinition def, const std::string& supplyTarget, double volts) {
        u = &circuit.add<BoxPart>("U1", std::move(def));
        gnd = &circuit.add<Ground>();
        source("V1", supplyTarget, volts);
        circuit.connect(pin("GND"), gnd->pin(0));
    }
    PinRef pin(const std::string& target) {
        const auto& pins = u->definition().pins;
        const auto it = std::find_if(pins.begin(), pins.end(), [&](const BoxPinDef& p) { return p.target == target; });
        REQUIRE(it != pins.end());
        return u->pin(int(it - pins.begin()));
    }
    void source(const std::string& name, const std::string& target, double volts) {
        auto& v = circuit.add<VoltageSource>(name, DcWave{volts});
        circuit.connect(v.pin("+"), pin(target));
        circuit.connect(v.pin("-"), gnd->pin(0));
    }
    void led(const std::string& target) {
        auto& r = circuit.add<Resistor>("R1", 100.0);
        auto& d = circuit.add<Diode>("D1", Diode::Style::Led);
        circuit.connect(pin(target), r.pin("1"));
        circuit.connect(r.pin("2"), d.pin("A"));
        circuit.connect(d.pin("K"), gnd->pin(0));
        circuit.setNetLabel(r.pin("1"), "saida");
        circuit.setNetLabel(r.pin("2"), "led");
    }
    SimulationResult run(const std::string& program, double stop) {
        std::string error;
        auto backend = mcu::createBackend(u->definition().chip, 0, program, error);
        INFO(error);
        REQUIRE(backend);
        return run(std::move(backend), stop);
    }
    SimulationResult run(std::unique_ptr<mcu::McuBackend> backend, double stop) {
        Diagnostics diag;
        const double step = u->definition().syncStep;
        TranAnalysis tran = TranAnalysis::fromSamples(stop, 2000);
        tran.maxStep = 20 * step;
        markOpenPins(circuit, circuit.resolveNets(diag));
        const Netlist nl = NetlistGenerator::generate(circuit, tran, diag, u->definition().chip);
        std::vector<std::string> nodes;
        for (int i = 0; i < u->pinCount(); ++i) nodes.push_back(nl.nets.netOf(u->pin(i)));
        McuCoSim cosim(step);
        cosim.addChip(*u, nodes, std::move(backend));
        SimulationResult r = NgspiceEngine::instance().run(nl, {}, &cosim);
        REQUIRE(r.ok());
        return r;
    }
};

// Time average of a voltage from t0 on.
double average(const SimulationResult& r, const std::string& net, double t0) {
    const auto& t = r.find("time")->real;
    const auto& v = r.voltage(net)->real;
    double area = 0, time = 0;
    for (size_t i = 1; i < t.size(); ++i) {
        if (t[i - 1] < t0) continue;
        area += (v[i] + v[i - 1]) / 2 * (t[i] - t[i - 1]);
        time += t[i] - t[i - 1];
    }
    return area / time;
}

} // namespace

TEST_CASE("ESP32 program: the parts of a build give the same flash as the merged file", "[esp32]") {
    const Bytes merged = read(kBlink);
    REQUIRE(merged.size() > 0x10000);
    Bytes whole;
    std::string error;
    REQUIRE(mcu::buildEsp32Flash(kClassic, kBlink, whole, error));
    CHECK(whole.size() == 4 * 1024 * 1024);
    CHECK(std::equal(merged.begin(), merged.end(), whole.begin()));

    // Arduino names: sketch.ino.bin, .bootloader.bin and .partitions.bin.
    TempFolder dir;
    const fs::path app = dir.path / "pisca.ino.bin";
    write(app, merged, 0x10000, merged.size());
    Bytes built;
    CHECK_FALSE(mcu::buildEsp32Flash(kClassic, app.string(), built, error));
    CHECK(error.find("bootloader") != std::string::npos);
    write(dir.path / "pisca.ino.bootloader.bin", merged, 0x1000, 0x8000);
    write(dir.path / "pisca.ino.partitions.bin", merged, 0x8000, 0x8C00);
    error.clear();
    REQUIRE(mcu::buildEsp32Flash(kClassic, app.string(), built, error));
    CHECK(std::equal(whole.begin() + 0x1000, whole.begin() + 0x8C00, built.begin() + 0x1000));
    CHECK(std::equal(whole.begin() + 0x10000, whole.end(), built.begin() + 0x10000));
}

TEST_CASE("ESP32 program: wrong files are refused with the reason", "[esp32]") {
    Bytes flash;
    std::string error;
    CHECK_FALSE(mcu::buildEsp32Flash(kClassic, "/nao/existe.bin", flash, error));
    CHECK(!error.empty());
    CHECK_FALSE(mcu::buildEsp32Flash(kClassic, kLibrary + "atmega328p/exemplos/pisca-led.hex", flash, error));
    CHECK(!error.empty());
    // The same program marked as compiled for the ESP32-S3.
    Bytes other = read(kBlink);
    other[0x1000 + 12] = 9;
    other[0x10000 + 12] = 9;
    TempFolder dir;
    write(dir.path / "s3.bin", other, 0, other.size());
    CHECK_FALSE(mcu::buildEsp32Flash(kClassic, (dir.path / "s3.bin").string(), flash, error));
    CHECK(error.find("ESP32-S3") != std::string::npos);
}

TEST_CASE("ESP32 pins: module and board", "[esp32]") {
    const BoxDefinition module = chipDefinition("esp32"), board = esp32BoardDefinition();
    CHECK(module.pins.size() == 38);
    CHECK(board.pins.size() == 38);
    const std::vector<std::string> io26 = mcuIoPins("esp32");
    CHECK(io26.size() == 26);
    for (const BoxDefinition* d : {&module, &board})
        for (const auto& io : io26)
            CHECK(std::count_if(d->pins.begin(), d->pins.end(), [&](const BoxPinDef& p) { return p.target == io; }) == 1);
    // The program sets the clock: the part does not offer it.
    const BoxPart part("U1", module);
    for (const auto& p : part.parameters()) CHECK(p.key != "clock");
}

TEST_CASE("ESP32 in QEMU: the blink program toggles GPIO2 every 250 ms", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    mcu::QemuBackend chip(kClassic);
    std::string error;
    const bool loaded = chip.load(kBlink, error);
    INFO(error);
    REQUIRE(loaded);
    auto edges = [&] {
        std::vector<double> times;
        bool last = false;
        while (chip.time() < 1.2) {
            REQUIRE(chip.runFor(50e-6));
            const mcu::PinState p = chip.pins()[2];
            if ((p.output && p.high) != last) times.push_back(chip.time());
            last = p.output && p.high;
        }
        return times;
    };
    const auto first = edges();
    REQUIRE(first.size() >= 3);
    CHECK(first[1] - first[0] == Catch::Approx(0.25).margin(1e-3));
    CHECK(first[2] - first[1] == Catch::Approx(0.25).margin(1e-3));
    CHECK(chip.serialRead().find("ESP32 ligado") != std::string::npos);
    // After a reset the program starts again, at the same times (one step apart at
    // most: the two cores and the flash do not always meet in the same order).
    chip.reset();
    CHECK(chip.time() < 1e-3);
    const auto again = edges();
    REQUIRE(again.size() == first.size());
    CHECK(again[0] == Catch::Approx(first[0]).margin(1e-3));
}

TEST_CASE("ESP32 module blinks an LED in the circuit", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    Rig rig(chipDefinition("esp32"), "VCC", 3.3);
    rig.led("GPIO2");
    const SimulationResult r = rig.run(kBlink, 1.2);
    const auto& t = r.find("time")->real;
    const auto& v = r.voltage("led")->real;
    std::vector<double> edges;
    for (size_t i = 1; i < t.size(); ++i)
        if ((v[i] > 1.2) != (v[i - 1] > 1.2)) edges.push_back(t[i]);
    REQUIRE(edges.size() >= 3);
    CHECK(edges[2] - edges[1] == Catch::Approx(0.25).margin(2e-3));
    CHECK(*std::max_element(v.begin(), v.end()) > 1.6);
    CHECK(r.serial.at("U1").find("aceso") != std::string::npos);
    CHECK_FALSE(r.diagnostics.contains(DiagCode::McuOvervoltage));
    CHECK_FALSE(r.diagnostics.contains(DiagCode::McuStopped));
}

TEST_CASE("ESP32 board runs a program built with ESP-IDF, once it has power", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    Rig rig(esp32BoardDefinition(), "VIN", 5.0);
    rig.led("GPIO17");
    const SimulationResult r = rig.run(kIdfBlink, 2.6);
    const auto& t = r.find("time")->real;
    const auto& v = r.voltage("led")->real;
    std::vector<double> edges;
    for (size_t i = 1; i < t.size(); ++i)
        if ((v[i] > 1.2) != (v[i - 1] > 1.2)) edges.push_back(t[i]);
    REQUIRE(edges.size() >= 3);
    CHECK(edges[1] - edges[0] == Catch::Approx(1.0).margin(5e-3));
    CHECK(edges[2] - edges[1] == Catch::Approx(1.0).margin(5e-3));
    CHECK(r.serial.at("U1").find("LED ON") != std::string::npos);
    CHECK(r.serial.at("U1").find("LED OFF") != std::string::npos);
    CHECK_FALSE(r.diagnostics.contains(DiagCode::McuUnpowered));
}

TEST_CASE("ESP32 board: the supply pin left open is a warning", "[esp32]") {
    for (const char* wired : {"", "VIN", "VCC"}) {
        INFO(wired);
        Circuit c;
        auto& u = c.add<BoxPart>("U1", esp32BoardDefinition());
        auto& gnd = c.add<Ground>();
        auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
        c.connect(v.pin("-"), gnd.pin(0));
        const auto& pins = u.definition().pins;
        bool ground = false;
        for (size_t i = 0; i < pins.size(); ++i) {
            if (pins[i].target == "GND" && !ground) c.connect(u.pin(int(i)), gnd.pin(0)), ground = true;
            if (pins[i].target == wired) c.connect(u.pin(int(i)), v.pin("+"));
        }
        Diagnostics d;
        c.resolveNets(d);
        const bool warned = std::any_of(d.items().begin(), d.items().end(), [](const Diagnostic& x) {
            return x.code == DiagCode::UnconnectedPin && x.subject == "U1" && x.detail == "5V";
        });
        CHECK(warned == std::string(wired).empty());
        CHECK(u.supplyNeeded().substr(u.supplyNeeded().find('|')) == "|5|5V");
    }
}

TEST_CASE("ESP32 reads a button with the internal pull-up", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    for (const bool pressed : {false, true}) {
        Rig rig(chipDefinition("esp32"), "VCC", 3.3);
        rig.led("GPIO2");
        auto& button = rig.circuit.add<Resistor>("RB", pressed ? 0.01 : 1e9);
        rig.circuit.connect(rig.pin("GPIO4"), button.pin("1"));
        rig.circuit.connect(button.pin("2"), rig.gnd->pin(0));
        rig.circuit.setNetLabel(button.pin("1"), "botao");
        const SimulationResult r = rig.run(kButton, 0.6);
        CHECK((r.voltage("led")->real.back() > 1.5) == pressed);
        CHECK(r.voltage("botao")->real.back() == Catch::Approx(pressed ? 0.0 : 3.3).margin(0.05));
    }
}

TEST_CASE("ESP32 board on 5 V: the potentiometer sets the PWM", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    for (const double volts : {0.8, 1.65, 2.5}) {
        INFO(volts);
        Rig rig(esp32BoardDefinition(), "VIN", 5.0);
        auto& load = rig.circuit.add<Resistor>("RL", 10e3);
        rig.circuit.connect(rig.pin("GPIO2"), load.pin("1"));
        rig.circuit.connect(load.pin("2"), rig.gnd->pin(0));
        rig.circuit.setNetLabel(load.pin("1"), "saida");
        rig.source("VP", "GPIO34", volts);
        const SimulationResult r = rig.run(kPot, 0.8);
        // The ADC of the ESP32 is not perfectly linear, as in the real chip.
        CHECK(average(r, "saida", 0.6) == Catch::Approx(volts).margin(0.3));
        CHECK(*std::max_element(r.voltage("saida")->real.begin(), r.voltage("saida")->real.end()) ==
              Catch::Approx(3.3).margin(0.1));
    }
}

TEST_CASE("ESP32: too much voltage is a warning, never a block", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    auto detail = [](const SimulationResult& r) {
        for (const auto& d : r.diagnostics.items())
            if (d.code == DiagCode::McuOvervoltage) return d.detail;
        return std::string();
    };
    Rig five(chipDefinition("esp32"), "VCC", 5.0);
    five.led("GPIO2");
    CHECK(detail(five.run(kBlink, 0.05)) == "VCC|5|3.6");
    Rig pin(chipDefinition("esp32"), "VCC", 3.3);
    pin.led("GPIO2");
    pin.source("VX", "GPIO4", 5.0);
    CHECK(detail(pin.run(kBlink, 0.05)) == "GPIO4|5|3.6");
    Rig low(chipDefinition("esp32"), "VCC", 1.5);
    low.led("GPIO2");
    CHECK(low.run(kBlink, 0.05).diagnostics.contains(DiagCode::McuUnpowered));
}

TEST_CASE("ESP32-C3 and ESP32-S3 programs: accepted only by their own chip", "[esp32]") {
    const std::map<std::string, std::string> programs{{"esp32", kBlink}, {"esp32c3", kC3Blink}, {"esp32s3", kS3Blink}};
    for (const auto& chip : mcu::espChips())
        for (const auto& [id, program] : programs) {
            INFO(chip.id << " <- " << id);
            Bytes flash;
            std::string error;
            CHECK(mcu::buildEsp32Flash(chip, program, flash, error) == (id == chip.id));
            if (id == chip.id) continue;
            // It says which chip the program is for and which board to choose.
            CHECK(error.find(mcu::espChip(id)->label) != std::string::npos);
            CHECK(error.find(chip.board) != std::string::npos);
        }
    // Program, bootloader and partitions in separate files: the bootloader
    // of these chips goes at the very start of the flash.
    const Bytes merged = read(kC3Blink);
    TempFolder dir;
    write(dir.path / "a.ino.bin", merged, 0x10000, merged.size());
    write(dir.path / "a.ino.bootloader.bin", merged, 0, 0x8000);
    write(dir.path / "a.ino.partitions.bin", merged, 0x8000, 0x8C00);
    Bytes built;
    std::string error;
    REQUIRE(mcu::buildEsp32Flash(*mcu::espChip("esp32c3"), (dir.path / "a.ino.bin").string(), built, error));
    CHECK(std::equal(merged.begin(), merged.begin() + 0x8C00, built.begin()));
}

TEST_CASE("ESP32 family: every pin of the modules and boards exists in the chip", "[esp32]") {
    CHECK(mcuIoPins("esp32c3").size() == 15);
    CHECK(mcuIoPins("esp32s3").size() == 36);
    std::vector<BoxDefinition> all;
    for (const auto& c : supportedChips())
        if (c.esp) all.push_back(chipDefinition(c.id));
    CHECK(all.size() == mcu::espChips().size());
    for (const auto& b : readyBoards())
        if (chipInfo(boardDefinition(b).chip)->esp) all.push_back(boardDefinition(b));
    for (const auto& d : all) {
        INFO(d.title << " " << d.subtitle);
        for (const auto& check : checkBox(d)) {
            INFO(int(check.code) << " " << check.detail);
            CHECK((check.ok || check.code == BoxCheck::FootprintMissing));
        }
        const auto& io = mcuIoPins(d.chip);
        if (!d.boardLed.empty()) CHECK(std::count(io.begin(), io.end(), d.boardLed) == 1);
    }
    // The modules bring out every I/O pin, and so do the boards made for them.
    for (const char* chip : {"esp32c3", "esp32s3"})
        for (const BoxDefinition& d : {chipDefinition(chip), boardDefinition(boardOf(chip))})
            for (const std::string& io : mcuIoPins(d.chip)) {
                INFO(d.title << " " << io);
                CHECK(std::count_if(d.pins.begin(), d.pins.end(), [&](const BoxPinDef& p) { return p.target == io; }) == 1);
            }
    CHECK(boardDefinition("placa-esp32-30").pins.size() == 30);
    CHECK(boardDefinition("placa-esp32-c3").pins.size() == 30);
    CHECK(boardDefinition("placa-esp32-c3-mini").pins.size() == 16);
    CHECK(boardDefinition("placa-esp32-s3").pins.size() == 44);
}

TEST_CASE("ESP32-C3 and ESP32-S3 modules blink an LED in the circuit", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    struct Case {
        std::string chip, pin, program;
    };
    const Case c = GENERATE(Case{"esp32c3", "GPIO8", kC3Blink}, Case{"esp32s3", "GPIO2", kS3Blink});
    INFO(c.chip);
    Rig rig(chipDefinition(c.chip), "VCC", 3.3);
    rig.led(c.pin);
    const SimulationResult r = rig.run(c.program, 1.0);
    const auto& t = r.find("time")->real;
    const auto& v = r.voltage("led")->real;
    std::vector<double> edges;
    for (size_t i = 1; i < t.size(); ++i)
        if ((v[i] > 1.2) != (v[i - 1] > 1.2)) edges.push_back(t[i]);
    REQUIRE(edges.size() >= 3);
    CHECK(edges[2] - edges[1] == Catch::Approx(0.25).margin(2e-3));
    CHECK(r.serial.at("U1").find("aceso") != std::string::npos);
    CHECK(r.diagnostics.items().empty());
}

TEST_CASE("ESP32-C3 board: the button changes the colour of the RGB LED", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    for (const bool pressed : {false, true}) {
        Rig rig(boardDefinition("placa-esp32-c3"), "VIN", 5.0);
        auto& button = rig.circuit.add<Resistor>("RB", pressed ? 0.01 : 1e9);
        rig.circuit.connect(rig.pin("GPIO4"), button.pin("1"));
        rig.circuit.connect(button.pin("2"), rig.gnd->pin(0));
        const SimulationResult r = rig.run(kC3Button, 0.4);
        CHECK(r.serial.at("U1").find(pressed ? "verde" : "vermelho") != std::string::npos);
        CHECK(int(r.extras.at(McuCoSim::colourName("U1"))) == (pressed ? 0x003C00 : 0x3C0000));
    }
}

TEST_CASE("ESP32-C3 mini board: its LED lights with the pin low", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    Rig rig(boardDefinition("placa-esp32-c3-mini"), "VIN", 5.0);
    auto& probe = rig.circuit.add<Resistor>("RP", 1e6);
    rig.circuit.connect(rig.pin("GPIO8"), probe.pin("1"));
    rig.circuit.connect(probe.pin("2"), rig.gnd->pin(0));
    rig.circuit.setNetLabel(probe.pin("1"), "led");
    const SimulationResult r = rig.run(kC3Mini, 0.9);
    const auto& v = r.voltage("led")->real;
    CHECK(*std::min_element(v.begin(), v.end()) < 0.2);
    CHECK(*std::max_element(v.begin(), v.end()) > 3.0);
    // Dark while the pin is an input: the LED pulls it up, not down.
    CHECK(v[v.size() / 100] > 1.0);
}

TEST_CASE("Boards: wiring one of the GND pins is enough", "[esp32]") {
    const BoxDefinition board = boardDefinition("placa-esp32-c3");
    std::vector<int> gnd;
    for (size_t i = 0; i < board.pins.size(); ++i)
        if (board.pins[i].target == "GND") gnd.push_back(int(i));
    REQUIRE(gnd.size() > 2);
    for (const int used : {-1, gnd.front(), gnd.back()}) {
        Circuit circuit;
        auto& u = circuit.add<BoxPart>("U1", board);
        auto& g = circuit.add<Ground>();
        auto& r = circuit.add<Resistor>("R1", 1e3);
        circuit.connect(r.pin("1"), g.pin(0));
        circuit.connect(r.pin("2"), used < 0 ? g.pin(0) : u.pin(used));
        Diagnostics diag;
        circuit.resolveNets(diag);
        const auto& items = diag.items(); // the supply is open here, and has its own warning
        CHECK(std::any_of(items.begin(), items.end(), [](const Diagnostic& d) {
                  return d.code == DiagCode::UnconnectedPin && d.subject == "U1" && d.detail == "GND";
              }) == (used < 0));
    }
}

TEST_CASE("ESP32-S3 board: the potentiometer chooses the colour", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    // A third and two thirds of the way: green and blue.
    for (const auto& [volts, shift] : std::map<double, int>{{0.05, 16}, {1.1, 8}, {2.2, 0}}) {
        INFO(volts);
        Rig rig(boardDefinition("placa-esp32-s3"), "VIN", 5.0);
        rig.source("VP", "GPIO4", volts);
        const SimulationResult r = rig.run(kS3Pot, 0.4);
        const int colour = int(r.extras.at(McuCoSim::colourName("U1")));
        for (const int s : {16, 8, 0}) CHECK((((colour >> s) & 255) > 180) == (s == shift));
    }
}

TEST_CASE("ESP32 in QEMU: the instant of an edge is finer than the step", "[esp32][qemu]") {
    NEEDS_SIMULATOR();
    mcu::QemuBackend chip(*mcu::espChip("esp32c3"));
    std::string error;
    REQUIRE(chip.load(kC3Blink, error));
    std::vector<double> times;
    bool last = false;
    while (times.size() < 3 && chip.time() < 1.5) {
        const double start = chip.time();
        REQUIRE(chip.runFor(1e-3));
        const mcu::PinState p = chip.pins()[8];
        if ((p.output && p.high) != last) {
            CHECK(p.edge > 0);
            times.push_back(start + p.edge);
        }
        last = p.output && p.high;
    }
    REQUIRE(times.size() == 3);
    // The timer of the operating system wakes the program every 250 ms.
    CHECK(times[2] - times[1] == Catch::Approx(0.25).margin(1e-4));
}

namespace {
// A chip whose program asks for a radio.
struct RadioChip : mcu::McuBackend {
    bool load(const std::string&, std::string&) override { return true; }
    void reset() override {}
    bool runFor(double s) override { return (time_ += s) > 0; }
    double time() const override { return time_; }
    std::vector<mcu::PinState> pins() const override { return {}; }
    void setInput(const std::string&, bool) override {}
    void setAnalog(int, double) override {}
    void setSupply(double, double) override {}
    void serialWrite(const std::string&) override {}
    std::string serialRead() override { return {}; }
    bool needsRadio() const override { return true; }
    double time_ = 0;
};
} // namespace

TEST_CASE("ESP32-S3: a program that turns on the Wi-Fi gets a warning", "[esp32]") {
    Rig rig(chipDefinition("esp32s3"), "VCC", 3.3);
    const SimulationResult r = rig.run(std::make_unique<RadioChip>(), 0.01);
    REQUIRE(r.diagnostics.contains(DiagCode::McuNoRadio));
    CHECK(r.extras.count(McuCoSim::radioName("U1")) == 1);
}

TEST_CASE("ESP32-C3 with a simulator built before it existed: says to build again", "[esp32]") {
    TempFolder dir;
    fs::create_directories(dir.path / "rom");
    for (const char* f : {"qemu-system-xtensa", "rom/esp32-v3-rom.bin"}) std::ofstream(dir.path / f) << "x";
    const char* before = std::getenv("SIMC_QEMU_ESP32");
    const std::string keep = before ? before : "";
    ::setenv("SIMC_QEMU_ESP32", dir.path.c_str(), 1);
    std::string error;
    CHECK(mcu::createBackend("esp32c3", 0, kC3Blink, error) == nullptr);
    before ? ::setenv("SIMC_QEMU_ESP32", keep.c_str(), 1) : ::unsetenv("SIMC_QEMU_ESP32");
    CHECK(error.find("make esp32") != std::string::npos);
    CHECK(error.find("ESP32-C3") != std::string::npos);
}

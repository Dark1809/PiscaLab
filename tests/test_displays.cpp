// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Displays: what a program sends is what the screen shows.
#include "simc/core/BoxPart.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Netlist.h"
#include "simc/core/Schematic.h"
#include "simc/displays/CharLcd.h"
#include "simc/displays/OledPanel.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/QemuBackend.h"
#include "simc/displays/CharLcd.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"
#include "../src/ui/Examples.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>

using namespace simc;

namespace {

const std::filesystem::path kPrograms =
    std::filesystem::path(SIMC_SOURCE_DIR) / "data" / "biblioteca-basica" / "atmega328p" / "exemplos";

// Runs a drawing with chips for `stop` seconds.
SimulationResult run(const Schematic& s, double stop) {
    auto built = s.buildCircuit();
    TranAnalysis tran;
    tran.stop = stop;
    tran.step = stop / 200;
    tran.maxStep = 1e-3;
    Diagnostics diag;
    const Netlist nl = NetlistGenerator::generate(*built.circuit, tran, diag);
    double step = 50e-6;
    for (const auto& c : built.circuit->components())
        if (const auto* box = dynamic_cast<const BoxPart*>(c.get()); box && box->isMicrocontroller()) step = std::min(step, box->definition().syncStep);
    McuCoSim cosim(step);
    for (const auto& c : built.circuit->components()) {
        std::vector<std::string> nodes;
        for (int i = 0; i < c->pinCount(); ++i) nodes.push_back(nl.nets.netOf(c->pin(i)));
        if (isDisplayKind(c->kindId())) cosim.addDisplay(*c, nodes);
        const auto* box = dynamic_cast<const BoxPart*>(c.get());
        if (!box || !box->isMicrocontroller()) continue;
        std::string error;
        auto backend = mcu::createBackend(box->definition().chip, box->definition().clock, box->definition().program, error);
        INFO(error);
        REQUIRE(backend);
        cosim.addChip(*box, nodes, std::move(backend));
    }
    auto r = NgspiceEngine::instance().run(nl, {}, &cosim);
    INFO(r.log);
    REQUIRE(r.ok());
    return r;
}

std::string program(const char* name) { return (kPrograms / name).string(); }

Component& part(Schematic& s, const std::string& reference) {
    return *const_cast<Component*>(s.partByReference(reference)->component.get());
}

// Pins of the display that no wire reaches.
int loose(const Schematic& s, const std::string& reference) {
    const auto con = s.connectivity();
    const int id = s.partByReference(reference)->id;
    return int(std::count_if(con.unconnectedPins.begin(), con.unconnectedPins.end(), [&](const auto& p) { return p.first == id; }));
}

int lit(const DisplayFrame& f) { return int(std::count_if(f.dots.begin(), f.dots.end(), [](int d) { return d > 0; })); }

} // namespace

TEST_CASE("Text LCD: the program's text on both lines, and the contrast pin", "[displays]") {
    Schematic s = ui::Examples::lcdParallel(program("lcd-paralelo.hex"));
    CHECK(loose(s, "LCD1") == 0);
    auto r = run(s, 1.4);
    const auto f = r.displays.at("LCD1");
    REQUIRE(f.text.size() == 2);
    CHECK(f.text[0] == "Oi, PiscaLab!   ");
    CHECK(f.text[1] == "Tempo: 1 s      ");
    CHECK(f.contrast > 0.8);
    CHECK(f.ghost < 0.2);
    CHECK(f.backlight > 0.7);
    CHECK(r.diagnostics.items().empty());

    // Contrast turned away: the text is there but cannot be seen.
    part(s, "RV1").setParameter("position", 10.0);
    r = run(s, 0.2);
    CHECK(r.displays.at("LCD1").contrast < 0.1);
    CHECK(r.diagnostics.contains(DiagCode::DisplayNoContrast));
}

TEST_CASE("Text LCD with all 16 pins: 8 data wires, busy flag and text read back", "[displays]") {
    Schematic s = ui::Examples::lcdAllPins(program("lcd-16-pinos.hex"));
    CHECK(loose(s, "LCD1") == 0);
    // Twice: as the app does it, with the LCD driving its data pins in the
    // circuit too, and without.
    for (const bool live : {false, true}) {
        CAPTURE(live);
        if (live) part(s, "LCD1").setLiveSource("vlcd1");
        const auto r = run(s, 1.4);
        const auto f = r.displays.at("LCD1");
        REQUIRE(f.text.size() == 2);
        CHECK(f.text[0] == "16 pinos  01    ");
        CHECK(f.text[1] == "Lido:  pinos  01");
        CHECK(r.diagnostics.items().empty());
    }
}

TEST_CASE("Text LCD: every data wire matters, and what it answers when it is read", "[displays]") {
    displays::CharLcd lcd(20, 4);
    double t = 0.0;
    const auto pulse = [&](bool rs, std::uint8_t data) {
        t += 100e-6;
        lcd.bus(rs, false, true, data, t);
        lcd.bus(rs, false, false, data, t);
    };
    const auto read = [&](bool rs, double after) {
        t += after;
        lcd.bus(rs, true, true, 0xFF, t);
        const auto out = lcd.output();
        lcd.bus(rs, true, false, 0xFF, t);
        CHECK_FALSE(lcd.output());
        return int(out.value_or(0x100));
    };
    pulse(false, 0x38);
    pulse(false, 0x0C);
    pulse(false, 0x01);
    CHECK((read(false, 1e-3) & 0x80) != 0); // still clearing
    CHECK(read(false, 1e-3) == 0x00);
    for (int bit = 0; bit < 8; ++bit) pulse(true, std::uint8_t(1 << bit));
    CHECK((read(false, 10e-6) & 0x80) != 0);
    CHECK(read(false, 40e-6) == 0x08); // where the next letter goes
    pulse(false, 0x80);
    for (int bit = 0; bit < 8; ++bit) CHECK(read(true, 50e-6) == 1 << bit);
    // With 4 wires the answer comes in two halves on D7..D4.
    pulse(false, 0x28);
    pulse(false, 0x80);
    pulse(false, 0x20); // the second half of 0x82
    CHECK_FALSE(lcd.eightWires());
    CHECK((read(true, 50e-6) & 0xF0) == 0x00);
    CHECK((read(true, 50e-6) & 0xF0) == 0x40); // 1 << 2
}

TEST_CASE("Text LCD with RW high takes nothing, and the display says so", "[displays]") {
    Schematic s = ui::Examples::lcdAllPins(program("lcd-paralelo.hex")); // PB1 is RS there
    for (const auto& l : std::vector<NetLabel>(s.labels()))
        if (l.text == "RW") s.remove({ItemType::Label, l.id});
    const auto r = run(s, 1.3);
    CHECK(r.diagnostics.contains(DiagCode::DisplayOnlyReads));
}

TEST_CASE("Text LCD with the I2C adapter: text, drawn character and address", "[displays]") {
    Schematic s = ui::Examples::lcdI2c(program("lcd-i2c.hex"));
    CHECK(loose(s, "LCD1") == 0);
    auto r = run(s, 0.5);
    const auto f = r.displays.at("LCD1");
    REQUIRE(f.text.size() == 2);
    CHECK(f.text[0].substr(0, 15) == "LCD com 2 fios ");
    CHECK(f.backlight > 0.7);
    // The heart: its third row is full.
    CHECK(f.dots[size_t(2 * f.width + 15 * 6)] > 0);
    CHECK(f.dots[size_t(2 * f.width + 15 * 6 + 4)] > 0);
    CHECK(r.diagnostics.items().empty());

    part(s, "LCD1").setParameter("address", 1.0);
    r = run(s, 1.3);
    CHECK_FALSE(r.displays.at("LCD1").backlight < 0.1); // the adapter starts with the light on
    CHECK(r.displays.at("LCD1").text[0].find("LCD") == std::string::npos);
    REQUIRE(r.diagnostics.contains(DiagCode::DisplayWrongAddress));
    for (const auto& d : r.diagnostics.items())
        if (d.code == DiagCode::DisplayWrongAddress) CHECK(d.detail == "0x27|0x3F");
}

TEST_CASE("OLED: the picture of the program", "[displays]") {
    Schematic s = ui::Examples::oled(program("oled-i2c.hex"));
    CHECK(loose(s, "OLED1") == 0);
    const auto r = run(s, 0.3);
    const auto& f = r.displays.at("OLED1");
    REQUIRE(f.width == 128);
    REQUIRE(f.height == 64);
    // The frame around the ball, and the ball inside.
    CHECK(f.dots[size_t(12 * 128 + 64)] > 0);
    CHECK(f.dots[size_t(63 * 128 + 64)] > 0);
    CHECK(f.dots[size_t(40 * 128)] > 0);
    CHECK(f.dots[size_t(14 * 128 + 2)] == 0);
    CHECK(lit(f) > 450);
    CHECK(r.diagnostics.items().empty());
}

TEST_CASE("I2C made with plain pin writes: writes, reads and acknowledges (ATtiny85)", "[displays]") {
    Schematic s;
    auto chip = std::make_unique<BoxPart>("U1", chipDefinition("attiny85"));
    chip->setProgram(std::string(SIMC_SOURCE_DIR) + "/tests/data/oled-bitbang.hex");
    s.addPart(std::move(chip), {{0, 0}}); // PB0 (8,3), PB1 (8,1), PB2 (8,-1), VCC (8,-3), GND (-8,3)
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{8, -3}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-8, 3}});
    s.addPart(ComponentFactory::create("oled12864", "OLED1"), {{33, 18}}); // y = 7: GND 30, VCC 32, SCL 34, SDA 36
    s.addPart(ComponentFactory::create("ground", "GND"), {{30, 7}, 2});
    s.addPart(ComponentFactory::create("vterm", "VT2"), {{32, 7}});
    int scl = -1, sda = 3;
    SECTION("wired right") {}
    SECTION("SDA and SCL swapped") { std::swap(scl, sda); }
    s.addWire({{8, scl}, {34, scl}, {34, 7}});
    s.addWire({{8, sda}, {36, sda}, {36, 7}});
    s.addWire({{8, 1}, {20, 1}});
    s.addLabel({15, 1}, "ok");
    const auto r = run(s, 1.2);
    const auto& f = r.displays.at("OLED1");
    if (scl > 0) {
        CHECK(lit(f) == 0);
        CHECK(r.diagnostics.contains(DiagCode::DisplaySwappedWires));
        return;
    }
    CHECK(lit(f) == 4 * 128 + 8 * 7); // four full lines, and one column under them
    CHECK(f.dots[size_t(3 * 128 + 100)] > 0);
    CHECK(f.dots[size_t(60 * 128 + 5)] > 0);
    REQUIRE(r.voltage("ok") != nullptr);
    CHECK(r.voltage("ok")->real.back() > 4.5);
    CHECK(r.diagnostics.items().empty());
}

TEST_CASE("Four digits that take turns look lit together", "[displays]") {
    Schematic s = ui::Examples::sevenSegments(program("contador-7seg.hex"));
    CHECK(loose(s, "DS1") == 0);
    const auto r = run(s, 0.45); // shows 0004
    const auto& f = r.displays.at("DS1");
    REQUIRE(f.segments.size() == 32);
    const auto digit = [&](int d) {
        int bits = 0;
        for (int i = 0; i < 8; ++i) bits |= f.segments[size_t(d * 8 + i)] > 0.3 ? 1 << i : 0;
        return bits;
    };
    CHECK(digit(0) == 0x3F);
    CHECK(digit(1) == 0x3F);
    CHECK(digit(2) == 0x3F);
    CHECK(digit(3) == 0x66);
}

TEST_CASE("ESP32 with an OLED: seconds on the screen, and the address checked", "[displays][esp32]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("make esp32 was not run");
    const auto bin = kPrograms.parent_path().parent_path() / "placa-esp32" / "exemplos" / "oled-i2c.bin";
    Schematic s = ui::Examples::esp32Oled(bin.string());
    CHECK(loose(s, "OLED1") == 0);
    auto r = run(s, 1.4);
    const auto f = r.displays.at("OLED1");
    REQUIRE(f.width == 128);
    const auto dot = [&](int x, int y) { return f.dots[size_t(y * 128 + x)] > 0; };
    CHECK(dot(17, 3)); // the P of the title
    // Last digit: 1, only the two bars on the right.
    const int last = 16 + 26 * 3;
    CHECK(dot(last + 15, 30));
    CHECK(dot(last + 15, 50));
    CHECK_FALSE(dot(last + 8, 21));
    CHECK_FALSE(dot(last + 1, 30));
    CHECK(dot(16 + 8, 21)); // first digit: 0
    CHECK(r.diagnostics.items().empty());

    part(s, "OLED1").setParameter("address", 1.0);
    r = run(s, 1.8);
    CHECK(lit(r.displays.at("OLED1")) == 0);
    CHECK(r.diagnostics.contains(DiagCode::DisplayWrongAddress));
}

TEST_CASE("An ESP32 simulator from before the displays still runs, and the display says so", "[displays]") {
    namespace fs = std::filesystem;
    char folder[] = "/tmp/simc-old-qemu-XXXXXX";
    REQUIRE(mkdtemp(folder));
    fs::create_directories(fs::path(folder) / "rom");
    std::ofstream(fs::path(folder) / "rom" / "esp32-v3-rom.bin") << "x";
    std::ofstream(fs::path(folder) / "qemu-system-xtensa")
        << "#!/bin/sh\nt=0\necho 'simcircuito 1 esp32' >&3\necho 'pins 0 0 0 0 0' >&3\n"
           "while read -r c n rest <&3; do case $c in run) t=$((t+n)); echo \"pins $t 0 0 0 0\" >&3;; adc|uart) ;; *) exit 1;; esac; done\n";
    fs::permissions(fs::path(folder) / "qemu-system-xtensa", fs::perms::owner_all);
    const char* before = std::getenv("SIMC_QEMU_ESP32");
    const std::string saved = before ? before : "";
    setenv("SIMC_QEMU_ESP32", folder, 1);
    const auto bin = kPrograms.parent_path().parent_path() / "placa-esp32" / "exemplos" / "oled-i2c.bin";
    const auto r = run(ui::Examples::esp32Oled(bin.string()), 1.1);
    if (before) setenv("SIMC_QEMU_ESP32", saved.c_str(), 1);
    else unsetenv("SIMC_QEMU_ESP32");
    fs::remove_all(folder);
    CHECK(r.diagnostics.contains(DiagCode::DisplayOldSimulator));
}

TEST_CASE("Programs from outside: prints the screen", "[.][view]") {
    // PROGRAM; DISPLAY_KIND; for an ESP32 also BOARD and WIRES, as "SDA=GPIO21,SCL=GPIO22".
    const std::string file = std::getenv("PROGRAM"), kind = std::getenv("DISPLAY_KIND");
    Schematic s;
    if (const char* board = std::getenv("BOARD")) {
        const auto d = std::string(board) == "esp32" ? esp32BoardDefinition() : espBoardDefinition(board);
        auto chip = std::make_unique<BoxPart>("U1", d);
        chip->setProgram(file);
        const auto shape = boxShape(d);
        std::string wires = std::string(",") + std::getenv("WIRES") + ",";
        bool powered = false, grounded = false;
        for (size_t i = 0; i < d.pins.size(); ++i) {
            const std::string t = d.pins[i].target;
            if (const auto at = wires.find("=" + t + ","); at != std::string::npos)
                s.addLabel(shape.pins[i], wires.substr(wires.rfind(',', at) + 1, at - wires.rfind(',', at) - 1));
            if (t == "VIN" && !std::exchange(powered, true)) s.addPart(ComponentFactory::create("vterm", "VT1"), {shape.pins[i]});
            if (t == "GND" && !std::exchange(grounded, true)) s.addPart(ComponentFactory::create("ground", "GND"), {shape.pins[i]});
        }
        s.addPart(std::move(chip), {{0, 0}});
        int x = 60, n = 1;
        for (const char* k : {"oled12864", "lcd1602i2c", "lcd1602"}) {
            if (kind.find(k) == std::string::npos || (std::string(k) == "lcd1602" && kind.find("lcd1602i2c") != std::string::npos)) continue;
            auto part = ComponentFactory::create(k, "X" + std::to_string(n++));
            const auto shape2 = symbolShape(k);
            for (size_t i = 0; i < shape2.pins.size(); ++i) {
                const GridPoint at{x + shape2.pins[i].x, shape2.pins[i].y};
                const std::string name = part->pins()[i].name;
                if (name == "GND" || name == "VSS" || (name == "RW" && wires.find(",RW=") == std::string::npos) || name == "K" || name == "V0") s.addPart(ComponentFactory::create("ground", "GND"), {at});
                else if (name == "VCC" || name == "VDD" || name == "A") s.addPart(ComponentFactory::create("vterm", "V" + std::to_string(10 * n) + name), {at});
                else if (wires.find("," + name + "=") != std::string::npos) s.addLabel(at, name);
            }
            s.addPart(std::move(part), {{x, 0}});
            x += 60;
        }
    } else {
        s = kind == "lcd" ? ui::Examples::lcdParallel(file) : kind == "lcd16" ? ui::Examples::lcdAllPins(file) : kind == "seg" ? ui::Examples::sevenSegments(file) : kind == "i2c" ? ui::Examples::lcdI2c(file) : ui::Examples::oled(file);
    }
    const auto r = run(s, 2.0);
    for (const auto& [ref, text] : r.serial) std::printf("%s: %s\n", ref.c_str(), text.c_str());
    for (const auto& [ref, f] : r.displays) {
        std::string out;
        for (const auto& t : f.text) out += "|" + t + "|\n";
        if (f.text.empty())
            for (int y = 0; y < f.height; y += 2, out += '\n')
                for (int x = 0; x < f.width; ++x) {
                    const bool a = f.dots[size_t(y * f.width + x)], b = f.dots[size_t((y + 1) * f.width + x)];
                    out += a ? (b ? '#' : '^') : b ? '_' : ' ';
                }
        std::printf("%s", out.c_str());
    }
    for (const auto& d : r.diagnostics.items()) std::printf("warning %d %s %s\n", int(d.code), d.subject.c_str(), d.detail.c_str());
}

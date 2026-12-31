// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// SPI displays (docs/displays.md): what their controllers do with the bits,
// and real programs that draw on them.
#include "simc/core/BoxPart.h"
#include "simc/core/Circuit.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Displays.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Schematic.h"
#include "simc/core/Sources.h"
#include "simc/displays/Display.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/QemuBackend.h"
#include "simc/sim/McuCoSim.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>

using namespace simc;
using Catch::Approx;

namespace {

const std::string kLibrary = SIMC_SOURCE_DIR "/data/biblioteca-basica/";

// One display with its supply, and its pins moved by hand.
struct Alone {
    std::unique_ptr<Component> part;
    std::unique_ptr<displays::Display> display;
    std::vector<double> volts;
    std::vector<bool> driven;

    explicit Alone(const std::string& kind, double supply = 3.3) : part(ComponentFactory::create(kind, "D1")), display(displays::Display::create(*part)) {
        volts.assign(size_t(part->pinCount()), 0.0);
        driven.assign(volts.size(), false);
        for (const char* on : {"VCC", "LED", "BLK", "CS", "RST", "RES"})
            if (const int i = pin(on); i >= 0) volts[size_t(i)] = supply;
        display->circuit(0.0, volts, driven);
        for (int i : display->lines()) driven[size_t(i)] = true;
    }
    int pin(const std::string& name) const {
        for (int i = 0; i < part->pinCount(); ++i)
            if (part->pins()[size_t(i)].name == name) return i;
        return -1;
    }
    void set(const std::string& name, bool high) { display->line(pin(name), high, 0.0); }
    // One bit after the other, as a program that has no controller for it.
    void slow(std::uint8_t byte) {
        for (int i = 7; i >= 0; --i) {
            display->line(display->spi()->data, byte >> i & 1, 0.0);
            display->line(display->spi()->clock, true, 0.0);
            display->line(display->spi()->clock, false, 0.0);
        }
    }
    void fast(std::initializer_list<std::uint8_t> bytes) { display->bits(std::data(bytes), int(bytes.size()) * 8); }
    // Command and its values, with the name of the pin that tells them apart.
    void command(const std::string& choice, std::uint8_t c, std::initializer_list<std::uint8_t> values = {}) {
        set(choice, false);
        fast({c});
        set(choice, true);
        if (values.size()) fast(values);
    }
    std::uint32_t dot(int x, int y) const {
        const auto f = display->frame(0.0);
        return f.colours->at(size_t(y * f.width + x));
    }
};

// A chip and displays on its pins.
struct Bench {
    Circuit c;
    Diagnostics d;
    Ground& gnd = c.add<Ground>();
    BoxPart* chip = nullptr;
    SimulationResult result;
    double wall = 0.0; // seconds it took

    Component& part(const std::string& kind, const std::string& ref) { return c.adopt(ComponentFactory::create(kind, ref)); }
    VoltageSource& supply(const std::string& ref, double volts) {
        auto& v = c.add<VoltageSource>(ref, DcWave{volts});
        c.connect(v.pin("-"), gnd.pin(0));
        return v;
    }
    static PinRef pin(Component& p, const std::string& name) {
        for (int i = 0; i < p.pinCount(); ++i)
            if (p.pins()[size_t(i)].name == name) return p.pin(i);
        FAIL("no pin " + name);
        return p.pin(0);
    }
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
        for (size_t i = 0; i < def.pins.size(); ++i)
            if (def.pins[i].target == "GND") c.connect(chip->pin(int(i)), gnd.pin(0));
    }
    // "SCK=PB5 MOSI=PB3 ...": pins of the display and of the chip.
    Component& display(const std::string& kind, const std::string& ref, PinRef power, const std::string& wires) {
        Component& p = part(kind, ref);
        c.connect(pin(p, "VCC"), power);
        c.connect(pin(p, "GND"), gnd.pin(0));
        std::istringstream in(wires);
        for (std::string w; in >> w;) {
            const auto eq = w.find('=');
            c.connect(pin(p, w.substr(0, eq)), w.substr(eq + 1) == "+" ? power : at(w.substr(eq + 1)));
        }
        return p;
    }
    void run(const std::string& program, double seconds) {
        markOpenPins(c, c.resolveNets(d));
        TranAnalysis tran = TranAnalysis::fromSamples(seconds, 1000);
        const double step = chip->definition().syncStep;
        tran.maxStep = 20 * step;
        const Netlist nl = NetlistGenerator::generate(c, tran, d, "spi");
        McuCoSim sim(step);
        const auto nodes = [&](const Component& p) {
            std::vector<std::string> n;
            for (int i = 0; i < p.pinCount(); ++i) n.push_back(nl.nets.netOf(p.pin(i)));
            return n;
        };
        for (const auto& p : c.components()) {
            if (isDisplayKind(p->kindId())) sim.addDisplay(*p, nodes(*p));
            if (p->kindId() == "resistor") sim.addResistor(nodes(*p)[0], nodes(*p)[1], *p->parameter("value"));
        }
        std::string error;
        auto backend = mcu::createBackend(chip->definition().chip, chip->definition().clock, program, error);
        INFO(error);
        REQUIRE(backend);
        sim.addChip(*chip, nodes(*chip), std::move(backend));
        const auto start = std::chrono::steady_clock::now();
        result = NgspiceEngine::instance().run(nl, {}, &sim);
        wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        INFO(result.log);
        REQUIRE(result.ok());
        // SIMC_SHOTS: the pictures, to look at them.
        if (const char* folder = std::getenv("SIMC_SHOTS"))
            for (const auto& [ref, f] : result.displays) {
                std::ofstream out(std::string(folder) + "/spi-" + ref + ".ppm", std::ios::binary);
                out << "P6 " << f.width << ' ' << f.height << " 255\n";
                for (int i = 0; i < f.width * f.height; ++i) {
                    const std::uint32_t v = f.colours ? (*f.colours)[size_t(i)] : f.dots.empty() ? 0 : f.dots[size_t(i)] * 0x10101u;
                    out.put(char(v >> 16)).put(char(v >> 8)).put(char(v));
                }
            }
    }
    std::string serial() { return result.serial["U1"]; }
    bool warned(DiagCode code) const {
        const auto& all = result.diagnostics.items();
        return std::any_of(all.begin(), all.end(), [&](const auto& i) { return i.code == code; });
    }
};

} // namespace

// A program of yours, to try a library: SIMC_SPI_PROGRAM and SIMC_SPI_BOARD
// (esp32, s3, c3 or avr), wired as in docs/displays.md.
TEST_CASE("An outside program", "[.outside]") {
    const char* program = std::getenv("SIMC_SPI_PROGRAM");
    REQUIRE(program);
    const std::string board = std::getenv("SIMC_SPI_BOARD") ? std::getenv("SIMC_SPI_BOARD") : "esp32";
    const double seconds = std::getenv("SIMC_SPI_TIME") ? std::atof(std::getenv("SIMC_SPI_TIME")) : 1.0;
    Bench b;
    auto &v3 = b.supply("V1", 3.3), &v5 = b.supply("V2", 5.0);
    if (board == "avr") {
        b.addChip(atmega328pDefinition(), "VCC", v5.pin("+"));
        b.c.connect(b.at("AVCC"), v5.pin("+"));
        b.display("matrix32x8", "MT", v5.pin("+"), "DIN=PB3 CLK=PB5 CS=PB2");
        b.display("tft240x320", "TFT", v3.pin("+"), "MOSI=PB3 SCK=PB5 CS=PB2 DC=PB1 RST=PB0 LED=+");
        b.display("tft128x160", "SMALL", v3.pin("+"), "SDA=PB3 SCK=PB5 CS=PB2 A0=PB1 RST=PB0 LED=+");
    } else if (board == "esp32") {
        b.addChip(esp32BoardDefinition(), "VIN", v5.pin("+"));
        b.display("tft240x320", "TFT", v3.pin("+"), "MOSI=GPIO23 SCK=GPIO18 CS=GPIO5 DC=GPIO2 RST=GPIO4 LED=+");
        b.display("matrix32x8", "MT", v5.pin("+"), "DIN=GPIO23 CLK=GPIO18 CS=GPIO5");
        b.display("tft128x160", "SMALL", v3.pin("+"), "SDA=GPIO13 SCK=GPIO14 CS=GPIO15 A0=GPIO27 RST=GPIO26 LED=+");
    } else {
        b.addChip(boardDefinition(board == "s3" ? "placa-esp32-s3" : "placa-esp32-c3"), "VIN", v5.pin("+"));
        b.display("tft240x320", "TFT", v3.pin("+"), board == "s3" ? "MOSI=GPIO11 SCK=GPIO12 CS=GPIO10 DC=GPIO2 RST=GPIO4 LED=+" : "MOSI=GPIO7 SCK=GPIO6 CS=GPIO10 DC=GPIO2 RST=GPIO4 LED=+");
    }
    b.run(program, seconds);
    std::printf("%s\n%.2f s of the chip in %.2f s\n", b.serial().c_str(), seconds, b.wall);
}

TEST_CASE("The SPI displays in the library list", "[spi]") {
    for (const char* kind : {"oled12864spi", "tft240x320", "tft128x160", "tft240x240", "matrix8x8", "matrix32x8"}) {
        INFO(kind);
        Alone a(kind, isLedMatrixKind(kind) ? 5.0 : 3.3);
        CHECK(isDisplayKind(kind));
        CHECK(int(symbolShape(kind).pins.size()) == a.part->pinCount());
        REQUIRE(a.display);
        CHECK(a.display->powered());
        CHECK_FALSE(a.display->ready()); // no program yet
        REQUIRE(a.display->spi());
        CHECK(a.pin("VCC") >= 0);
    }
}

TEST_CASE("Colour screens: windows, formats, turns and colours", "[spi]") {
    struct Glass { const char* kind; const char* choice; const char* select; std::uint8_t upright; int width, height; };
    const Glass glass = GENERATE(Glass{"tft240x320", "DC", "CS", 0x48, 240, 320}, Glass{"tft128x160", "A0", "CS", 0xC0, 128, 160},
                                 Glass{"tft240x240", "DC", nullptr, 0x00, 240, 240});
    INFO(glass.kind);
    Alone a(glass.kind);
    if (glass.select) a.set(glass.select, false);
    const auto window = [&](int x0, int y0, int x1, int y1) {
        const auto hi = [](int v) { return std::uint8_t(v >> 8); };
        const auto lo = [](int v) { return std::uint8_t(v); };
        a.command(glass.choice, 0x2A, {hi(x0), lo(x0), hi(x1), lo(x1)});
        a.command(glass.choice, 0x2B, {hi(y0), lo(y0), hi(y1), lo(y1)});
    };
    a.command(glass.choice, 0x11);
    a.command(glass.choice, 0x3A, {0x55});
    if (!glass.select) a.command(glass.choice, 0x21); // an IPS glass needs it for the right colours
    a.command(glass.choice, 0x36, {glass.upright});
    a.command(glass.choice, 0x29);
    CHECK(a.display->ready());
    // One red dot on the top left corner, and one blue one to the right of it.
    window(0, 0, glass.width - 1, glass.height - 1);
    a.command(glass.choice, 0x2C, {0xF8, 0x00, 0x00, 0x1F});
    CHECK(a.dot(0, 0) == 0xFF0000);
    CHECK(a.dot(1, 0) == 0x0000FF);
    // The end of a line goes on in the next one, inside the window.
    window(10, 20, 11, 21);
    a.command(glass.choice, 0x2C, {0x07, 0xE0, 0x07, 0xE0, 0xFF, 0xFF});
    CHECK(a.dot(10, 20) == 0x00FF00);
    CHECK(a.dot(11, 20) == 0x00FF00);
    CHECK(a.dot(10, 21) == 0xFFFFFF);
    // 18 bits for each dot.
    a.command(glass.choice, 0x3A, {0x66});
    window(5, 5, 5, 5);
    a.command(glass.choice, 0x2C, {0xFC, 0x00, 0xFC});
    CHECK(a.dot(5, 5) == 0xFF00FF);
    if (glass.select) {
        // Not for this one: another display on the same wires.
        a.set(glass.select, true);
        a.fast({0x00, 0x00, 0x00});
        a.set(glass.select, false);
        CHECK(a.dot(5, 5) == 0xFF00FF);
    }
    // A bit at a time is the same thing.
    a.command(glass.choice, 0x3A, {0x55});
    window(7, 7, 7, 7);
    a.command(glass.choice, 0x2C);
    a.slow(0x07);
    a.slow(0xE0);
    CHECK(a.dot(7, 7) == 0x00FF00);
    // Lying down, as rotation 1 of the usual libraries: x goes along the long side.
    a.command(glass.choice, 0x36, {std::uint8_t(glass.width == 240 && glass.height == 320 ? 0x28 : glass.height == 160 ? 0xA0 : 0x60)});
    window(0, 0, 0, 0);
    a.command(glass.choice, 0x2C, {0xFF, 0xE0});
    CHECK(a.dot(glass.width - 1, 0) == 0xFFFF00);
    // RST turns the picture off: only the glass is left, all the same.
    a.set(a.pin("RST") >= 0 ? "RST" : "RES", false);
    CHECK(a.dot(0, 0) == a.dot(5, 5));
    CHECK(a.dot(0, 0) == (glass.select ? 0xFFFFFFu : 0u));
}

TEST_CASE("LED matrix: the last 16 bits stay in the driver next to DIN", "[spi]") {
    Alone a("matrix32x8", 5.0);
    const auto send = [&](std::initializer_list<std::uint8_t> bytes) {
        a.set("CS", false);
        a.fast(bytes);
        a.set("CS", true);
    };
    send({0x0C, 1, 0x0C, 1, 0x0C, 1, 0x0C, 1});
    send({0x0B, 7, 0x0B, 7, 0x0B, 7, 0x0B, 7});
    send({0x01, 0x80, 0x00, 0, 0x00, 0, 0x03, 0x01});
    CHECK(a.display->ready());
    auto f = a.display->frame(0.0);
    REQUIRE(f.width == 32);
    REQUIRE(f.height == 8);
    CHECK(f.dots[0] > 0);          // first sent: left end, line 1
    CHECK(f.dots[2 * 32 + 31] > 0); // last sent: right end, line 3
    CHECK(std::count_if(f.dots.begin(), f.dots.end(), [](int d) { return d > 0; }) == 2);
    const int dim = f.dots[0];
    send({0x0A, 15, 0x0A, 15, 0x0A, 15, 0x0A, 15});
    CHECK(a.display->frame(0.0).dots[0] > dim);
    // Nothing shows before CS goes up.
    a.set("CS", false);
    a.fast({0x01, 0x00, 0, 0, 0, 0, 0, 0});
    CHECK(a.display->frame(0.0).dots[0] > 0);
    a.set("CS", true);
    CHECK(a.display->frame(0.0).dots[0] == 0);
}

TEST_CASE("The OLED with 7 pins draws as the one with I2C", "[spi]") {
    Alone a("oled12864spi");
    a.set("CS", false);
    for (int c : {0xAE, 0x8D, 0x14, 0x20, 0x00, 0xA1, 0xC8, 0xAF}) a.command("DC", std::uint8_t(c));
    a.command("DC", 0x21);
    a.command("DC", 0x00);
    a.command("DC", 0x7F);
    a.fast({0x81});
    const auto f = a.display->frame(0.0);
    REQUIRE(f.width == 128);
    CHECK(f.dots[0] > 0);
    CHECK(f.dots[7 * 128] > 0);
    CHECK(f.dots[1 * 128] == 0);
}

TEST_CASE("ATmega328P with a LED matrix: the text goes by", "[spi]") {
    Bench b;
    auto& v = b.supply("V1", 5.0);
    b.addChip(atmega328pDefinition(), "VCC", v.pin("+"));
    b.c.connect(b.at("AVCC"), v.pin("+"));
    b.display("matrix32x8", "MT1", v.pin("+"), "DIN=PB3 CLK=PB5 CS=PB2");
    b.run(kLibrary + "atmega328p/exemplos/matriz-texto.hex", 1.5);
    const auto& f = b.result.displays.at("MT1");
    REQUIRE(f.width == 32);
    // The P has come in: a bar of 7 dots with a shorter one to the right of it.
    const auto column = [&](int x) {
        int bits = 0;
        for (int y = 0; y < 8; ++y) bits |= (f.dots[size_t(y * 32 + x)] > 0) << y;
        return bits;
    };
    int first = 0;
    while (first < 32 && !column(first)) ++first;
    REQUIRE(first < 12);
    const int letters[] = {0x7F, 0x09, 0x09, 0x09, 0x06, 0x00, 0x44, 0x7D, 0x40, 0x00};
    for (int i = 0; i < 10; ++i) CHECK(column(first + i) == letters[i]);
    CHECK(b.result.diagnostics.items().empty());
}

TEST_CASE("ATmega328P with a colour screen, and what the supply does to it", "[spi]") {
    Bench b;
    auto &v3 = b.supply("V1", 3.3), &v5 = b.supply("V2", 5.0);
    BoxDefinition chip = atmega328pDefinition();
    const bool right = GENERATE(true, false);
    chip.clock = right ? 8e6 : 16e6;
    b.addChip(chip, "VCC", right ? v3.pin("+") : v5.pin("+"));
    b.c.connect(b.at("AVCC"), right ? v3.pin("+") : v5.pin("+"));
    const bool dividers = !right && GENERATE(true, false);
    if (dividers) {
        // From 5 V with a resistor of 1k and one of 2k in each wire.
        Component& t = b.part("tft128x160", "TFT1");
        b.c.connect(Bench::pin(t, "VCC"), v3.pin("+"));
        b.c.connect(Bench::pin(t, "LED"), v3.pin("+"));
        b.c.connect(Bench::pin(t, "GND"), b.gnd.pin(0));
        int n = 0;
        for (const auto& [name, target] : {std::pair("SDA", "PB3"), {"SCK", "PB5"}, {"CS", "PB2"}, {"A0", "PB1"}, {"RST", "PB0"}}) {
            auto& up = b.c.add<Resistor>("R" + std::to_string(++n), 1e3);
            auto& down = b.c.add<Resistor>("R" + std::to_string(++n), 2e3);
            b.c.connect(up.pin(0), b.at(target));
            b.c.connect(up.pin(1), Bench::pin(t, name));
            b.c.connect(down.pin(0), Bench::pin(t, name));
            b.c.connect(down.pin(1), b.gnd.pin(0));
        }
    } else {
        b.display("tft128x160", "TFT1", v3.pin("+"), "SDA=PB3 SCK=PB5 CS=PB2 A0=PB1 RST=PB0 LED=+");
    }
    b.run(kLibrary + "atmega328p/exemplos/tft-bola.hex", 0.6);
    const auto& f = b.result.displays.at("TFT1");
    REQUIRE(f.colours);
    CHECK(f.backlight > 0.8);
    const std::uint32_t top = f.colours->at(2 * 128 + 2);
    CHECK((top >> 16) > 200);
    CHECK((top >> 8 & 255) < 90);
    CHECK(std::count(f.colours->begin(), f.colours->end(), 0xFFFFFFu) > 150); // the ball
    CHECK(b.warned(DiagCode::DisplayTooHigh) == (!right && !dividers));
}

TEST_CASE("ESP32 with a colour screen: 40 MHz, and a dimmed light", "[spi][esp32]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("make esp32 was not run");
    Bench b;
    auto& v = b.supply("V1", 5.0);
    b.addChip(esp32BoardDefinition(), "VIN", v.pin("+"));
    auto& screen = b.display("tft240x320", "TFT1", b.at("VCC"), "MOSI=GPIO23 SCK=GPIO18 CS=GPIO5 DC=GPIO17 RST=GPIO16");
    auto& light = b.c.add<Resistor>("R1", 1e3);
    b.c.connect(light.pin(0), b.at("VCC"));
    b.c.connect(light.pin(1), Bench::pin(screen, "LED"));
    auto& level = b.supply("V2", 1.65);
    b.c.connect(b.at("GPIO34"), level.pin("+"));
    b.run(kLibrary + "placa-esp32/exemplos/tft-medidor.bin", 1.3);
    const auto& f = b.result.displays.at("TFT1");
    REQUIRE(f.colours);
    const auto dot = [&](int x, int y) { return f.colours->at(size_t(y * 240 + x)); };
    CHECK(dot(1, 1) == dot(238, 318));                       // the background, corner to corner
    CHECK((dot(26, 26) >> 16) == 255);                        // the P of the title
    CHECK((dot(30, 250) >> 8 & 255) > 150);                   // the bar begins in green
    CHECK(dot(115, 250) != dot(125, 250));                    // and ends in the middle
    CHECK(dot(210, 250) == dot(125, 250));
    CHECK(dot(28 + 36, 120) == 0xFFFFFF);                     // 1, from 1.65
    CHECK(dot(28 + 4, 120) == dot(1, 1));
    CHECK(f.backlight > 0.5);
    CHECK(f.backlight < 1.0);
    CHECK(b.result.diagnostics.items().empty());
}

TEST_CASE("STM32F103 with a LED matrix", "[spi]") {
    Bench b;
    auto& v = b.supply("V1", 5.0);
    b.addChip(boardDefinition("placa-blue-pill"), "VIN", v.pin("+"));
    b.display("matrix8x8", "MT1", v.pin("+"), "DIN=PA7 CLK=PA5 CS=PA4");
    b.run(SIMC_SOURCE_DIR "/tests/data/matriz-stm32.bin", 0.05);
    const auto& f = b.result.displays.at("MT1");
    REQUIRE(f.width == 8);
    const int arrow[] = {0x18, 0x3C, 0x7E, 0xFF, 0x18, 0x18, 0x18, 0x18};
    for (int y = 0; y < 8; ++y) {
        int row = 0;
        for (int x = 0; x < 8; ++x) row = row << 1 | (f.dots[size_t(y * 8 + x)] > 0);
        CHECK(row == arrow[y]);
    }
}

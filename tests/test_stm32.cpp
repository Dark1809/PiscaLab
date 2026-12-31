// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


// Our own simulator of the STM32F103 (docs/stm32.md): the processor, the
// peripherals with the programs of tests/stm32, and the chip in a circuit.
#include "simc/core/BoxPart.h"
#include "simc/core/Circuit.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/Stm32Backend.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"
#include "simc/stm32/Machine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

using namespace simc;
using Catch::Approx;
using stm32::Machine;
using ChipPin = stm32::PinRef;

namespace {

const std::string kPrograms = std::string(SIMC_SOURCE_DIR) + "/tests/stm32/";
const std::string kExamples = std::string(SIMC_SOURCE_DIR) + "/data/biblioteca-basica/placa-blue-pill/exemplos/";

std::vector<std::uint8_t> bytesOf(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    REQUIRE(f);
    return {std::istreambuf_iterator<char>(f), {}};
}

ChipPin pin(const char* name) { return Machine::parsePin(name); }

// A chip on its own, with what the test programs expect around it: 1.65 V on
// PA0, 0.825 V on PA1, a square wave of 1 ms on PB6, and an I2C device.
struct Bench : stm32::TwiBus {
    explicit Bench(const std::string& program) : m(*stm32::chip("stm32f103c8")) {
        m.loadFlash(bytesOf(program));
        m.twi = this;
        m.onSerial = [this](int usart, std::uint8_t byte) {
            if (usart == 1) text += char(byte);
        };
        m.setVoltage(pin("PA0"), 1.65);
        m.setVoltage(pin("PA1"), 0.825);
    }
    bool start(int, ChipPin sda, ChipPin scl, int address, bool read) override {
        CHECK((sda.port == 1 && sda.bit == 9 && scl.bit == 8)); // moved there by AFIO
        bus += "[" + std::to_string(address) + (read ? "R" : "W");
        next = 10;
        return address == 0x3C;
    }
    void write(int, std::uint8_t byte) override { bus += " " + std::to_string(byte); }
    std::uint8_t read(int) override {
        bus += " r";
        return std::uint8_t(++next);
    }
    void stop(int) override { bus += "]"; }

    bool run(double until, bool encoder = false) {
        while (m.seconds() < until) {
            ++steps;
            if (encoder) {
                const int turn = steps / 4 % 4;
                m.setInput(pin("PB6"), turn == 1 || turn == 2);
                m.setInput(pin("PB7"), turn >= 2);
            } else {
                m.setInput(pin("PB6"), steps / 10 & 1);
            }
            if (!m.run(steps * 50e-6)) return false;
        }
        return true;
    }
    std::string line(const std::string& begins) const { // what the program said about something
        std::istringstream lines(text);
        for (std::string l; std::getline(lines, l);)
            if (l.rfind(begins, 0) == 0) return l;
        return "nothing";
    }

    Machine m;
    std::string text, bus;
    int next = 0, steps = 0;
};

// The LEDs and the supply that a Blue Pill gets in a circuit.
struct Rig {
    Circuit circuit;
    BoxPart& u;
    Ground& gnd;

    Rig(BoxDefinition def, const std::string& supply, double volts)
        : u(circuit.add<BoxPart>("U1", std::move(def))), gnd(circuit.add<Ground>()) {
        source("V1", supply, volts);
        for (int i = 0; i < u.pinCount(); ++i) {
            const std::string& t = u.definition().pins[size_t(i)].target;
            if (t == "GND") circuit.connect(u.pin(i), gnd.pin(0));
        }
    }
    PinRef at(const std::string& target) {
        const auto& pins = u.definition().pins;
        const auto it = std::find_if(pins.begin(), pins.end(), [&](const BoxPinDef& p) { return p.target == target; });
        REQUIRE(it != pins.end());
        return u.pin(int(it - pins.begin()));
    }
    void source(const std::string& name, const std::string& target, double volts) {
        auto& v = circuit.add<VoltageSource>(name, DcWave{volts});
        circuit.connect(v.pin("+"), at(target));
        circuit.connect(v.pin("-"), gnd.pin(0));
    }
    SimulationResult run(const std::string& program, double stop) {
        std::string error;
        auto backend = mcu::createBackend(u.definition().chip, 0, program, error);
        INFO(error);
        REQUIRE(backend);
        Diagnostics diag;
        const double step = u.definition().syncStep;
        TranAnalysis tran = TranAnalysis::fromSamples(stop, 2000);
        tran.maxStep = 20 * step;
        markOpenPins(circuit, circuit.resolveNets(diag));
        const Netlist nl = NetlistGenerator::generate(circuit, tran, diag, "stm32");
        std::vector<std::string> nodes;
        for (int i = 0; i < u.pinCount(); ++i) nodes.push_back(nl.nets.netOf(u.pin(i)));
        McuCoSim cosim(step);
        cosim.addChip(u, nodes, std::move(backend));
        SimulationResult r = NgspiceEngine::instance().run(nl, {}, &cosim);
        REQUIRE(r.ok());
        return r;
    }
};

std::vector<double> edges(const SimulationResult& r, const std::string& net, double level) {
    const SimVector* t = r.find("time");
    const SimVector* v = r.voltage(net);
    REQUIRE((t && v));
    std::vector<double> at;
    for (size_t i = 1; i < v->real.size(); ++i)
        if ((v->real[i] > level) != (v->real[i - 1] > level)) at.push_back(t->real[i]);
    return at;
}

double mean(const SimulationResult& r, const std::string& net, double from) {
    const SimVector* t = r.find("time");
    const SimVector* v = r.voltage(net);
    REQUIRE((t && v));
    double sum = 0, time = 0;
    for (size_t i = 1; i < v->real.size(); ++i)
        if (t->real[i] > from) {
            sum += v->real[i] * (t->real[i] - t->real[i - 1]);
            time += t->real[i] - t->real[i - 1];
        }
    return sum / time;
}

// Runs tests/stm32/instrucoes.c and returns what it prints.
std::string randomInstructions(const std::string& program) {
    Machine m(*stm32::chip("stm32f103c8"));
    m.loadFlash(bytesOf(program));
    std::string out;
    bool end = false;
    m.cpu().onBreakpoint = [&](int) { // semihosting: 4 writes a text
        if (m.cpu().reg(0) != 4) return end = true;
        for (std::uint32_t at = m.cpu().reg(1); const char c = char(m.readMemory(at, 1)); ++at) out += c;
        return true;
    };
    for (double t = 0.05; !end && t < 60; t += 0.05) REQUIRE(m.run(t));
    return out;
}

struct TempFile {
    std::filesystem::path path;
    TempFile(const char* name, const std::vector<std::uint8_t>& content) : path(std::filesystem::temp_directory_path() / name) {
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(content.data()), long(content.size()));
    }
    ~TempFile() { std::filesystem::remove(path); }
};

} // namespace

TEST_CASE("STM32: 60 thousand random instructions give what another simulator gave", "[stm32]") {
    // The program prints one line for each: its number, the instruction and a
    // sum of the registers and flags. tools/stm32/comparar-qemu.sh compares
    // the lines with those of QEMU; the number here is a sum of all of them.
    const std::string out = randomInstructions(kPrograms + "instrucoes.bin");
    std::uint32_t sum = 2166136261u;
    for (const char c : out) sum = (sum ^ std::uint8_t(c)) * 16777619u;
    CHECK(std::count(out.begin(), out.end(), '\n') == 60000);
    CHECK(sum == 0x9d500010u);
}

TEST_CASE("STM32 instructions to compare", "[.compare]") {
    const char* program = std::getenv("SIMC_STM32_PROGRAMA");
    const char* to = std::getenv("SIMC_STM32_SAIDA");
    REQUIRE((program && to));
    std::ofstream(to) << randomInstructions(program);
}

TEST_CASE("STM32: ADC, PWM, capture, I2C and serial through the HAL", "[stm32]") {
    Bench b(kPrograms + "perifericos.bin");
    std::string typed; // three letters, once the program waits for them
    b.m.nextSerial = [&](int, std::uint8_t& byte) {
        if (typed.empty()) return false;
        byte = std::uint8_t(typed.front());
        typed.erase(0, 1);
        return true;
    };
    struct Edge {
        double at;
        bool high;
    };
    std::vector<Edge> pwm, high, low; // PA6, PA8 and its complement PB13
    b.m.onOutput = [&](int port, std::uint16_t changed) {
        const auto note = [&](std::vector<Edge>& to, const char* name) {
            const ChipPin p = pin(name);
            if (p.port == port && (changed & p.mask())) to.push_back({b.m.seconds(), bool(b.m.port(port).drive & p.mask())});
        };
        note(pwm, "PA6");
        note(high, "PA8");
        note(low, "PB13");
    };
    double until = 0;
    while (b.text.find("via dma") == std::string::npos && until < 0.3) REQUIRE(b.run(until += 1e-3));
    REQUIRE(b.run(until += 1e-3));
    typed = "abc";
    b.m.serialArrived();
    REQUIRE(b.run(until + 0.1));
    INFO(b.text << b.bus);
    CHECK(b.m.frequency() == 72e6);
    CHECK(b.line("clock") == "clock 72000000 36000000 72000000 id 410");
    CHECK(b.line("adc") == "adc 0 2048");
    CHECK(b.line("scan") == "scan 2048 1024 1774 1489"); // the last: 25 °C and the 1.2 V reference
    CHECK(b.line("overs") == "overs 20 caps 20 dif 1000 1000");
    CHECK(b.line("nobody") == "nobody 1 4");
    CHECK(b.line("ready") == "ready 0 1");
    for (const char* kind : {"rd", "itrx"}) // each length has its own sequence in the reference manual
        for (int n = 1; n <= 4; ++n) {
            std::string want = std::string(kind) + std::to_string(n) + (kind[0] == 'r' ? " 0:" : " 2:");
            for (int i = 0; i < (kind[0] == 'r' ? 6 : 5); ++i) want += " " + std::to_string(i < n ? 11 + i : 0);
            CHECK(b.line(std::string(kind) + char('0' + n)) == want);
        }
    CHECK(b.line("mem") == "mem 0: 11 12 13 0");
    CHECK(b.line("dmatx") == "dmatx 0 1");
    CHECK(b.line("dmarx") == "dmarx 0 2: 11 12 15 16 0 32 0");
    CHECK(b.line("via") == "via dma");
    CHECK(b.line("rx") == "rx 3 last c");
    CHECK(b.line("fim") == "fim");
    CHECK(b.bus.rfind("[60W 1 2 3 4 5][32W][60W][33W][33W][60R r][60R r r]", 0) == 0);

    // 1 kHz, 25 %.
    REQUIRE(pwm.size() > 20);
    for (size_t i = 2; i < 20; ++i) CHECK(pwm[i].at - pwm[i - 1].at == Approx(pwm[i].high ? 750e-6 : 250e-6).margin(1e-7));
    // 10 kHz, 25 % less the dead time, and the complement keeps 1 µs away.
    REQUIRE((high.size() > 20 && low.size() > 20));
    for (size_t i = 5; i < 20; ++i) {
        if (!high[i].high) CHECK(high[i].at - high[i - 1].at == Approx(24e-6).margin(1e-7));
        const auto next = std::find_if(low.begin(), low.end(), [&](const Edge& e) { return e.at > high[i].at; });
        REQUIRE(next != low.end());
        if (!high[i].high) CHECK((next->high && next->at - high[i].at == Approx(1e-6).margin(5e-8)));
    }
}

TEST_CASE("STM32: SPI, pin interrupts, encoder, flash, clock, stop mode and watchdog", "[stm32]") {
    Bench b(kPrograms + "sistema0.bin");
    b.m.onOutput = [&](int port, std::uint16_t) { // MOSI tied to MISO
        if (port == 0) b.m.setInput(pin("PA6"), b.m.port(0).drive & pin("PA7").mask(), true);
    };
    b.m.setInput(pin("PB12"), true);
    REQUIRE(b.run(0.3, true));
    INFO(b.text);
    for (int mode = 0; mode < 4; ++mode) {
        const std::string name = "spi" + std::to_string(mode);
        CHECK(b.line(name) == name + " 0 a5 1 80 3c");
    }
    CHECK(b.line("exti") == "exti 1 in 1");
    CHECK(b.line("enc").rfind("enc 10", 0) == 0); // 20 ms, 200 µs a step
    CHECK(b.line("flash") == "flash 0 0 cafe1234 locked 1");
    CHECK(b.line("rtc") == "rtc 0 1:2:8");
    CHECK(b.line("stop") == "stop alarm 1 tick 0 sws 0"); // it wakes on the internal clock
    CHECK(b.line("una") == "una 5040302 div 0");
    // The watchdog starts the program again; the backup registers stay.
    CHECK(b.text.find("iwdg\nreset 24\nbkp beef wd 1\nfim\n") != std::string::npos);
}

TEST_CASE("STM32: a program that breaks says so", "[stm32]") {
    const std::string which = GENERATE(as<std::string>{}, "sistema1.bin", "sistema2.bin");
    Bench b(kPrograms + which);
    CHECK_FALSE(b.run(2.0));
    CHECK(b.m.seconds() < 0.2);
    CHECK(b.line("cyc") == "cyc 1");
}

TEST_CASE("STM32: FreeRTOS tasks take turns at the right time", "[stm32]") {
    Bench b(kPrograms + "tarefas.bin");
    REQUIRE(b.run(0.1));
    INFO(b.text);
    CHECK(b.line("0:") == "0:100 0:200 7:101 14:201 14:102 21:103 28:202 28:104 35:105 42:203 42:106 49:107 56:204 56:108 ");
    CHECK(b.line("timers").rfind("timers 11", 0) == 0); // one every 5 ms
}

TEST_CASE("STM32: .bin, .hex and .elf, and what is wrong with a file", "[stm32]") {
    const auto program = bytesOf(kExamples + "pisca-led.bin");
    std::string error;
    const auto pc13 = [](const mcu::McuBackend& b) {
        for (const auto& p : b.pins())
            if (p.name == "PC13") return p;
        return mcu::PinState{};
    };

    // The same program as Intel HEX and as the smallest .elf there can be.
    std::string hex = ":020000040800F2\n";
    for (size_t at = 0; at < program.size(); at += 16) {
        const size_t n = std::min<size_t>(16, program.size() - at);
        std::vector<std::uint8_t> line{std::uint8_t(n), std::uint8_t(at >> 8), std::uint8_t(at), 0};
        line.insert(line.end(), program.begin() + long(at), program.begin() + long(at + n));
        std::uint8_t sum = 0;
        for (auto b : line) sum = std::uint8_t(sum + b);
        line.push_back(std::uint8_t(-sum));
        hex += ":";
        for (auto b : line) hex += "0123456789ABCDEF"[b >> 4], hex += "0123456789ABCDEF"[b & 15];
        hex += "\n";
    }
    hex += ":00000001FF\n";
    std::vector<std::uint8_t> elf(84, 0);
    const auto put = [&](size_t at, std::uint32_t v) {
        for (int i = 0; i < 4; ++i) elf[at + size_t(i)] = std::uint8_t(v >> 8 * i);
    };
    put(0, 0x464C457F);
    elf[4] = elf[5] = 1;
    elf[18] = 40;
    put(28, 52);
    elf[42] = 32;
    elf[44] = 1;
    put(52, 1);
    put(56, 84);
    put(64, 0x08000000);
    put(68, std::uint32_t(program.size()));
    elf.insert(elf.end(), program.begin(), program.end());

    const TempFile files[] = {{"simc-stm32.bin", program}, {"simc-stm32.hex", {hex.begin(), hex.end()}}, {"simc-stm32.elf", elf}};
    for (const auto& f : files) {
        INFO(f.path.string());
        mcu::Stm32Backend b;
        REQUIRE(b.load(f.path.string(), error));
        REQUIRE(b.runFor(0.1));
        CHECK(pc13(b).output);
        CHECK(pc13(b).high); // it starts at 0 and the program changes it at once
        REQUIRE(b.runFor(0.5));
        CHECK_FALSE(pc13(b).high);
        b.reset();
        CHECK(b.time() == 0.0);
        CHECK_FALSE(pc13(b).output);
        REQUIRE(b.runFor(0.1));
        CHECK(pc13(b).high);
    }

    mcu::Stm32Backend b;
    const auto complains = [&](const std::string& path, const char* about) {
        INFO(path);
        error.clear();
        CHECK_FALSE(b.load(path, error));
        INFO(error);
        CHECK(error.find(about) != std::string::npos);
        CHECK_FALSE(b.runFor(0.001));
    };
    complains(SIMC_EXAMPLES_DIR "/mcu/blink.hex", "outro tipo de chip");
    complains(SIMC_EXAMPLES_DIR "/mcu/blink.elf", "outro tipo de chip");
    complains("/nada.bin", "abrir");
    complains(SIMC_EXAMPLES_DIR "/mcu/blink.c", "STM32F103C8");
    auto other = program;
    other[2] = 0x02; // a stack at 128 KB
    const TempFile f4("simc-f4.bin", other), big("simc-grande.bin", std::vector<std::uint8_t>(70000, 1));
    complains(f4.path.string(), "20 KB");
    complains(big.path.string(), "64 KB");
    auto moved = program;
    moved[5] = 0x30; // the first instruction 8 KB further
    const TempFile boot("simc-boot.bin", moved);
    complains(boot.path.string(), "bootloader");
    // And an AVR does not take the program of an STM32.
    mcu::createBackend("atmega328p", 16e6, files[2].path.string(), error);
    CHECK(error.find("outro tipo de chip") != std::string::npos);
}

TEST_CASE("STM32: every pin of the board is a pin of the chip", "[stm32]") {
    const std::vector<std::string> io = mcuIoPins("stm32f103c8");
    CHECK(io.size() == 35);
    const std::vector<std::string>& pins = stm32::chip("stm32f103c8")->pins;
    CHECK(std::set<std::string>(io.begin(), io.end()) == std::set<std::string>(pins.begin(), pins.end()));
    const BoxDefinition board = boardDefinition("placa-blue-pill");
    CHECK(board.pins.size() == 40);
    CHECK(boardOf("stm32f103c8") == "placa-blue-pill");
    for (const auto& name : io) {
        INFO(name);
        const auto n = std::count_if(board.pins.begin(), board.pins.end(), [&](const BoxPinDef& p) { return p.target == name; });
        CHECK(n == (name == "PB2" || name == "PA13" || name == "PA14" ? 0 : 1)); // the jumper and the four pins at the end
    }
    for (const auto& check : checkBox(board)) CHECK((check.ok || check.code == BoxCheck::FootprintMissing));
}

TEST_CASE("Blue Pill in a circuit: the LED of the board blinks", "[stm32][circuit]") {
    Rig rig(boardDefinition("placa-blue-pill"), "VIN", 5.0);
    for (const auto& [target, net] : {std::pair{"PC13", "pc13"}, {"VCC", "v33"}}) {
        auto& load = rig.circuit.add<Resistor>(std::string("R") + net, 1e5);
        rig.circuit.connect(rig.at(target), load.pin("1"));
        rig.circuit.connect(load.pin("2"), rig.gnd.pin(0));
        rig.circuit.setNetLabel(rig.at(target), net);
    }
    const auto r = rig.run(kExamples + "pisca-led.bin", 1.6);
    CHECK(r.diagnostics.items().empty());
    CHECK(mean(r, "v33", 0.1) == Approx(3.3).margin(0.05));
    const auto at = edges(r, "pc13", 1.0);
    REQUIRE(at.size() >= 3);
    CHECK(at[at.size() - 1] - at[at.size() - 2] == Approx(0.5).margin(0.003));
}

TEST_CASE("STM32F103C8 in a circuit: the voltage on PA0 sets the PWM and goes out by the serial port", "[stm32][circuit]") {
    Rig rig(chipDefinition("stm32f103c8"), "VCC", 3.3);
    rig.source("V2", "PA0", 0.825);
    auto& load = rig.circuit.add<Resistor>("R1", 1000.0);
    rig.circuit.connect(rig.at("PA6"), load.pin("1"));
    rig.circuit.connect(load.pin("2"), rig.gnd.pin(0));
    rig.circuit.setNetLabel(rig.at("PA6"), "pa6");
    const auto r = rig.run(kExamples + "pot-led.bin", 0.3);
    CHECK(r.diagnostics.items().empty());
    CHECK(mean(r, "pa6", 0.05) == Approx(0.25 * 3.3).margin(0.05));
    CHECK(r.serial.at("U1").rfind("PA0 = 102", 0) == 0);
}

TEST_CASE("STM32: 5 V is fine on some pins and too much on others", "[stm32][circuit]") {
    const auto [name, warns] = GENERATE(table<std::string, bool>({{"PB7", false}, {"PA0", true}}));
    INFO(name);
    Rig rig(chipDefinition("stm32f103c8"), "VCC", 3.3);
    rig.source("V2", name, 5.0);
    const auto r = rig.run(kExamples + "pisca-led.bin", 0.02);
    const auto& all = r.diagnostics.items();
    const auto it = std::find_if(all.begin(), all.end(), [](const Diagnostic& d) { return d.code == DiagCode::McuOvervoltage; });
    CHECK((it != all.end()) == warns);
    if (warns) {
        INFO(it->detail);
        CHECK(it->detail.rfind("PA0|5|3.6", 0) == 0);
    }
}

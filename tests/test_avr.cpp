// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Our own AVR simulator (src/avr) against the datasheets: the numbers below
// come from their formulas, not from another simulator.
#include "simc/avr/Machine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <map>
#include <random>

using namespace simc::avr;
using Catch::Approx;

namespace {

constexpr double kClock = 16e6;

std::vector<std::uint8_t> program(std::initializer_list<int> words) {
    std::vector<std::uint8_t> out;
    for (int w : words) {
        out.push_back(std::uint8_t(w));
        out.push_back(std::uint8_t(w >> 8));
    }
    return out;
}

// A chip that runs an endless loop while the test plays the program, writing
// the registers by name.
struct Bench {
    struct Edge {
        Cycle at;
        bool high;
    };
    explicit Bench(const std::string& id = "atmega328p") : m(*chip(id), kClock) {
        // Every interrupt vector leads to RETI; the loop is after them.
        const int words = m.chip().vectorBytes / 2;
        std::vector<int> code(size_t(64 * words), 0x9518);
        code[0] = 0xC000 | (64 * words - 1);
        std::vector<std::uint8_t> bytes;
        for (int w : code) {
            bytes.push_back(std::uint8_t(w));
            bytes.push_back(std::uint8_t(w >> 8));
        }
        bytes.push_back(0xFF); // rjmp .-2
        bytes.push_back(0xCF);
        m.loadFlash(bytes);
        m.onOutput = [this](int port, std::uint8_t pins) {
            for (int b = 0; b < 8; ++b) {
                if (!(pins >> b & 1)) continue;
                const PortState& s = m.port(port);
                const bool high = s.out & s.drive & (1 << b);
                auto& e = edges[std::string("P") + char('A' + port) + char('0' + b)];
                if (e.empty() || e.back().high != high) e.push_back({m.now(), high});
            }
        };
        run(100);
    }
    void set(const std::string& reg, int v) {
        INFO(reg);
        const int a = m.chip().reg(reg);
        REQUIRE(a >= 0);
        m.writeData(a, std::uint8_t(v));
    }
    // A 16-bit register: high byte first, as the datasheet asks.
    void set16(const std::string& reg, int v) {
        set(reg + "H", v >> 8);
        set(reg + "L", v & 255);
    }
    int get(const std::string& reg) { return m.readData(m.chip().reg(reg)); }
    int get16(const std::string& reg) {
        const int low = get(reg + "L");
        return low | get(reg + "H") << 8;
    }
    int bit(const std::string& name) const {
        INFO(name);
        const int b = m.chip().bit(name);
        REQUIRE(b >= 0);
        return 1 << b;
    }
    void run(Cycle cycles) { REQUIRE(m.run(m.cycle() + cycles)); }
    void output(const std::string& pin) {
        const std::string r = std::string("DDR") + pin[1];
        set(r, get(r) | 1 << (pin[2] - '0'));
    }
    void input(const std::string& pin, bool high) { m.setInput(Machine::parsePin(pin), high); }

    struct Wave {
        double period = 0, high = 0; // cycles
        int periods = 0;
    };
    // The wave on a pin, once steady.
    Wave wave(const std::string& pin, Cycle warm, Cycle cycles) {
        run(warm);
        edges.clear();
        run(cycles);
        const auto& e = edges[pin];
        Wave w;
        size_t first = 0;
        while (first < e.size() && !e[first].high) ++first;
        if (e.size() < first + 3) return w;
        const size_t n = (e.size() - first - 1) / 2;
        double high = 0;
        for (size_t i = 0; i < n; ++i) high += double(e[first + 2 * i + 1].at - e[first + 2 * i].at);
        w.period = double(e[first + 2 * n].at - e[first].at) / double(n);
        w.high = high / double(n);
        w.periods = int(n);
        return w;
    }
    Machine m;
    std::map<std::string, std::vector<Edge>> edges;
};

// Runs one instruction with the two operands in r16 and r17.
struct Alu {
    explicit Alu(int opcode) : m(*chip("atmega328p"), kClock) { m.loadFlash(program({opcode, 0xCFFF})); }
    void operator()(int a, int b, int flags) {
        m.data(16) = std::uint8_t(a);
        m.data(17) = std::uint8_t(b);
        m.writeData(m.chip().reg("SREG"), std::uint8_t(flags));
        m.jumpTo(0);
        m.step();
        r = m.memory(16);
        c = m.sreg() & 1, z = m.sreg() & 2, n = m.sreg() & 4, v = m.sreg() & 8, s = m.sreg() & 16, h = m.sreg() & 32;
    }
    Machine m;
    int r = 0;
    bool c = false, z = false, n = false, v = false, s = false, h = false;
};

int two(int byte) { return byte > 127 ? byte - 256 : byte; } // as a signed number

} // namespace

TEST_CASE("AVR sums and subtractions agree with plain arithmetic for every pair of bytes", "[avr]") {
    // add/adc/sub/sbc/cp r16, r17
    struct { int opcode; bool minus, carry, keeps; } ops[] = {
        {0x0F01, false, false, false}, {0x1F01, false, true, false}, {0x1B01, true, false, false},
        {0x0B01, true, true, false}, {0x1701, true, false, true}};
    for (const auto& o : ops) {
        Alu alu(o.opcode);
        long wrong = 0;
        for (int a = 0; a < 256; ++a)
            for (int b = 0; b < 256; ++b)
                for (int carry = 0; carry < 2; ++carry) {
                    const int extra = o.carry ? carry : 0;
                    alu(a, b, carry | 2); // Z on: SBC only takes it down
                    const int whole = o.minus ? a - b - extra : a + b + extra;
                    const int with = o.minus ? two(a) - two(b) - extra : two(a) + two(b) + extra;
                    const int nibble = o.minus ? (a & 15) - (b & 15) - extra : (a & 15) + (b & 15) + extra;
                    const int byte = whole & 255;
                    const bool over = with < -128 || with > 127;
                    const bool good = alu.r == (o.keeps ? a : byte) && alu.c == (whole < 0 || whole > 255) &&
                                      alu.z == (byte == 0) && alu.n == (byte > 127) && alu.v == over &&
                                      alu.s == (with < 0) && alu.h == (nibble < 0 || nibble > 15);
                    if (!good) ++wrong;
                }
        INFO(std::hex << o.opcode);
        CHECK(wrong == 0);
    }
}

TEST_CASE("AVR multiplications and shifts", "[avr]") {
    Alu mul(0x9F01), muls(0x0201), fmul(0x0309);
    long wrong = 0;
    for (int a = 0; a < 256; ++a)
        for (int b = 0; b < 256; ++b) {
            mul(a, b, 0);
            const auto product = [](const Alu& x) { return x.m.memory(0) | x.m.memory(1) << 8; };
            if (product(mul) != a * b || mul.c != (a * b > 32767) || mul.z != (a * b == 0)) ++wrong;
            muls(a, b, 0);
            if (product(muls) != ((two(a) * two(b)) & 0xFFFF)) ++wrong;
            fmul(a, b, 0);
            if (product(fmul) != ((a * b * 2) & 0xFFFF)) ++wrong;
        }
    CHECK(wrong == 0);
    Alu lsr(0x9506), asr(0x9505), ror(0x9507), com(0x9500), neg(0x9501), swap(0x9502);
    for (int a = 0; a < 256; ++a) {
        lsr(a, 0, 0);
        if (lsr.r != a / 2 || lsr.c != (a % 2 == 1)) ++wrong;
        asr(a, 0, 0);
        if (two(asr.r) != (two(a) - (a & 1)) / 2) ++wrong;
        ror(a, 0, 1);
        if (ror.r != 128 + a / 2) ++wrong;
        com(a, 0, 0);
        if (com.r != 255 - a || !com.c) ++wrong;
        neg(a, 0, 0);
        if (neg.r != ((256 - a) & 255) || neg.c != (a != 0)) ++wrong;
        swap(a, 0, 0);
        if (swap.r != a / 16 + a % 16 * 16) ++wrong;
    }
    CHECK(wrong == 0);
}

TEST_CASE("AVR instructions take the time of the manual", "[avr]") {
    const auto cycles = [](const std::string& id, std::initializer_list<int> words) {
        Machine m(*chip(id), kClock);
        m.loadFlash(program(words));
        const Cycle before = m.cycle();
        m.step();
        return int(m.cycle() - before);
    };
    CHECK(cycles("atmega328p", {0x0000}) == 1);         // nop
    CHECK(cycles("atmega328p", {0xCFFF}) == 2);         // rjmp
    CHECK(cycles("atmega328p", {0x940C, 0x0000}) == 3); // jmp
    CHECK(cycles("atmega328p", {0xD000}) == 3);         // rcall
    CHECK(cycles("atmega2560", {0xD000}) == 4);         // 3 bytes of address
    CHECK(cycles("atmega328p", {0x940E, 0x0000}) == 4); // call
    CHECK(cycles("atmega2560", {0x940E, 0x0000}) == 5);
    CHECK(cycles("atmega328p", {0x9508}) == 4); // ret
    CHECK(cycles("atmega2560", {0x9508}) == 5);
    CHECK(cycles("atmega328p", {0x9100, 0x0100}) == 2); // lds
    CHECK(cycles("atmega328p", {0x9104}) == 3);         // lpm
    CHECK(cycles("atmega328p", {0x9A2D}) == 2);         // sbi
    CHECK(cycles("atmega328p", {0x9631}) == 2);         // adiw
    CHECK(cycles("atmega328p", {0x9F01}) == 2);         // mul
    // sbrs over instructions of one and two words (r0 = 0: sbrc skips).
    CHECK(cycles("atmega328p", {0xFC00, 0x0000}) == 2);
    CHECK(cycles("atmega328p", {0xFC00, 0x940C, 0x0000}) == 3);
    CHECK(cycles("atmega328p", {0xFC00, 0x976C}) == 2); // sbiw: one word, though it looks like jmp
}

TEST_CASE("Every AVR chip has its ports, timers and interrupts described", "[avr]") {
    REQUIRE(chips().size() == 13);
    for (const auto& c : chips()) {
        INFO(c.id);
        for (const auto& [function, pin] : c.pins) {
            INFO(function << " = " << pin);
            REQUIRE(Machine::parsePin(pin));
            CHECK(c.reg(std::string("PORT") + pin[1]) >= 0);
        }
        CHECK_FALSE(c.pin("OC1A").empty());
        CHECK_FALSE(c.pin("OC1B").empty());
        CHECK_FALSE(c.pin("INT0").empty());
        CHECK_FALSE(c.pin("AIN0").empty());
        CHECK(c.vector("TIMER0_OVF") > 0);
        CHECK(c.vector("INT0") > 0);
        Machine m(c, kClock); // builds and runs
        m.loadFlash(program({0xCFFF}));
        CHECK(m.run(1000));
    }
}

TEST_CASE("AVR ports", "[avr]") {
    Bench b;
    b.set("DDRB", 0x20);
    b.set("PORTB", 0x21); // PB5 high, PB0 with pull-up
    CHECK(b.edges["PB5"].back().high);
    CHECK(b.m.port(1).pullup == 0x01);
    CHECK((b.get("PINB") & 0x21) == 0x21);
    b.set("PINB", 0x20); // flips the output
    CHECK_FALSE(b.edges["PB5"].back().high);
    b.input("PB0", false);
    CHECK((b.get("PINB") & 0x01) == 0);
    b.set("MCUCR", b.bit("PUD")); // every pull-up off
    b.set("PORTB", 0x01);
    CHECK(b.m.port(1).pullup == 0);
    // The oldest chips do not flip.
    Bench old("atmega8");
    old.set("DDRB", 0x20);
    old.set("PINB", 0x20);
    CHECK(old.get("PORTB") == 0);
}

TEST_CASE("AVR timers: frequency and duty of each mode", "[avr]") {
    SECTION("8 bits, fast PWM: (OCR+1)/256 of 256 counts") {
        Bench b;
        b.output("PD6");
        b.set("OCR0A", 63);
        b.set("TCCR0A", 0x83);
        b.set("TCCR0B", 0x02); // clock/8
        const auto w = b.wave("PD6", 10000, 100000);
        CHECK(w.period == 256 * 8);
        CHECK(w.high == 64 * 8);
    }
    SECTION("8 bits, fast PWM, inverted, top in OCRA") {
        Bench b;
        b.output("PD5");
        b.set("OCR0A", 99);
        b.set("OCR0B", 24);
        b.set("TCCR0A", 0x33);
        b.set("TCCR0B", 0x09);
        const auto w = b.wave("PD5", 10000, 20000);
        CHECK(w.period == 100);
        CHECK(w.high == 75);
    }
    SECTION("8 bits, phase correct: 510 counts, duty OCR/255") {
        Bench b;
        b.output("PB3");
        b.set("OCR2A", 100);
        b.set("TCCR2A", 0x81);
        b.set("TCCR2B", 0x01);
        const auto w = b.wave("PB3", 10000, 50000);
        CHECK(w.period == 510);
        CHECK(w.high == 200);
    }
    SECTION("CTC with the pin flipping: f = clk/(2·N·(1+OCR))") {
        Bench b;
        b.output("PB3");
        b.set("OCR2A", 124);
        b.set("TCCR2A", 0x42);
        b.set("TCCR2B", 0x04); // Timer2: this is /64
        const auto w = b.wave("PB3", 100000, 400000);
        CHECK(w.period == 2 * 64 * 125);
        CHECK(w.high == 64 * 125);
    }
    SECTION("16 bits, top in ICR1: the servo pulse, changed while it runs") {
        Bench b;
        b.output("PB1");
        b.set16("ICR1", 39999);
        b.set16("OCR1A", 2999);
        b.set("TCCR1A", 0x82);
        b.set("TCCR1B", 0x1A); // fast PWM, /8: 20 ms
        auto w = b.wave("PB1", 400000, 1500000);
        CHECK(w.period == 320000);
        CHECK(w.high == 3000 * 8);
        b.set16("OCR1A", 1999);
        w = b.wave("PB1", 400000, 1500000);
        CHECK(w.high == 2000 * 8);
    }
    SECTION("16 bits, phase and frequency correct") {
        Bench b;
        b.output("PB2");
        b.set16("ICR1", 1000);
        b.set16("OCR1B", 250);
        b.set("TCCR1A", 0x20);
        b.set("TCCR1B", 0x11);
        const auto w = b.wave("PB2", 10000, 100000);
        CHECK(w.period == 2000);
        CHECK(w.high == 500);
    }
    SECTION("10 bits, both channels") {
        Bench b;
        b.output("PB1");
        b.output("PB2");
        b.set16("OCR1A", 511);
        b.set16("OCR1B", 255);
        b.set("TCCR1A", 0xA3);
        b.set("TCCR1B", 0x09);
        CHECK(b.wave("PB1", 10000, 20000).high == 512);
        const auto w = b.wave("PB2", 10000, 20000);
        CHECK(w.period == 1024);
        CHECK(w.high == 256);
    }
    SECTION("always on and always off") {
        Bench b;
        b.output("PD6");
        b.set("TCCR0A", 0x81); // phase correct
        b.set("TCCR0B", 0x01);
        b.set("OCR0A", 255);
        b.run(2000);
        b.edges.clear();
        b.run(5000);
        CHECK(b.edges["PD6"].empty());
        CHECK((b.get("PIND") & 0x40) != 0);
        b.set("OCR0A", 0);
        b.run(2000);
        b.edges.clear();
        b.run(5000);
        CHECK(b.edges["PD6"].empty());
        CHECK((b.get("PIND") & 0x40) == 0);
    }
}

TEST_CASE("AVR timers on every chip: Timer1 in 8-bit fast PWM", "[avr]") {
    for (const auto& c : chips()) {
        if (c.id == "attiny85") continue; // its Timer1 is another one
        INFO(c.id);
        Bench b(c.id);
        for (const char* channel : {"OC1A", "OC1B"}) b.output(c.pin(channel));
        b.set("OCR1AH", 0);
        b.set("OCR1AL", 49);
        b.set("OCR1BH", 0);
        b.set("OCR1BL", 199);
        b.set("TCCR1A", 0xA1);
        b.set("TCCR1B", 0x09);
        auto w = b.wave(c.pin("OC1A"), 2000, 10000);
        CHECK(w.period == 256);
        CHECK(w.high == 50);
        w = b.wave(c.pin("OC1B"), 2000, 10000);
        CHECK(w.high == 200);
    }
}

TEST_CASE("The old chips' Timer0 and Timer2", "[avr]") {
    // One register with the mode split in two bits (ATmega16/32).
    for (const char* id : {"atmega16", "atmega32"}) {
        Bench b(id);
        INFO(id);
        b.output("PB3");
        b.output("PD7");
        b.set("OCR0", 127);
        b.set("TCCR0", 0x69); // fast PWM, not inverted, no prescaler
        b.set("OCR2", 9);
        b.set("TCCR2", 0x19); // CTC, the pin flips
        const auto w = b.wave("PB3", 2000, 10000);
        CHECK(w.period == 256);
        CHECK(w.high == 128);
        CHECK(b.wave("PD7", 100, 2000).period == 20);
    }
}

TEST_CASE("ATtiny85 Timer1: its own top, two outputs and the 64 MHz clock", "[avr]") {
    Bench b("attiny85");
    b.output("PB1");
    b.output("PB4");
    b.output("PB0");
    b.set("OCR1C", 199);
    b.set("OCR1A", 50);
    b.set("TCCR1", 0x51); // PWM1A, COM1A = 01 (both outputs), no prescaler
    auto w = b.wave("PB1", 2000, 10000);
    CHECK(w.period == 200);
    CHECK(w.high == Approx(50).margin(1));
    w = b.wave("PB0", 2000, 10000);
    CHECK(w.high == Approx(150).margin(1)); // the inverted one
    b.set("GTCCR", 0x60);                   // PWM1B, COM1B = 10
    b.set("OCR1B", 100);
    CHECK(b.wave("PB4", 2000, 10000).high == Approx(100).margin(1));
    b.set("PLLCSR", 0x02);
    b.run(3200);
    CHECK((b.get("PLLCSR") & 1) == 1);
    b.set("PLLCSR", 0x06);
    b.set("TCCR1", 0x65); // PCK/16 = 4 MHz: 4 cycles for each count
    w = b.wave("PB1", 4000, 20000);
    CHECK(w.period == 800);
}

TEST_CASE("AVR timer flags, interrupts and counters", "[avr]") {
    Bench b;
    b.set("TCCR0B", 0x03); // /64
    b.set("TCNT0", 0);
    b.set("TIFR0", 7);
    b.run(255 * 64);
    CHECK((b.get("TIFR0") & 1) == 0);
    b.run(2 * 64);
    CHECK((b.get("TIFR0") & 1) == 1);
    b.set("TIFR0", 1);
    CHECK((b.get("TIFR0") & 1) == 0);
    // Reading the counter while it runs.
    b.set("TCCR1B", 0x01);
    b.set16("TCNT1", 1000);
    b.run(500);
    CHECK(b.get16("TCNT1") == Approx(1500).margin(3));
    // The interrupt: one entry for each period.
    int entries = 0;
    b.m.onRaise = [&](int irq) { entries += irq == b.m.irqNumber("TIMER2_COMPA"); };
    b.set("OCR2A", 249);
    b.set("TCCR2A", 0x02);
    b.set("TCCR2B", 0x04);
    b.set("TIMSK2", 0x02);
    b.set("SREG", 0x80);
    b.run(16000000 / 10);
    CHECK(entries == 100);
}

TEST_CASE("AVR input capture and external clock", "[avr]") {
    Bench b;
    b.set("TCCR1B", 0x41); // rising edge
    b.input("PB0", false);
    b.set16("TCNT1", 0);
    b.set("TIFR1", 0xFF);
    b.run(777);
    b.input("PB0", true);
    b.run(4);
    CHECK((b.get("TIFR1") & 0x20) != 0);
    CHECK(b.get16("ICR1") == Approx(777).margin(4));
    b.set("TCCR0B", 0x07); // T0 (PD4), rising edges
    b.input("PD4", false);
    b.set("TCNT0", 0);
    for (int i = 0; i < 10; ++i) {
        b.input("PD4", true);
        b.run(20);
        b.input("PD4", false);
        b.run(20);
    }
    CHECK(b.get("TCNT0") == 10);
}

TEST_CASE("AVR external and pin change interrupts", "[avr]") {
    for (const auto& c : chips()) {
        INFO(c.id);
        Bench b(c.id);
        const std::string pin = c.pin("INT0");
        const std::string sense = c.reg("EICRA") >= 0 ? "EICRA" : "MCUCR";
        const char* enable = c.reg("EIMSK") >= 0 ? "EIMSK" : c.reg("GICR") >= 0 ? "GICR" : "GIMSK";
        const char* flags = c.reg("EIFR") >= 0 ? "EIFR" : "GIFR";
        b.input(pin, true);
        b.set(sense, b.bit("ISC01")); // falling edge
        b.set(flags, 0xFF);
        b.input(pin, false);
        CHECK((b.get(flags) & b.bit("INTF0")) != 0);
        b.set(flags, b.bit("INTF0"));
        CHECK((b.get(flags) & b.bit("INTF0")) == 0);
        b.input(pin, true);
        CHECK((b.get(flags) & b.bit("INTF0")) == 0);
        // Low level: again and again while the pin is at 0.
        b.set(sense, 0);
        b.set(enable, b.bit("INT0"));
        b.set("SREG", 0x80);
        b.input(pin, false);
        const Cycle before = b.m.cycle();
        int entries = 0;
        while (b.m.cycle() < before + 200) {
            const auto pc = b.m.pc();
            b.m.step();
            entries += pc >= std::uint32_t(64 * c.vectorBytes / 2) && b.m.pc() < std::uint32_t(64 * c.vectorBytes / 2);
        }
        CHECK(entries >= 10);
    }
    // Two pins of the same group, and another group.
    Bench b;
    b.set("PCMSK1", 0x0C);
    b.input("PC2", true);
    b.input("PC1", true);
    b.set("PCIFR", 7);
    b.input("PC1", false);
    CHECK(b.get("PCIFR") == 0);
    b.input("PC2", false);
    CHECK(b.get("PCIFR") == 2);
    b.set("PCIFR", 2);
    b.m.setInput(Machine::parsePin("PC3"), true, true); // quiet: it already was there
    CHECK(b.get("PCIFR") == 0);
}

TEST_CASE("AVR serial port: bytes, time and the wave on the pin", "[avr]") {
    Bench b;
    std::string sent;
    b.m.onSerial = [&](int usart, std::uint8_t byte) {
        CHECK(usart == 0);
        sent += char(byte);
    };
    b.set16("UBRR0", 103); // 9600 baud
    b.set("UCSR0C", 0x06);
    b.set("UCSR0B", 0x18);
    b.run(100);
    b.edges.clear();
    b.set("UDR0", 0x55);
    b.run(3);
    CHECK((b.get("UCSR0A") & 0x20) != 0); // room for the next one at once
    b.set("UDR0", 'B');
    CHECK((b.get("UCSR0A") & 0x20) == 0);
    b.run(10 * 1664 - 10);
    CHECK(sent.empty());
    b.run(20);
    CHECK(sent == "U");
    b.run(10 * 1664);
    CHECK(sent == "UB");
    CHECK((b.get("UCSR0A") & 0x40) != 0);
    // 0x55, lowest bit first, between start (0) and stop (1): ten halves.
    const auto& e = b.edges["PD1"];
    REQUIRE(e.size() > 10);
    CHECK_FALSE(e[0].high);
    for (size_t i = 1; i < 10; ++i) CHECK(e[i].at - e[i - 1].at == 1664);
    // Receiving.
    std::string incoming = "ok";
    b.m.serialWaiting = [&](int) { return !incoming.empty(); };
    b.m.nextSerial = [&](int, std::uint8_t& byte) {
        if (incoming.empty()) return false;
        byte = std::uint8_t(incoming[0]);
        incoming.erase(0, 1);
        return true;
    };
    b.m.serialArrived();
    CHECK((b.get("UCSR0A") & 0x80) == 0);
    b.run(10 * 1664 + 10);
    CHECK((b.get("UCSR0A") & 0x80) != 0);
    CHECK(b.get("UDR0") == 'o');
    CHECK((b.get("UCSR0A") & 0x80) == 0);
    b.run(10 * 1664 + 10);
    CHECK(b.get("UDR0") == 'k');
}

TEST_CASE("AVR serial port of the old chips shares UBRRH and UCSRC", "[avr]") {
    Bench b("atmega32");
    std::string sent;
    b.m.onSerial = [&](int, std::uint8_t byte) { sent += char(byte); };
    b.set("UBRRH", 1);
    b.set("UBRRL", 0x02);  // 258 + 1
    b.set("UCSRC", 0x86);  // 8 bits; must not touch UBRRH
    b.set("UCSRB", 0x08);
    b.set("UDR", 'x');
    b.run(10 * 259 * 16 - 20);
    CHECK(sent.empty());
    b.run(40);
    CHECK(sent == "x");
}

TEST_CASE("AVR SPI: bits, clock and time", "[avr]") {
    Bench b;
    b.output("PB2");
    b.output("PB3");
    b.output("PB5");
    b.set("SPCR", 0x51); // master, clock/16, mode 0
    b.edges.clear();
    b.input("PB4", true);
    b.set("SPDR", 0xA3);
    b.run(8 * 16 - 4);
    CHECK((b.get("SPSR") & 0x80) == 0);
    b.run(8);
    CHECK((b.get("SPSR") & 0x80) != 0);
    CHECK(b.get("SPDR") == 0xFF); // MISO stayed at 1
    CHECK((b.get("SPSR") & 0x80) == 0);
    // MOSI at each rising edge of the clock.
    int byte = 0, rises = 0;
    for (const auto& clock : b.edges["PB5"]) {
        if (!clock.high) continue;
        ++rises;
        bool level = true; // between bytes
        for (const auto& e : b.edges["PB3"])
            if (e.at <= clock.at) level = e.high;
        byte = byte << 1 | level;
    }
    CHECK(rises == 8);
    CHECK(byte == 0xA3);
}

TEST_CASE("AVR I2C hardware: the status codes of the datasheet", "[avr]") {
    struct Bus : TwiBus {
        std::string log;
        bool start(int address, bool read) override {
            log += read ? "r" : "w";
            return address == 0x27;
        }
        bool write(std::uint8_t byte) override {
            log += char(byte);
            return true;
        }
        std::uint8_t read(bool) override { return 0x5A; }
        void stop() override { log += "."; }
    } bus;
    Bench b;
    b.m.twi = &bus;
    b.set("TWBR", 72); // 100 kHz: 160 cycles a bit
    const auto go = [&](int control) {
        b.set("TWCR", control | 0x84);
        CHECK((b.get("TWCR") & 0x80) == 0);
        b.run(160 * 10);
        CHECK((b.get("TWCR") & 0x80) != 0);
        return b.get("TWSR") & 0xF8;
    };
    CHECK((b.get("TWSR") & 0xF8) == 0xF8);
    CHECK(go(0x20) == 0x08);
    b.set("TWDR", 0x27 << 1);
    CHECK(go(0) == 0x18);
    b.set("TWDR", 'A');
    CHECK(go(0) == 0x28);
    CHECK(go(0x20) == 0x10); // repeated start
    b.set("TWDR", 0x27 << 1 | 1);
    CHECK(go(0) == 0x40);
    CHECK(go(0x40) == 0x50);
    CHECK(b.get("TWDR") == 0x5A);
    CHECK(go(0) == 0x58);
    b.set("TWCR", 0x94); // stop
    CHECK((b.get("TWCR") & 0x10) == 0);
    CHECK(bus.log == "wAr.");
    b.set("TWCR", 0xA4);
    b.set("TWDR", 0x33); // too early: refused, and TWWC says so
    CHECK((b.get("TWCR") & 0x08) != 0);
    CHECK(b.get("TWDR") != 0x33);
    b.run(1600);
    CHECK((b.get("TWSR") & 0xF8) == 0x08);
    b.set("TWDR", 0x10 << 1);
    CHECK((b.get("TWCR") & 0x08) == 0);
    CHECK(go(0) == 0x20); // nobody there
}

TEST_CASE("AVR analog to digital converter", "[avr]") {
    Bench b;
    b.m.setSupply(5.0, 4.0);
    b.m.setVoltage(b.m.pinOf("ADC3"), 1.25);
    const auto convert = [&](int mux) {
        b.set("ADMUX", mux);
        b.set("ADCSRA", 0xD7); // start, /128
        const Cycle before = b.m.cycle();
        while (b.get("ADCSRA") & 0x40) b.run(8);
        CHECK(double(b.m.cycle() - before) <= 25 * 128 + 8);
        return b.get16("ADC");
    };
    CHECK(convert(0x43) == 256);  // AVcc
    CHECK(convert(0x03) == 320);  // AREF
    CHECK(convert(0xC3) == 1023); // 1,1 V: over the top
    CHECK(convert(0x4E) == 225);  // the internal 1,1 V
    CHECK(convert(0x63) == 256 << 6);
    // 13 clocks each after the first, one after another.
    int done = 0;
    b.m.onRaise = nullptr;
    b.set("ADMUX", 0x43);
    b.set("ADCSRB", 0);
    b.set("ADCSRA", 0xF4); // free running, /16
    for (int i = 0; i < 13 * 16 * 100 / 4; ++i) {
        b.run(4);
        if (b.get("ADCSRA") & 0x10) {
            ++done;
            b.set("ADCSRA", 0xB4);
        }
    }
    CHECK(done == Approx(100).margin(1));
}

TEST_CASE("AVR converter started by a timer, and the differential inputs", "[avr]") {
    Bench b;
    b.m.setVoltage(b.m.pinOf("ADC0"), 2.5);
    b.set("ADMUX", 0x40);
    b.set("ADCSRB", 0x03); // Timer0 compare A
    b.set("ADCSRA", 0xA4);
    b.run(1000);
    CHECK((b.get("ADCSRA") & 0x10) == 0);
    b.set("OCR0A", 100);
    b.set("TCCR0B", 0x02);
    b.run(3000);
    CHECK((b.get("ADCSRA") & 0x10) != 0);
    CHECK(b.get16("ADC") == 512);

    Bench t("attiny85");
    t.m.setVoltage(t.m.pinOf("ADC2"), 0.30);
    t.m.setVoltage(t.m.pinOf("ADC3"), 0.20);
    t.set("ADMUX", 0x07); // ADC2 - ADC3, 20x, Vcc
    t.set("ADCSRA", 0xC4);
    t.run(1000);
    CHECK(t.get16("ADC") == Approx(0.1 * 20 / 5 * 1024).margin(1));

    Bench g("atmega2560");
    g.m.setVoltage(g.m.pinOf("ADC9"), 2.0);
    g.set("ADMUX", 0x41);
    g.set("ADCSRB", 0x08);
    g.set("ADCSRA", 0xC4);
    g.run(1000);
    CHECK(g.get16("ADC") == 409);
}

TEST_CASE("AVR analog comparator", "[avr]") {
    Bench b;
    const PinRef plus = b.m.pinOf("AIN0"), minus = b.m.pinOf("AIN1");
    b.set("ACSR", 0x03); // rising
    b.m.setVoltage(minus, 2.0);
    b.m.setVoltage(plus, 1.0);
    CHECK((b.get("ACSR") & 0x30) == 0);
    b.m.setVoltage(plus, 3.0);
    CHECK((b.get("ACSR") & 0x30) == 0x30);
    b.set("ACSR", 0x53); // against the internal 1,1 V
    CHECK((b.get("ACSR") & 0x20) == 0);
    b.m.setVoltage(minus, 1.0);
    CHECK((b.get("ACSR") & 0x20) != 0);
}

TEST_CASE("AVR EEPROM and watchdog", "[avr]") {
    for (const auto& c : chips()) {
        INFO(c.id);
        Bench b(c.id);
        b.set(c.reg("EEARL") >= 0 ? "EEARL" : "EEAR", 5);
        b.set("EEDR", 0x3C);
        b.set("EECR", 2); // without the first step nothing happens
        CHECK((b.get("EECR") & 2) == 0);
        b.set("EECR", 4);
        b.set("EECR", 2 | 4);
        CHECK((b.get("EECR") & 2) != 0);
        b.run(Cycle(kClock * 3e-3));
        CHECK((b.get("EECR") & 2) != 0);
        b.run(Cycle(kClock * 0.5e-3));
        CHECK((b.get("EECR") & 2) == 0);
        b.set("EEDR", 0);
        b.set("EECR", 1);
        CHECK(b.get("EEDR") == 0x3C);

        const std::string dog = c.reg("WDTCSR") >= 0 ? "WDTCSR" : "WDTCR";
        const std::string why = c.reg("MCUSR") >= 0 ? "MCUSR" : "MCUCSR";
        b.set(dog, 0x18);
        b.set(dog, 0x08 | 1); // reset after 32 ms
        b.run(Cycle(kClock * 31e-3));
        CHECK((b.get(why) & 8) == 0);
        b.run(Cycle(kClock * 2e-3));
        CHECK((b.get(why) & 8) != 0);
    }
}

TEST_CASE("AVR sleep: the watchdog wakes the deep one, a timer the light one", "[avr]") {
    // sleep; then inc r20 and back to sleep, for ever.
    const auto prepare = [](Bench& b) {
        std::vector<std::uint8_t> code(256, 0);
        const auto put = [&](size_t word, int v) {
            code[2 * word] = std::uint8_t(v);
            code[2 * word + 1] = std::uint8_t(v >> 8);
        };
        for (size_t i = 0; i < 100; ++i) put(i, 0x9518);
        put(100, 0x9588); // sleep
        put(101, 0x9543); // inc r20
        put(102, 0xCFFD);
        b.m.loadFlash(code);
        b.m.jumpTo(100);
        b.set("SREG", 0x80);
    };
    Bench b;
    b.set("TCCR0B", 0x03);
    b.set("TIMSK0", 1);
    b.set("SMCR", 0x01); // idle
    prepare(b);
    b.run(256 * 64 * 10 + 100);
    CHECK(b.m.memory(20) == Approx(10).margin(1));

    Bench d;
    d.set("TCCR0B", 0x03);
    d.set("TIMSK0", 1);
    d.set("SMCR", 0x05); // power-down: Timer0 stands still
    d.set("WDTCSR", 0x18);
    d.set("WDTCSR", 0x40); // interrupt every 16 ms
    prepare(d);
    d.run(Cycle(kClock * 0.1));
    CHECK(d.m.memory(20) == Approx(6).margin(1));
}

TEST_CASE("A program that leaves its own code stops", "[avr]") {
    Machine m(*chip("atmega328p"), kClock);
    m.loadFlash(program({0x0000, 0x0000}));
    CHECK_FALSE(m.run(100));
}

TEST_CASE("Nonsense in the flash and in the registers never breaks the simulator", "[avr]") {
    std::mt19937 random(7);
    for (const auto& c : chips()) {
        INFO(c.id);
        std::vector<std::uint8_t> flash(c.flashEnd + 1);
        for (auto& b : flash) b = std::uint8_t(random());
        Machine m(c, kClock);
        m.loadFlash(flash);
        for (int i = 0; i < 300 && m.run(m.cycle() + 300); ++i) {
            m.writeData(int(0x20 + random() % (c.ramStart - 0x20)), std::uint8_t(random()));
            const PinRef pin{int(random() % Machine::kPorts), int(random() % 8)};
            m.setInput(pin, random() & 1, random() % 4 == 0);
            m.setVoltage(pin, double(random() % 500) / 100);
        }
        CHECK(m.cycle() > 0);
    }
}

TEST_CASE("CLKPR divides the clock only inside its timed sequence", "[avr][clock]") {
    Bench b;
    const int reg = b.m.chip().reg("CLKPR");
    CHECK(b.m.frequency() == kClock);
    // Without CLKPCE, nothing.
    b.set("CLKPR", 0x03);
    CHECK(b.get("CLKPR") == 0);
    // CLKPCE with other bits, neither.
    b.set("CLKPR", 0x83);
    b.set("CLKPR", 0x03);
    CHECK(b.m.frequency() == kClock);
    // The right way.
    b.set("CLKPR", 0x80);
    CHECK(b.get("CLKPR") == 0x80);
    b.set("CLKPR", 0x03);
    CHECK(b.get("CLKPR") == 0x03);
    CHECK(b.m.frequency() == kClock / 8);
    // Too late.
    b.set("CLKPR", 0x80);
    b.m.run(b.m.cycle() + 20);
    b.set("CLKPR", 0x00);
    CHECK(b.m.memory(reg) == 0x03);
    CHECK(b.m.frequency() == kClock / 8);
    // Values from 9 on are reserved.
    b.set("CLKPR", 0x80);
    b.set("CLKPR", 0x09);
    CHECK(b.m.frequency() == kClock / 8);
}

TEST_CASE("the clock divider: every value, the CKDIV8 fuse, and the time", "[avr][clock]") {
    for (const char* id : {"atmega328p", "atmega1284p", "atmega2560", "attiny85", "attiny84", "attiny2313"}) {
        INFO(id);
        Bench b(id);
        for (int n = 0; n <= 8; ++n) {
            b.set("CLKPR", 0x80);
            b.set("CLKPR", n);
            CHECK(b.m.frequency() == kClock / (1 << n));
        }
        Machine m(*chip(id), 8e6, true);
        CHECK(m.frequency() == 1e6);
        CHECK(m.memory(m.chip().reg("CLKPR")) == 3);
    }
    // No CLKPR there: the fuse does not exist.
    CHECK(Machine(*chip("atmega8"), 8e6, true).frequency() == 8e6);

    Bench b;
    const double before = b.m.seconds(b.m.cycle());
    b.run(16000);
    CHECK(b.m.seconds(b.m.cycle()) - before == Approx(1e-3).epsilon(1e-3));
    b.set("CLKPR", 0x80);
    b.set("CLKPR", 4); // 1 MHz
    const double at = b.m.seconds(b.m.cycle());
    CHECK(at - before == Approx(1e-3).epsilon(1e-2));
    b.m.run(b.m.cycle() + 1); // it has seen the change
    b.run(1000);
    CHECK(b.m.seconds(b.m.cycle()) - at == Approx(1e-3).epsilon(1e-2));
}

TEST_CASE("what has its own time does not follow the divider", "[avr][clock]") {
    // Watchdog, 16 ms, as an interrupt.
    Bench b;
    b.set("WDTCSR", 0x18);
    b.set("WDTCSR", 0x40);
    const double start = b.m.seconds(b.m.cycle());
    b.run(80000); // 5 ms at 16 MHz
    b.set("CLKPR", 0x80);
    b.set("CLKPR", 4);
    b.m.run(b.m.cycle() + 1);
    while (!(b.get("WDTCSR") & 0x80)) b.run(10);
    CHECK(b.m.seconds(b.m.cycle()) - start == Approx(16e-3).epsilon(0.01));

    // EEPROM, 3.4 ms.
    Bench e;
    e.set("EECR", 4);
    e.set("EECR", 2);
    const double write = e.m.seconds(e.m.cycle());
    e.set("CLKPR", 0x80);
    e.set("CLKPR", 8);
    e.m.run(e.m.cycle() + 1);
    while (e.get("EECR") & 2) e.run(1);
    CHECK(e.m.seconds(e.m.cycle()) - write == Approx(3.4e-3).epsilon(0.02));

    // Timer2 with the 32 kHz crystal counts the same; Timer0 goes with the CPU.
    Bench t;
    t.set("ASSR", 0x20);
    t.set("TCCR2B", 1);
    t.set("TCCR0B", 5); // 1024
    t.set("CLKPR", 0x80);
    t.set("CLKPR", 3);
    t.m.run(t.m.cycle() + 1);
    t.set("TCNT2", 0);
    t.set("TCNT0", 0);
    t.run(Cycle(2e6 * 0.005));
    CHECK(t.get("TCNT2") == Approx(163).margin(2)); // 32768 Hz · 5 ms
    CHECK(t.get("TCNT0") == Approx(9).margin(1));   // 2 MHz / 1024 · 5 ms

    // The 64 MHz of the PLL of the ATtiny85.
    Bench p("attiny85");
    p.set("PLLCSR", 0x02);
    p.set("PLLCSR", 0x06);
    p.set("TCCR1", 15); // 64 MHz / 16384
    p.set("CLKPR", 0x80);
    p.set("CLKPR", 4);
    p.m.run(p.m.cycle() + 1);
    p.set("TCNT1", 0);
    p.run(20000); // 20 ms at 1 MHz
    CHECK(p.get("TCNT1") == Approx(78).margin(1));
}

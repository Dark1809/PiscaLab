// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


// The digital blocks (LogicBlocks.cpp): every one against its arithmetic, and
// every one with the same random inputs in the fast mode and in XSPICE.

#include "simc/core/ComponentFactory.h"
#include "simc/core/Digital.h"
#include "simc/core/Netlist.h"
#include "simc/core/Units.h"
#include "simc/sim-digital/EventSimulator.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <random>

using namespace simc;

namespace {

const std::string kBar = "\xCC\x85"; // overline

// A block on the bench: set inputs by name, read outputs as a number.
struct Bench {
    std::unique_ptr<Component> part;
    DigitalComponent* d;
    std::vector<Logic> in, out;
    explicit Bench(const std::string& kind) : part(ComponentFactory::create(kind, "U1")), d(dynamic_cast<DigitalComponent*>(part.get())) {
        REQUIRE(d);
        in.assign(d->inputPins().size(), Logic::Low);
        run();
    }
    void run() { out = d->evaluate(in); }
    size_t index(const std::vector<int>& pins, const std::string& name) const {
        for (size_t i = 0; i < pins.size(); ++i)
            if (d->pins()[size_t(pins[i])].name == name) return i;
        FAIL("no pin " << name << " in " << d->kindId());
        return 0;
    }
    Bench& set(const std::string& pin, int v) {
        in[index(d->inputPins(), pin)] = v ? Logic::High : Logic::Low;
        return *this;
    }
    // "A", 4 -> A0 to A3
    Bench& bus(const std::string& name, int bits, int v) {
        for (int i = 0; i < bits; ++i) set(name + std::to_string(i), (v >> i) & 1);
        return *this;
    }
    int get(const std::string& pin) {
        run();
        const Logic v = out[index(d->outputPins(), pin)];
        return v == Logic::High ? 1 : v == Logic::Low ? 0 : -1;
    }
    int number(const std::string& name, int bits) {
        int v = 0;
        for (int i = 0; i < bits; ++i) {
            const int b = get(name + std::to_string(i));
            REQUIRE(b >= 0);
            v |= b << i;
        }
        return v;
    }
    Bench& clock() {
        set("CLK", 0).run();
        set("CLK", 1).run();
        return *this;
    }
};

// Plays recorded levels into one net, in both modes.
class Player final : public DigitalComponent {
public:
    std::vector<std::pair<double, Logic>> steps;
    explicit Player(std::string ref) : DigitalComponent(std::move(ref)) { addPin("Y", "1", PinRole::Output); }
    std::string typeId() const override { return "player"; }
    std::unique_ptr<Component> clone() const override {
        auto c = std::make_unique<Player>(reference());
        c->steps = steps;
        copyDigitalInto(*c);
        return c;
    }
    std::vector<Logic> evaluate(const std::vector<Logic>&) override { return {}; }
    bool isSource() const override { return true; }
    std::vector<std::pair<double, std::vector<Logic>>> schedule(double) const override {
        std::vector<std::pair<double, std::vector<Logic>>> v;
        for (const auto& [t, l] : steps) v.push_back({t, {l}});
        return v;
    }
    std::string spiceLine(const std::vector<std::string>& nd) const override {
        std::string s = "V" + tag() + " " + tag() + "_a 0 PWL(";
        double last = 0;
        for (const auto& [t, l] : steps) {
            const double v = l == Logic::High ? 1 : 0;
            if (t > 0) s += " " + toSpiceNumber(t - 0.5e-9) + " " + toSpiceNumber(last) + " " + toSpiceNumber(t + 0.5e-9) + " " + toSpiceNumber(v);
            else s += "0 " + toSpiceNumber(v);
            last = v;
        }
        return s + ")\n" + spiceName() + " [" + tag() + "_a] [" + nd[0] + "] m_play";
    }
    std::vector<std::string> spiceModelLines() const override { return {".model m_play adc_bridge(in_low=0.5 in_high=0.5)"}; }
};

} // namespace

TEST_CASE("gates with 3 and 4 inputs", "[blocks]") {
    const std::pair<const char*, std::function<bool(int, int)>> gates[] = {
        {"and", [](int n, int all) { return n == all; }}, {"nand", [](int n, int all) { return n != all; }},
        {"or", [](int n, int) { return n != 0; }},        {"nor", [](int n, int) { return n == 0; }}};
    for (const auto& [name, f] : gates)
        for (int inputs : {3, 4}) {
            Bench b(name + std::to_string(inputs));
            CHECK(b.d->kindId() == name + std::to_string(inputs));
            CHECK(b.d->clone()->pinCount() == inputs + 1);
            REQUIRE(int(b.in.size()) == inputs);
            for (int n = 0; n < 1 << inputs; ++n) {
                for (int i = 0; i < inputs; ++i) b.in[size_t(i)] = (n >> i) & 1 ? Logic::High : Logic::Low;
                CHECK(b.get("Y") == int(f(n, (1 << inputs) - 1)));
            }
        }
}

TEST_CASE("decoders, encoders and code converters", "[blocks]") {
    for (const auto& [kind, bits] : {std::pair{"dec3to8", 3}, std::pair{"dec4to16", 4}}) {
        Bench b(kind);
        for (int n = 0; n < 1 << bits; ++n) {
            CHECK(b.set("E" + kBar, 0).bus("A", bits, n).number("Y", 1 << bits) == 1 << n);
            CHECK(b.set("E" + kBar, 1).number("Y", 1 << bits) == 0);
        }
    }
    Bench decimal("decbcd"), bcd("bcd7seg"), hex("hex7seg"), tens("bin2bcd"), toGray("bin2gray"), fromGray("gray2bin");
    const auto segments = [](Bench& b) {
        std::string s;
        for (const char* p : {"a", "b", "c", "d", "e", "f", "g"})
            if (b.get(p) == 1) s += p;
        return s;
    };
    const char* digits[] = {"abcdef", "bc", "abdeg", "abcdg", "bcfg", "acdfg", "acdefg", "abc",
                            "abcdefg", "abcdfg", "abcefg", "cdefg", "adef", "bcdeg", "adefg", "aefg"};
    for (int n = 0; n < 16; ++n) {
        INFO(n);
        CHECK(decimal.bus("A", 4, n).number("Y", 10) == (n < 10 ? 1 << n : 0));
        CHECK(segments(hex.bus("A", 4, n)) == digits[n]);
        CHECK(segments(bcd.bus("A", 4, n)) == (n < 10 ? digits[n] : ""));
        CHECK(tens.bus("B", 4, n).number("U", 4) == n % 10);
        CHECK(tens.get("T") == n / 10);
        CHECK(toGray.bus("B", 4, n).number("G", 4) == (n ^ (n >> 1)));
        CHECK(fromGray.bus("G", 4, n ^ (n >> 1)).number("B", 4) == n);
    }
    Bench plain("enc8to3");
    for (int i = 0; i < 8; ++i) CHECK(plain.bus("D", 8, 1 << i).number("A", 3) == i);
    for (const auto& [kind, inputs, outputs] : {std::tuple{"prienc4", 4, 2}, std::tuple{"prienc8", 8, 3}, std::tuple{"encbcd", 10, 4}}) {
        Bench b(kind);
        for (int n = 0; n < 1 << inputs; ++n) {
            int top = 0;
            for (int i = 0; i < inputs; ++i)
                if ((n >> i) & 1) top = i;
            const bool ok = b.bus("D", inputs, n).number("A", outputs) == top && b.get("V") == int(n != 0);
            if (!ok) FAIL_CHECK(kind << " with inputs " << n);
        }
    }
}

TEST_CASE("multiplexers and demultiplexers", "[blocks]") {
    for (const auto& [mux, demux, bits] : {std::tuple{"mux8", "demux8", 3}, std::tuple{"mux16", "demux16", 4}}) {
        Bench m(mux), d(demux);
        const int count = 1 << bits;
        for (int s = 0; s < count; ++s) {
            CHECK(m.bus("S", bits, s).bus("D", count, 1 << s).get("Y") == 1);
            CHECK(m.bus("D", count, ~(1 << s)).get("Y") == 0);
            CHECK(d.bus("S", bits, s).set("D", 1).number("Y", count) == 1 << s);
            CHECK(d.set("D", 0).number("Y", count) == 0);
        }
    }
    Bench q("mux2x4");
    q.bus("A", 4, 5).bus("B", 4, 12);
    CHECK(q.set("S", 0).number("Y", 4) == 5);
    CHECK(q.set("S", 1).number("Y", 4) == 12);
}

TEST_CASE("arithmetic blocks do the arithmetic", "[blocks]") {
    Bench ha("halfadd"), fa("fulladd"), hs("halfsub"), fs("fullsub"), c1("comp1");
    for (int n = 0; n < 8; ++n) {
        const int a = n & 1, b = (n >> 1) & 1, c = n >> 2;
        CHECK(ha.set("A", a).set("B", b).get("S") + 2 * ha.get("CO") == a + b);
        CHECK(fa.set("A", a).set("B", b).set("CI", c).get("S") + 2 * fa.get("CO") == a + b + c);
        CHECK(hs.set("A", a).set("B", b).get("D") - 2 * hs.get("BO") == a - b);
        CHECK(fs.set("A", a).set("B", b).set("BI", c).get("D") - 2 * fs.get("BO") == a - b - c);
        c1.set("A", a).set("B", b);
        CHECK((c1.get("A>B") == int(a > b) && c1.get("A=B") == int(a == b) && c1.get("A<B") == int(a < b)));
    }
    Bench add("add4"), both("addsub4"), mul("mul4"), cmp("comp4"), bcd("addbcd"), alu("alu4");
    const auto wrong = [](const char* what, int a, int b) { FAIL_CHECK(what << " with " << a << " and " << b); };
    const auto sign = [](int v) { return v >= 8 ? v - 16 : v; };
    for (int a = 0; a < 16; ++a)
        for (int b = 0; b < 16; ++b) {
            for (int c : {0, 1}) {
                if (add.bus("A", 4, a).bus("B", 4, b).set("CI", c).number("S", 4) + 16 * add.get("CO") != a + b + c) wrong("add4", a, b);
                if (a < 10 && b < 10 && bcd.bus("A", 4, a).bus("B", 4, b).set("CI", c).number("S", 4) + 10 * bcd.get("CO") != a + b + c)
                    wrong("addbcd", a, b);
                both.bus("A", 4, a).bus("B", 4, b).set("SUB", c);
                const int exact = c ? sign(a) - sign(b) : sign(a) + sign(b);
                if (both.number("S", 4) != ((c ? a - b : a + b) & 15) || both.get("CO") != int(c ? a >= b : a + b > 15) ||
                    both.get("V") != int(exact < -8 || exact > 7))
                    wrong("addsub4", a, b);
            }
            if (mul.bus("A", 4, a).bus("B", 4, b).number("P", 8) != a * b) wrong("mul4", a, b);
            cmp.bus("A", 4, a).bus("B", 4, b);
            if (cmp.get("A>B") != int(a > b) || cmp.get("A=B") != int(a == b) || cmp.get("A<B") != int(a < b)) wrong("comp4", a, b);
            const int results[] = {a + b, (a - b) & 15, a & b, a | b, a ^ b, ~a & 15, a * 2, b};
            for (int s = 0; s < 8; ++s) {
                alu.bus("A", 4, a).bus("B", 4, b).bus("S", 3, s);
                const int carry = s == 1 ? int(a >= b) : results[s] >> 4;
                if (alu.number("F", 4) != (results[s] & 15) || alu.get("CO") != carry || alu.get("Z") != int((results[s] & 15) == 0))
                    wrong("alu4", a, b);
            }
        }
    Bench parity("parity8");
    for (int n = 0; n < 256; ++n)
        if (parity.bus("D", 8, n).get("P") != __builtin_popcount(unsigned(n)) % 2 || parity.get("P" + kBar) == parity.get("P"))
            wrong("parity8", n, 0);
}

TEST_CASE("latches and flip-flops with controls", "[blocks]") {
    const std::string notQ = "Q" + kBar;
    Bench nand("srnand");
    nand.set("S" + kBar, 1).set("R" + kBar, 1).run();
    CHECK(nand.set("S" + kBar, 0).get("Q") == 1);
    CHECK(nand.set("S" + kBar, 1).get("Q") == 1);
    CHECK(nand.set("R" + kBar, 0).get("Q") == 0);
    Bench gated("srgate");
    CHECK(gated.set("S", 1).get("Q") == 0);
    CHECK(gated.set("EN", 1).get("Q") == 1);
    CHECK(gated.set("R", 1).get("Q") == -1); // both at once: not allowed
    Bench latch("dlatch");
    CHECK(latch.set("D", 1).get("Q") == 0);
    CHECK(latch.set("EN", 1).get("Q") == 1);
    CHECK(latch.set("D", 0).get("Q") == 0);
    CHECK(latch.set("EN", 0).get(notQ) == 1);
    CHECK(latch.set("D", 1).get("Q") == 0);
    for (const char* kind : {"dffpc", "jkffpc", "tffpc"}) {
        INFO(kind);
        Bench f(kind);
        CHECK(f.set("PR", 1).get("Q") == 1);
        CHECK(f.set("PR", 0).get("Q") == 1);
        CHECK(f.set("CLR", 1).get("Q") == 0);
        CHECK(f.set("CLR", 0).get(notQ) == 1);
    }
    Bench d("dffpc"), t("tffpc"), jk("jkffpc"), falling("jkffn");
    CHECK(d.set("D", 1).get("Q") == 0);
    CHECK(d.clock().get("Q") == 1);
    t.set("T", 1);
    CHECK(t.clock().get("Q") == 1);
    CHECK(t.clock().get("Q") == 0);
    CHECK(jk.set("J", 1).clock().get("Q") == 1);
    CHECK(jk.set("K", 1).clock().get("Q") == 0);
    const std::string clk = "CLK" + kBar;
    falling.set("J", 1).set("K", 1);
    CHECK(falling.set(clk, 1).get("Q") == 0);
    CHECK(falling.set(clk, 0).get("Q") == 1); // on the way down
    CHECK(falling.set(clk, 1).get("Q") == 1);
}

TEST_CASE("registers, counters and RAM", "[blocks]") {
    Bench r("reg8"), s("sipo8"), p("piso8"), u("shift4");
    CHECK(r.bus("D", 8, 0xA5).number("Q", 8) == 0);
    CHECK(r.clock().number("Q", 8) == 0xA5);
    CHECK(r.set("CLR", 1).number("Q", 8) == 0);
    for (int i = 7; i >= 0; --i) s.set("D", (0xC5 >> i) & 1).clock();
    CHECK(s.number("Q", 8) == 0xC5); // first bit in ends in Q7
    p.bus("D", 8, 0xC5).set("LD", 1).clock().set("LD", 0);
    int read = 0;
    for (int i = 0; i < 8; ++i) {
        read = read * 2 + p.get("Q");
        p.clock();
    }
    CHECK(read == 0xC5);
    CHECK(u.bus("D", 4, 6).bus("S", 2, 3).clock().number("Q", 4) == 6);
    CHECK(u.bus("S", 2, 0).clock().number("Q", 4) == 6);
    CHECK(u.set("SR", 1).bus("S", 2, 1).clock().number("Q", 4) == 13);
    CHECK(u.set("SL", 0).bus("S", 2, 2).clock().number("Q", 4) == 6);

    Bench decade("cntbcd"), ud("cntud4"), udd("cntudbcd"), load("cntload4"), wide("cnt8"), ring("ring4"), john("johnson4");
    int carries = 0;
    for (int i = 1; i <= 25; ++i) {
        const int before = decade.get("CO");
        CHECK(decade.clock().number("Q", 4) == i % 10);
        carries += before == 0 && decade.get("CO") == 1;
        CHECK(ud.clock().number("Q", 4) == i % 16);
        CHECK(ud.get("TC") == int(i % 16 == 15));
        CHECK(udd.clock().number("Q", 4) == i % 10);
        CHECK(udd.get("TC") == int(i % 10 == 9));
        CHECK(load.clock().number("Q", 4) == i % 16);
        CHECK(load.get("TC") == int(i % 16 == 15));
        CHECK(ring.clock().number("Q", 4) == 1 << (i - 1) % 4);
        const int johnson[] = {0, 1, 3, 7, 15, 14, 12, 8};
        CHECK(john.clock().number("Q", 4) == johnson[i % 8]);
    }
    CHECK(carries == 2); // once at 10 and once at 20
    CHECK(load.bus("D", 4, 12).set("LD", 1).clock().number("Q", 4) == 12);
    ud.set("CLR", 1).run();
    udd.set("CLR", 1).run();
    ud.set("CLR", 0).set("DN", 1);
    udd.set("CLR", 0).set("DN", 1);
    for (int i = 1; i <= 12; ++i) {
        CHECK(ud.clock().number("Q", 4) == 16 - i);
        CHECK(udd.clock().number("Q", 4) == (20 - i) % 10);
    }
    for (int i = 1; i <= 260; ++i) wide.clock();
    CHECK(wide.number("Q", 8) == 4);

    Bench ram("ram16x4");
    for (int a = 0; a < 16; ++a) {
        ram.bus("A", 4, a).bus("D", 4, (a * 7 + 3) & 15).run();
        ram.set("WE", 1).run();
        ram.set("WE", 0).run();
    }
    ram.bus("D", 4, 0);
    for (int a = 0; a < 16; ++a) CHECK(ram.bus("A", 4, a).number("Q", 4) == ((a * 7 + 3) & 15));
}

TEST_CASE("tri-state buffers share a wire", "[blocks]") {
    for (bool accurate : {false, true}) {
        INFO(accurate);
        Circuit c;
        auto& a = c.adopt(ComponentFactory::create("tribuf", "U1"));
        auto& b = c.adopt(ComponentFactory::create("tribuf", "U2"));
        const auto level = [&](const char* ref, PinRef to, int v) {
            auto& sw = c.adopt(ComponentFactory::create("lswitch", ref));
            sw.setParameter("state", v);
            c.connect(sw.pin(0), to);
        };
        level("SW1", a.pin("A"), 0);
        level("SW2", a.pin("EN"), 0); // off: its 0 stays off the wire
        level("SW3", b.pin("A"), 1);
        level("SW4", b.pin("EN"), 1);
        c.connect(a.pin("Y"), b.pin("Y"));
        c.setNetLabel(a.pin("Y"), "bus");
        SimulationResult r;
        if (accurate) {
            Diagnostics d;
            r = NgspiceEngine::instance().run(NetlistGenerator::generate(c, TranAnalysis::fromSamples(1e-6, 100), d));
        } else {
            r = digital::EventSimulator().run(c, 1e-6);
        }
        REQUIRE(r.ok());
        CHECK(valueAt(r.digital.at("bus"), 0.9e-6) == Logic::High);
    }
}

namespace {
// Plays random flips into the inputs of a block, one every microsecond, in both
// modes, and compares the outputs just before the next flip. `loose`: an input
// left without a wire, or -1.
struct Comparison {
    int different = 0;
    int moved = 0;
    int known = 0; // times an output was 0 or 1
    std::string first;
};

Comparison compareModes(const std::string& kind, int loose) {
    constexpr int kSteps = 120;
    constexpr double kStep = 1e-6;
    std::mt19937 random(12345);
    Circuit c;
    auto& block = c.adopt(ComponentFactory::create(kind, "U1"));
    std::vector<Player*> players;
    const auto inputs = dynamic_cast<DigitalComponent&>(block).inputPins();
    size_t clock = inputs.size();
    for (int i = 0; i < block.pinCount(); ++i) {
        if (block.pins()[size_t(i)].role != PinRole::Input) {
            c.setNetLabel(block.pin(i), "o" + std::to_string(i));
            continue;
        }
        if (i == loose) continue;
        // The clock is worth more flips, or registers would hardly move.
        if (block.pins()[size_t(i)].name.rfind("CLK", 0) == 0) clock = players.size();
        auto p = std::make_unique<Player>("P" + std::to_string(i));
        // S and R active together is not a state to start from: which way the
        // latch falls is not defined.
        p->steps.push_back({0.0, kind == "srnand" ? Logic::High : Logic::Low});
        players.push_back(p.get());
        c.connect(c.adopt(std::move(p)).pin(0), block.pin(i));
    }
    for (int k = 1; k < kSteps && !players.empty(); ++k) {
        size_t which = random() % players.size();
        if (clock < players.size() && random() % 2) which = clock;
        auto& steps = players[which]->steps;
        steps.push_back({k * kStep, steps.back().second == Logic::High ? Logic::Low : Logic::High});
    }
    const SimulationResult fast = digital::EventSimulator().run(c, kSteps * kStep);
    Diagnostics d;
    const Netlist nl = NetlistGenerator::generate(c, TranAnalysis::fromSamples(kSteps * kStep, kSteps), d);
    const SimulationResult slow = NgspiceEngine::instance().run(nl);
    if (!slow.ok()) FAIL_CHECK(nl.text() << slow.log);
    Comparison result;
    for (int i = 0; i < block.pinCount(); ++i) {
        if (block.pins()[size_t(i)].role != PinRole::Output) continue;
        const std::string net = "o" + std::to_string(i);
        REQUIRE(slow.digital.count(net));
        result.moved += int(fast.digital.at(net).size()) > 1;
        for (int k = 0; k < kSteps; ++k) {
            const double t = (k + 0.9) * kStep;
            const Logic a = valueAt(fast.digital.at(net), t), b = valueAt(slow.digital.at(net), t);
            result.known += a == Logic::Low || a == Logic::High;
            if (a != b && ++result.different == 1)
                result.first = block.pins()[size_t(i)].name + " at step " + std::to_string(k) + ": " + std::to_string(int(a)) +
                               " / " + std::to_string(int(b));
        }
    }
    return result;
}

std::vector<std::string> allKinds() {
    std::vector<std::string> kinds{"and2", "or2", "nand2", "nor2", "xor2", "xnor2", "not", "buffer", "and3", "and4", "or3", "or4",
                                   "nand3", "nand4", "nor3", "nor4", "dff", "jkff", "tff", "srlatch", "counter4", "mux2"};
    for (const auto& s : LogicBlock::specs()) kinds.push_back(s.kind);
    return kinds;
}
} // namespace

TEST_CASE("every block gives the same answers in the fast mode and in XSPICE", "[blocks][accurate]") {
    for (const auto& kind : allKinds()) {
        const Comparison r = compareModes(kind, -1);
        INFO(kind << ", first difference: " << r.first);
        CHECK(r.different == 0);
        CHECK(r.moved > 0);
    }
}

TEST_CASE("an input without a wire is neither 0 nor 1, the same in both modes", "[blocks][accurate][loose]") {
    for (const auto& kind : allKinds()) {
        const auto block = ComponentFactory::create(kind, "U1");
        for (int i = 0; i < block->pinCount(); ++i) {
            const auto& pin = block->pins()[size_t(i)];
            if (pin.role != PinRole::Input) continue;
            CHECK_FALSE(pin.optional); // the drawing says that it has no wire
            const Comparison r = compareModes(kind, i);
            INFO(kind << " without " << pin.name << ", first difference: " << r.first << ", " << r.different);
            CHECK(r.different == 0);
        }
    }
}

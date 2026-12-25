// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "simc/core/Digital.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>

namespace simc {

namespace {

using Fn = LogicOp::Fn;
using Names = std::vector<std::string>;

// "D", 0, 3 -> D0 D1 D2 D3
Names bus(const std::string& prefix, int first, int last) {
    Names v;
    for (int i = first; i <= last; ++i) v.push_back(prefix + std::to_string(i));
    return v;
}

Names operator+(Names a, const Names& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::string bit(const std::string& prefix, int i) { return prefix + std::to_string(i); }

// Writes one block: names are pins or internal signals, created on first use.
class Builder {
public:
    Builder(const std::string& kind, const std::string& title, const std::string& group, int halfWidth, Names left,
            Names bottom, Names right) {
        s_.kind = kind;
        s_.title = title;
        s_.group = group;
        s_.halfWidth = halfWidth;
        s_.left = std::move(left);
        s_.bottom = std::move(bottom);
        s_.right = std::move(right);
        for (const auto* side : {&s_.left, &s_.bottom, &s_.right})
            for (const auto& name : *side) signal(name);
    }

    // Gates. Without a name for the output, they make one up and return it.
    std::string inv(const std::string& a, const std::string& out = {}) {
        if (!out.empty()) return gate(Fn::Inv, {a}, out);
        auto [it, isNew] = inverted_.emplace(a, "n_" + std::to_string(signal(a)));
        if (isNew) gate(Fn::Inv, {a}, it->second);
        return it->second;
    }
    std::string and_(const Names& in, const std::string& out = {}) { return gate(in.size() == 1 ? Fn::Buf : Fn::And, in, out); }
    std::string or_(const Names& in, const std::string& out = {}) { return gate(in.size() == 1 ? Fn::Buf : Fn::Or, in, out); }
    std::string nor_(const Names& in, const std::string& out = {}) { return gate(Fn::Nor, in, out); }
    std::string xor_(const Names& in, const std::string& out = {}) { return gate(Fn::Xor, in, out); }
    // select ? b : a
    std::string mux(const std::string& select, const std::string& a, const std::string& b, const std::string& out = {}) {
        return or_({and_({inv(select), a}), and_({select, b})}, out);
    }

    void dff(const std::string& d, const std::string& clock, const std::string& set, const std::string& reset,
             const std::string& q, const std::string& notQ = {}) {
        op(Fn::Dff, {d, clock, set, reset}, {q, notQ});
        if (!notQ.empty()) inverted_[q] = notQ;
    }
    void latch(const std::string& d, const std::string& enable, const std::string& q, const std::string& notQ = {}) {
        op(Fn::Latch, {d, enable}, {q, notQ});
    }
    void srLatch(const std::string& s, const std::string& r, const std::string& enable, const std::string& q, const std::string& notQ) {
        op(Fn::SrLatch, {s, r, enable}, {q, notQ});
    }
    void tri(const std::string& d, const std::string& enable, const std::string& out) { op(Fn::Tri, {d, enable}, {out}); }

    // AND of the bits of `inputs` (first = weight 1) that says "the number is n".
    // `with` are more signals that must be 1.
    std::string minterm(const Names& inputs, int n, const std::string& out = {}, const Names& with = {}) {
        Names in = with;
        for (size_t i = 0; i < inputs.size(); ++i) in.push_back((n >> i) & 1 ? inputs[i] : inv(inputs[i]));
        return and_(in, out);
    }

    // Truth table: bit k of f(number on the inputs) goes to outputs[k].
    void table(const Names& inputs, const Names& outputs, const std::function<unsigned(int)>& f) {
        std::vector<Names> terms(outputs.size());
        for (int n = 0; n < 1 << inputs.size(); ++n) {
            const unsigned y = f(n);
            std::string term;
            for (size_t k = 0; k < outputs.size(); ++k)
                if ((y >> k) & 1) {
                    if (term.empty()) term = minterm(inputs, n);
                    terms[k].push_back(term);
                }
        }
        for (size_t k = 0; k < outputs.size(); ++k) or_(terms[k], outputs[k]);
    }

    // sum and carry of three bits; an empty carry in is 0.
    std::string fullAdder(const std::string& a, const std::string& b, const std::string& carryIn, const std::string& sum,
                          const std::string& carryOut = {}) {
        const std::string half = carryIn.empty() ? xor_({a, b}, sum) : xor_({a, b});
        if (carryIn.empty()) return and_({a, b}, carryOut);
        xor_({half, carryIn}, sum);
        return or_({and_({a, b}), and_({half, carryIn})}, carryOut);
    }

    // Names of the internal signals, for blocks with rows of them.
    std::string fresh() { return "i" + std::to_string(++made_); }
    Names fresh(int count) {
        Names v;
        for (int i = 0; i < count; ++i) v.push_back(fresh());
        return v;
    }

    LogicBlockSpec done() { return std::move(s_); }

private:
    int signal(const std::string& name) {
        if (name.empty()) return -1;
        const auto it = std::find(s_.nets.begin(), s_.nets.end(), name);
        if (it != s_.nets.end()) return int(it - s_.nets.begin());
        s_.nets.push_back(name);
        return int(s_.nets.size()) - 1;
    }
    void op(Fn fn, const Names& in, const Names& out) {
        LogicOp o{fn, {}, {}};
        for (const auto& name : in) o.in.push_back(signal(name));
        for (const auto& name : out) o.out.push_back(signal(name));
        s_.ops.push_back(std::move(o));
    }
    std::string gate(Fn fn, const Names& in, std::string out) {
        if (in.empty()) throw std::logic_error("gate without inputs in block " + s_.kind);
        if (out.empty()) out = fresh();
        op(fn, in, {out});
        return out;
    }

    LogicBlockSpec s_;
    std::map<std::string, std::string> inverted_;
    int made_ = 0;
};

const std::string kEnableLow = "E\xCC\x85"; // E with overline: 0 turns the block on
const std::string kNotQ = "Q\xCC\x85";
const std::string kClockFalling = "CLK\xCC\x85";

// Address -> one output: decoders (without data) and demultiplexers.
LogicBlockSpec decoder(const std::string& kind, const std::string& title, int bits) {
    const Names address = bus("A", 0, bits - 1);
    const int count = 1 << bits;
    Builder b(kind, title, "decoders", 3, address + Names{kEnableLow}, {}, bus("Y", 0, count - 1));
    const std::string on = b.inv(kEnableLow);
    for (int i = 0; i < count; ++i) b.minterm(address, i, bit("Y", i), {on});
    return b.done();
}

LogicBlockSpec demux(const std::string& kind, const std::string& title, int bits, int halfWidth) {
    const Names select = bus("S", 0, bits - 1);
    const int count = 1 << bits;
    Builder b(kind, title, "mux", halfWidth, {"D"}, select, bus("Y", 0, count - 1));
    for (int i = 0; i < count; ++i) b.minterm(select, i, bit("Y", i), {"D"});
    return b.done();
}

LogicBlockSpec multiplexer(const std::string& kind, const std::string& title, int bits, int halfWidth) {
    const Names select = bus("S", 0, bits - 1);
    const int count = 1 << bits;
    Builder b(kind, title, "mux", halfWidth, bus("D", 0, count - 1), select, {"Y"});
    Names terms;
    for (int i = 0; i < count; ++i) terms.push_back(b.minterm(select, i, {}, {bit("D", i)}));
    b.or_(terms, "Y");
    return b.done();
}

// The highest active input wins; V = 1 when there is one.
LogicBlockSpec priorityEncoder(const std::string& kind, const std::string& title, int inputs, int outputs) {
    const Names d = bus("D", 0, inputs - 1);
    Builder b(kind, title, "decoders", 3, d, {}, bus("A", 0, outputs - 1) + Names{"V"});
    std::vector<Names> terms(static_cast<size_t>(outputs));
    for (int i = 1; i < inputs; ++i) {
        Names in{bit("D", i)};
        for (int j = i + 1; j < inputs; ++j) in.push_back(b.inv(bit("D", j)));
        const std::string wins = b.and_(in);
        for (int k = 0; k < outputs; ++k)
            if ((i >> k) & 1) terms[size_t(k)].push_back(wins);
    }
    for (int k = 0; k < outputs; ++k) b.or_(terms[size_t(k)], bit("A", k));
    b.or_(d, "V");
    return b.done();
}

LogicBlockSpec sevenSegments(const std::string& kind, const std::string& title, int digits) {
    Builder b(kind, title, "decoders", 3, bus("A", 0, 3), {}, {"a", "b", "c", "d", "e", "f", "g"});
    b.table(bus("A", 0, 3), {"a", "b", "c", "d", "e", "f", "g"},
            [digits](int n) { return n < digits ? sevenSegmentPattern(n) : 0u; });
    return b.done();
}

// Counter whose next number is a table of the number now and, for the ones
// that go both ways, of the DN input. TC = 1 on the last number.
LogicBlockSpec upDownCounter(const std::string& kind, const std::string& title, int modulo) {
    Builder b(kind, title, "counters", 3, {"CLK", "DN", "CLR"}, {}, bus("Q", 0, 3) + Names{"TC"});
    const Names q = bus("Q", 0, 3), next = b.fresh(4);
    for (int i = 0; i < 4; ++i) b.dff(next[size_t(i)], "CLK", {}, "CLR", q[size_t(i)]);
    b.table(q + Names{"DN"}, next, [modulo](int n) {
        const int now = n & 15;
        if (n & 16) return unsigned(now == 0 || now >= modulo ? modulo - 1 : now - 1);
        return unsigned(now >= modulo - 1 ? 0 : now + 1);
    });
    b.table(q + Names{"DN"}, {"TC"}, [modulo](int n) { return unsigned((n & 15) == (n & 16 ? 0 : modulo - 1)); });
    return b.done();
}

LogicBlockSpec parallelRegister(const std::string& kind, const std::string& title, int bits) {
    Builder b(kind, title, "registers", 3, bus("D", 0, bits - 1) + Names{"CLK", "CLR"}, {}, bus("Q", 0, bits - 1));
    for (int i = 0; i < bits; ++i) b.dff(bit("D", i), "CLK", {}, "CLR", bit("Q", i));
    return b.done();
}

LogicBlockSpec serialIn(const std::string& kind, const std::string& title, int bits) {
    Builder b(kind, title, "registers", 3, {"D", "CLK", "CLR"}, {}, bus("Q", 0, bits - 1));
    for (int i = 0; i < bits; ++i) b.dff(i == 0 ? "D" : bit("Q", i - 1), "CLK", {}, "CLR", bit("Q", i));
    return b.done();
}

std::vector<LogicBlockSpec> buildSpecs() {
    std::vector<LogicBlockSpec> all;
    const auto add = [&](Builder& b) { all.push_back(b.done()); };

    // --- Mux and demux ---
    {
        Builder b("mux4", "MUX4", "mux", 3, bus("D", 0, 3) + bus("S", 0, 1), {}, {"Y"});
        Names terms;
        for (int i = 0; i < 4; ++i) terms.push_back(b.minterm(bus("S", 0, 1), i, {}, {bit("D", i)}));
        b.or_(terms, "Y");
        add(b);
    }
    all.push_back(multiplexer("mux8", "MUX8", 3, 3));
    all.push_back(multiplexer("mux16", "MUX16", 4, 4));
    {
        Builder b("mux2x4", "MUX 4x2:1", "mux", 4, bus("A", 0, 3) + bus("B", 0, 3), {"S"}, bus("Y", 0, 3));
        for (int i = 0; i < 4; ++i) b.mux("S", bit("A", i), bit("B", i), bit("Y", i));
        add(b);
    }
    {
        Builder b("demux2", "DMX2", "mux", 3, {"D", "S"}, {}, bus("Y", 0, 1));
        for (int i = 0; i < 2; ++i) b.minterm({"S"}, i, bit("Y", i), {"D"});
        add(b);
    }
    {
        Builder b("demux4", "DMX4", "mux", 3, {"D", "S0", "S1"}, {}, bus("Y", 0, 3));
        for (int i = 0; i < 4; ++i) b.minterm(bus("S", 0, 1), i, bit("Y", i), {"D"});
        add(b);
    }
    all.push_back(demux("demux8", "DMX8", 3, 3));
    all.push_back(demux("demux16", "DMX16", 4, 4));

    // --- Decoders, encoders and code converters ---
    {
        Builder b("decoder", "DEC", "decoders", 3, bus("A", 0, 1), {}, bus("Y", 0, 3)); // Y[A1 A0] = 1
        for (int i = 0; i < 4; ++i) b.minterm(bus("A", 0, 1), i, bit("Y", i));
        add(b);
    }
    all.push_back(decoder("dec3to8", "DEC 3:8", 3));
    all.push_back(decoder("dec4to16", "DEC 4:16", 4));
    {
        Builder b("decbcd", "BCD:10", "decoders", 3, bus("A", 0, 3), {}, bus("Y", 0, 9));
        for (int i = 0; i < 10; ++i) b.minterm(bus("A", 0, 3), i, bit("Y", i));
        add(b);
    }
    all.push_back(sevenSegments("bcd7seg", "BCD:7S", 10));
    all.push_back(sevenSegments("hex7seg", "HEX:7S", 16));
    {
        Builder b("encoder", "ENC", "decoders", 3, bus("D", 0, 3), {}, bus("A", 0, 1)); // one input high gives its number
        b.or_({"D1", "D3"}, "A0");
        b.or_({"D2", "D3"}, "A1");
        add(b);
    }
    {
        Builder b("enc8to3", "ENC 8:3", "decoders", 3, bus("D", 0, 7), {}, bus("A", 0, 2));
        b.or_({"D1", "D3", "D5", "D7"}, "A0");
        b.or_({"D2", "D3", "D6", "D7"}, "A1");
        b.or_({"D4", "D5", "D6", "D7"}, "A2");
        add(b);
    }
    all.push_back(priorityEncoder("prienc4", "PRI 4:2", 4, 2));
    all.push_back(priorityEncoder("prienc8", "PRI 8:3", 8, 3));
    all.push_back(priorityEncoder("encbcd", "10:BCD", 10, 4));
    {
        Builder b("bin2gray", "BIN:GRAY", "decoders", 4, bus("B", 0, 3), {}, bus("G", 0, 3));
        for (int i = 0; i < 3; ++i) b.xor_({bit("B", i), bit("B", i + 1)}, bit("G", i));
        b.and_({"B3"}, "G3");
        add(b);
    }
    {
        Builder b("gray2bin", "GRAY:BIN", "decoders", 4, bus("G", 0, 3), {}, bus("B", 0, 3));
        b.and_({"G3"}, "B3");
        for (int i = 2; i >= 0; --i) b.xor_({bit("G", i), bit("B", i + 1)}, bit("B", i));
        add(b);
    }
    {
        // 0 to 15 -> units (U3..U0) and tens (0 or 1).
        Builder b("bin2bcd", "BIN:BCD", "decoders", 4, bus("B", 0, 3), {}, bus("U", 0, 3) + Names{"T"});
        b.table(bus("B", 0, 3), bus("U", 0, 3) + Names{"T"}, [](int n) { return unsigned(n % 10 | (n / 10) << 4); });
        add(b);
    }

    // --- Arithmetic ---
    {
        Builder b("halfadd", "HA", "arithmetic", 3, {"A", "B"}, {}, {"S", "CO"});
        b.fullAdder("A", "B", {}, "S", "CO");
        add(b);
    }
    {
        Builder b("fulladd", "FA", "arithmetic", 3, {"A", "B", "CI"}, {}, {"S", "CO"});
        b.fullAdder("A", "B", "CI", "S", "CO");
        add(b);
    }
    const Names a4 = bus("A", 0, 3), b4 = bus("B", 0, 3), s4 = bus("S", 0, 3), q4 = bus("Q", 0, 3), d4 = bus("D", 0, 3);
    {
        Builder b("add4", "ADD4", "arithmetic", 3, a4 + b4 + Names{"CI"}, {}, s4 + Names{"CO"});
        std::string carry = "CI";
        for (int i = 0; i < 4; ++i) carry = b.fullAdder(bit("A", i), bit("B", i), carry, bit("S", i), i == 3 ? "CO" : "");
        add(b);
    }
    {
        // Decimal digits: 6 more when the binary sum passes 9.
        Builder b("addbcd", "ADD BCD", "arithmetic", 4, a4 + b4 + Names{"CI"}, {}, s4 + Names{"CO"});
        Names sum = b.fresh(4);
        std::string carry = "CI";
        for (int i = 0; i < 4; ++i) carry = b.fullAdder(bit("A", i), bit("B", i), carry, sum[size_t(i)]);
        b.or_({carry, b.and_({sum[3], sum[2]}), b.and_({sum[3], sum[1]})}, "CO");
        b.and_({sum[0]}, "S0");
        const std::string c1 = b.fullAdder(sum[1], "CO", {}, "S1");
        const std::string c2 = b.fullAdder(sum[2], "CO", c1, "S2");
        b.xor_({sum[3], c2}, "S3");
        add(b);
    }
    {
        Builder b("halfsub", "HS", "arithmetic", 3, {"A", "B"}, {}, {"D", "BO"}); // A - B, BO = borrow
        b.xor_({"A", "B"}, "D");
        b.and_({b.inv("A"), "B"}, "BO");
        add(b);
    }
    {
        Builder b("fullsub", "FS", "arithmetic", 3, {"A", "B", "BI"}, {}, {"D", "BO"});
        const std::string half = b.xor_({"A", "B"});
        b.xor_({half, "BI"}, "D");
        b.or_({b.and_({b.inv("A"), "B"}), b.and_({b.inv(half), "BI"})}, "BO");
        add(b);
    }
    {
        // SUB = 1: A + not B + 1. V = the result does not fit with sign.
        Builder b("addsub4", "ADD/SUB", "arithmetic", 4, a4 + b4 + Names{"SUB"}, {}, s4 + Names{"CO", "V"});
        std::string carry = "SUB", before;
        for (int i = 0; i < 4; ++i) {
            before = carry;
            carry = b.fullAdder(bit("A", i), b.xor_({bit("B", i), "SUB"}), carry, bit("S", i), i == 3 ? "CO" : "");
        }
        b.xor_({before, "CO"}, "V");
        add(b);
    }
    {
        // Partial products, added one row at a time.
        Builder b("mul4", "MUL 4x4", "arithmetic", 4, a4 + b4, {}, bus("P", 0, 7));
        Names row; // sum so far, shifted right by the rows already done
        for (int i = 0; i < 4; ++i) row.push_back(b.and_({bit("A", i), "B0"}, i == 0 ? "P0" : ""));
        row.erase(row.begin());
        for (int j = 1; j < 4; ++j) {
            Names sum;
            std::string carry;
            for (int i = 0; i < 4; ++i) {
                const std::string product = b.and_({bit("A", i), bit("B", j)});
                const std::string out = i == 0 ? bit("P", j) : j == 3 ? bit("P", j + i) : b.fresh();
                const std::string carryOut = j == 3 && i == 3 ? std::string("P7") : std::string();
                if (size_t(i) < row.size()) carry = b.fullAdder(product, row[size_t(i)], carry, out, carryOut);
                else carry = b.fullAdder(product, carry, {}, out, carryOut); // first row: only the carry is left
                sum.push_back(out);
            }
            sum.erase(sum.begin());
            sum.push_back(carry);
            row = sum;
        }
        add(b);
    }
    {
        Builder b("comp1", "CMP1", "arithmetic", 3, {"A", "B"}, {}, {"A>B", "A=B", "A<B"});
        b.and_({"A", b.inv("B")}, "A>B");
        b.and_({b.inv("A"), "B"}, "A<B");
        b.nor_({"A>B", "A<B"}, "A=B");
        add(b);
    }
    {
        Builder b("comp4", "CMP4", "arithmetic", 3, a4 + b4, {}, {"A>B", "A=B", "A<B"});
        Names equal, greater, less;
        for (int i = 3; i >= 0; --i) { // the first different bit, from the top, decides
            const std::string a = bit("A", i), x = bit("B", i);
            greater.push_back(b.and_(equal + Names{a, b.inv(x)}));
            less.push_back(b.and_(equal + Names{b.inv(a), x}));
            equal.push_back(b.inv(b.xor_({a, x})));
        }
        b.or_(greater, "A>B");
        b.or_(less, "A<B");
        b.and_(equal, "A=B");
        add(b);
    }
    {
        // S = 0 A+B, 1 A-B, 2 AND, 3 OR, 4 XOR, 5 NOT A, 6 A doubled, 7 B.
        Builder b("alu4", "ALU", "arithmetic", 4, a4 + b4, bus("S", 0, 2), bus("F", 0, 3) + Names{"CO", "Z"});
        const Names op = bus("S", 0, 2);
        Names is;
        for (int i = 0; i < 8; ++i) is.push_back(b.minterm(op, i));
        const std::string arithmetic = b.or_({is[0], is[1]});
        std::string carry = is[1];
        for (int i = 0; i < 4; ++i) {
            const std::string a = bit("A", i), x = bit("B", i), sum = b.fresh();
            carry = b.fullAdder(a, b.xor_({x, is[1]}), carry, sum);
            Names terms{b.and_({arithmetic, sum}), b.and_({is[2], a, x}), b.and_({is[3], b.or_({a, x})}),
                        b.and_({is[4], b.xor_({a, x})}), b.and_({is[5], b.inv(a)}), b.and_({is[7], x})};
            if (i > 0) terms.push_back(b.and_({is[6], bit("A", i - 1)}));
            b.or_(terms, bit("F", i));
        }
        b.or_({b.and_({arithmetic, carry}), b.and_({is[6], "A3"})}, "CO");
        b.nor_(bus("F", 0, 3), "Z");
        add(b);
    }
    {
        const std::string notP = "P\xCC\x85";
        Builder b("parity8", "PAR", "arithmetic", 3, bus("D", 0, 7), {}, {"P", notP});
        b.xor_(bus("D", 0, 7), "P");
        b.inv("P", notP);
        add(b);
    }

    // --- Latches and flip-flops ---
    {
        const std::string s = "S\xCC\x85", r = "R\xCC\x85"; // 0 is the active level
        Builder b("srnand", "SR", "flipflops", 3, {s, r}, {}, {"Q", kNotQ});
        b.srLatch(b.inv(s), b.inv(r), {}, "Q", kNotQ);
        add(b);
    }
    {
        Builder b("srgate", "SR", "flipflops", 3, {"S", "EN", "R"}, {}, {"Q", kNotQ});
        b.srLatch("S", "R", "EN", "Q", kNotQ);
        add(b);
    }
    {
        Builder b("dlatch", "D", "flipflops", 3, {"D", "EN"}, {}, {"Q", kNotQ});
        b.latch("D", "EN", "Q", kNotQ);
        add(b);
    }
    {
        Builder b("dffpc", "D", "flipflops", 3, {"PR", "D", "CLK", "CLR"}, {}, {"Q", kNotQ});
        b.dff("D", "CLK", "PR", "CLR", "Q", kNotQ);
        add(b);
    }
    const auto jk = [&](const std::string& kind, const std::string& clock, bool preset) {
        const Names left = preset ? Names{"PR", "J", clock, "K", "CLR"} : Names{"J", clock, "K"};
        Builder b(kind, "JK", "flipflops", 3, left, {}, {"Q", kNotQ});
        const std::string next = b.fresh();
        b.dff(next, clock == "CLK" ? clock : b.inv(clock), preset ? "PR" : "", preset ? "CLR" : "", "Q", kNotQ);
        b.or_({b.and_({"J", kNotQ}), b.and_({b.inv("K"), "Q"})}, next);
        add(b);
    };
    jk("jkffpc", "CLK", true);
    jk("jkffn", kClockFalling, false);
    {
        Builder b("tffpc", "T", "flipflops", 3, {"PR", "T", "CLK", "CLR"}, {}, {"Q", kNotQ});
        const std::string next = b.fresh();
        b.dff(next, "CLK", "PR", "CLR", "Q", kNotQ);
        b.xor_({"T", "Q"}, next);
        add(b);
    }

    // --- Registers ---
    all.push_back(parallelRegister("reg4", "REG4", 4));
    all.push_back(parallelRegister("reg8", "REG8", 8));
    all.push_back(serialIn("sipo4", "SHIFT4", 4));
    all.push_back(serialIn("sipo8", "SHIFT8", 8));
    {
        // LD = 1 loads D7..D0 on the clock; LD = 0 shifts towards Q, D7 first.
        Builder b("piso8", "P:S 8", "registers", 3, bus("D", 0, 7) + Names{"SI", "LD", "CLK"}, {}, {"Q"});
        std::string before = "SI";
        for (int i = 0; i < 8; ++i) {
            const std::string q = i == 7 ? std::string("Q") : b.fresh();
            b.dff(b.mux("LD", before, bit("D", i)), "CLK", {}, {}, q);
            before = q;
        }
        add(b);
    }
    {
        // S = 0 holds, 1 shifts from Q0 to Q3, 2 from Q3 to Q0, 3 loads D.
        Builder b("shift4", "SHIFT4", "registers", 4, Names{"SR", "SL"} + d4 + Names{"CLK", "CLR"}, bus("S", 0, 1), q4);
        Names is;
        for (int i = 0; i < 4; ++i) is.push_back(b.minterm(bus("S", 0, 1), i));
        for (int i = 0; i < 4; ++i)
            b.dff(b.or_({b.and_({is[0], bit("Q", i)}), b.and_({is[1], i == 0 ? std::string("SR") : bit("Q", i - 1)}),
                         b.and_({is[2], i == 3 ? std::string("SL") : bit("Q", i + 1)}), b.and_({is[3], bit("D", i)})}),
                  "CLK", {}, "CLR", bit("Q", i));
        add(b);
    }

    // --- Counters ---
    {
        // CO rises when 9 goes back to 0, to be the clock of the next digit.
        // It comes from a flip-flop, so it has no glitches: the flip-flop
        // holds "5 to 9" and CO is its opposite.
        Builder b("cntbcd", "CTR10", "counters", 3, {"CLK", "CLR"}, {}, q4 + Names{"CO"});
        const Names next = b.fresh(5);
        const std::string half = b.fresh();
        for (int i = 0; i < 4; ++i) b.dff(next[size_t(i)], "CLK", {}, "CLR", bit("Q", i));
        b.dff(next[4], "CLK", {}, "CLR", half, "CO");
        b.table(q4, next, [](int n) {
            const int after = n >= 9 ? 0 : n + 1;
            return unsigned(after | (after >= 5 ? 16 : 0));
        });
        add(b);
    }
    all.push_back(upDownCounter("cntud4", "UP/DN", 16));
    all.push_back(upDownCounter("cntudbcd", "UP/DN10", 10));
    {
        Builder b("cntload4", "CTR4", "counters", 3, d4 + Names{"LD", "CLK", "CLR"}, {}, q4 + Names{"TC"});
        std::string carry; // all the bits below are 1
        for (int i = 0; i < 4; ++i) {
            const std::string q = bit("Q", i), notQ = b.fresh(), next = b.fresh();
            b.dff(next, "CLK", {}, "CLR", q, notQ);
            const std::string count = i == 0 ? notQ : b.xor_({q, carry});
            b.mux("LD", count, bit("D", i), next);
            carry = i == 0 ? q : b.and_({carry, q}, i == 3 ? "TC" : "");
        }
        add(b);
    }
    {
        Builder b("cnt8", "CTR8", "counters", 3, {"CLK", "CLR"}, {}, bus("Q", 0, 7));
        Names below;
        for (int i = 0; i < 8; ++i) {
            const std::string q = bit("Q", i), notQ = b.fresh(), next = b.fresh();
            b.dff(i == 0 ? notQ : next, "CLK", {}, "CLR", q, notQ);
            if (i > 0) b.xor_({q, b.and_(below)}, next);
            below.push_back(q);
        }
        add(b);
    }
    {
        // Finds its way back to a single 1, whatever it starts with.
        Builder b("ring4", "RING", "counters", 3, {"CLK", "CLR"}, {}, q4);
        const std::string first = b.fresh();
        for (int i = 0; i < 4; ++i) b.dff(i == 0 ? first : bit("Q", i - 1), "CLK", {}, "CLR", bit("Q", i));
        b.nor_({"Q0", "Q1", "Q2"}, first);
        add(b);
    }
    {
        Builder b("johnson4", "JOHN", "counters", 3, {"CLK", "CLR"}, {}, q4);
        const std::string first = b.fresh();
        for (int i = 0; i < 4; ++i) b.dff(i == 0 ? first : bit("Q", i - 1), "CLK", {}, "CLR", bit("Q", i));
        b.inv("Q3", first);
        add(b);
    }

    // --- Memory and buses ---
    {
        // 16 words of 4 bits. WE = 1 writes D at address A; Q always shows it.
        Builder b("ram16x4", "RAM 16x4", "flipflops", 4, a4 + d4 + Names{"WE"}, {}, q4);
        std::vector<Names> out(4);
        for (int w = 0; w < 16; ++w) {
            const std::string word = b.minterm(a4, w), write = b.and_({word, "WE"});
            for (int i = 0; i < 4; ++i) {
                const std::string cell = b.fresh();
                b.latch(bit("D", i), write, cell);
                out[size_t(i)].push_back(b.and_({word, cell}));
            }
        }
        for (int i = 0; i < 4; ++i) b.or_(out[size_t(i)], bit("Q", i));
        add(b);
    }
    {
        Builder b("tribuf", "", "gates", 2, {"A"}, {"EN"}, {"Y"});
        b.tri("A", "EN", "Y");
        add(b);
    }
    return all;
}

Logic opposite(Logic a) { return a == Logic::Low ? Logic::High : a == Logic::High ? Logic::Low : Logic::Unknown; }
bool isMemory(Fn fn) { return fn == Fn::Dff || fn == Fn::Latch || fn == Fn::SrLatch; }

} // namespace

const std::vector<LogicBlockSpec>& LogicBlock::specs() {
    static const std::vector<LogicBlockSpec> all = buildSpecs();
    return all;
}

const LogicBlockSpec* LogicBlock::spec(const std::string& kind) {
    static const std::map<std::string, const LogicBlockSpec*> byKind = [] {
        std::map<std::string, const LogicBlockSpec*> m;
        for (const auto& s : specs()) m[s.kind] = &s;
        return m;
    }();
    const auto it = byKind.find(kind);
    return it == byKind.end() ? nullptr : it->second;
}

std::unique_ptr<LogicBlock> LogicBlock::make(const std::string& kind, std::string reference) {
    const LogicBlockSpec* s = spec(kind);
    return s ? std::make_unique<LogicBlock>(std::move(reference), *s) : nullptr;
}

LogicBlock::LogicBlock(std::string reference, const LogicBlockSpec& spec)
    : DigitalComponent(std::move(reference)), spec_(&spec) {
    int number = 0;
    const auto add = [&](const std::vector<std::string>& names, PinRole role) {
        for (const auto& name : names) {
            addPin(name, std::to_string(++number), role);
            // An output nobody uses is normal in a block, not a mistake. An
            // input without a wire is: it reads neither 0 nor 1.
            setPinOptional(number - 1, role == PinRole::Output);
        }
    };
    add(spec.left, PinRole::Input);
    add(spec.bottom, PinRole::Input);
    add(spec.right, PinRole::Output);
    LogicBlock::reset();
}

std::unique_ptr<Component> LogicBlock::clone() const {
    auto c = std::make_unique<LogicBlock>(reference(), *spec_);
    copyDigitalInto(*c);
    return c;
}

void LogicBlock::reset() {
    value_.assign(spec_->nets.size(), Logic::Unknown);
    clock_.assign(spec_->ops.size(), Logic::Unknown);
    for (const auto& op : spec_->ops)
        if (isMemory(op.fn)) {
            value_[size_t(op.out[0])] = Logic::Low;
            if (op.out[1] >= 0) value_[size_t(op.out[1])] = Logic::High;
        }
}

// Gates and latches, until nothing changes.
void LogicBlock::settle() {
    for (size_t round = 0; round < spec_->ops.size() + 2; ++round) {
        bool changed = false;
        const auto set = [&](int signal, Logic v) {
            if (signal < 0 || value_[size_t(signal)] == v) return;
            value_[size_t(signal)] = v;
            changed = true;
        };
        for (const auto& op : spec_->ops) {
            const auto in = [&](size_t i) { return op.in[i] < 0 ? Logic::Low : value_[size_t(op.in[i])]; };
            switch (op.fn) {
            case Fn::Inv: set(op.out[0], opposite(in(0))); break;
            case Fn::Buf: set(op.out[0], in(0)); break;
            case Fn::Tri:
                set(op.out[0], in(1) == Logic::High ? in(0) : in(1) == Logic::Low ? Logic::HighZ : Logic::Unknown);
                break;
            case Fn::And:
            case Fn::Or:
            case Fn::Nor:
            case Fn::Xor: {
                size_t high = 0, low = 0;
                for (size_t i = 0; i < op.in.size(); ++i) {
                    high += in(i) == Logic::High;
                    low += in(i) == Logic::Low;
                }
                const size_t all = op.in.size();
                Logic y = Logic::Unknown;
                if (op.fn == Fn::And) y = low ? Logic::Low : high == all ? Logic::High : y;
                else if (op.fn == Fn::Xor) y = high + low < all ? y : high % 2 ? Logic::High : Logic::Low;
                else y = high ? Logic::High : low == all ? Logic::Low : y;
                set(op.out[0], op.fn == Fn::Nor ? opposite(y) : y);
                break;
            }
            case Fn::Latch: {
                Logic q = value_[size_t(op.out[0])];
                if (in(1) == Logic::High) q = in(0);
                set(op.out[0], q);
                set(op.out[1], opposite(q));
                break;
            }
            case Fn::SrLatch: {
                Logic q = value_[size_t(op.out[0])];
                const Logic s = in(0), r = in(1), enable = op.in[2] < 0 ? Logic::High : in(2);
                if (enable == Logic::High && !(s == Logic::Low && r == Logic::Low)) {
                    const bool known = s != r && s != Logic::Unknown && r != Logic::Unknown;
                    q = known ? s : Logic::Unknown;
                }
                set(op.out[0], q);
                set(op.out[1], opposite(q));
                break;
            }
            case Fn::Dff: break; // evaluate() moves them all together
            }
        }
        if (!changed) return;
    }
}

std::vector<int> LogicBlock::controlPins() const {
    // Back from the clock, set, clear and enable of each memory to the pins.
    std::set<int> signals;
    for (const auto& op : spec_->ops)
        if (isMemory(op.fn) || op.fn == Fn::Tri)
            for (size_t i = op.fn == Fn::SrLatch ? 0 : 1; i < op.in.size(); ++i) signals.insert(op.in[i]);
    for (size_t before = 0; before != signals.size();) {
        before = signals.size();
        for (const auto& op : spec_->ops)
            if (!isMemory(op.fn) && signals.count(op.out[0])) signals.insert(op.in.begin(), op.in.end());
    }
    std::vector<int> pins;
    for (int p : inputPins())
        if (signals.count(p)) pins.push_back(p);
    return pins;
}

std::vector<Logic> LogicBlock::evaluate(const std::vector<Logic>& in) {
    const size_t inputs = spec_->left.size() + spec_->bottom.size();
    for (size_t i = 0; i < inputs; ++i) value_[i] = in.at(i) == Logic::HighZ ? Logic::Unknown : in[i];
    // Flip-flops see the edge together, with the values from before it. More
    // rounds only when one of them is the clock or the reset of another.
    for (size_t round = 0; round < spec_->ops.size() + 2; ++round) {
        settle();
        std::vector<std::pair<int, Logic>> next;
        for (size_t k = 0; k < spec_->ops.size(); ++k) {
            const LogicOp& op = spec_->ops[k];
            if (op.fn != Fn::Dff) continue;
            const auto level = [&](size_t i) { return op.in[i] < 0 ? Logic::Low : value_[size_t(op.in[i])]; };
            const Logic clock = level(1), set = level(2), clear = level(3);
            const bool rising = clock_[k] == Logic::Low && clock == Logic::High;
            clock_[k] = clock;
            Logic q = value_[size_t(op.out[0])];
            if (rising) q = level(0);
            if (set == Logic::High && clear == Logic::High) q = Logic::Unknown;
            else if (set == Logic::High) q = Logic::High;
            else if (clear == Logic::High) q = Logic::Low;
            if (q == value_[size_t(op.out[0])]) continue;
            next.push_back({op.out[0], q});
            if (op.out[1] >= 0) next.push_back({op.out[1], opposite(q)});
        }
        if (next.empty()) break;
        for (const auto& [signal, v] : next) value_[size_t(signal)] = v;
    }
    return {value_.begin() + long(inputs), value_.begin() + long(inputs + spec_->right.size())};
}

std::string LogicBlock::spiceLine(const std::vector<std::string>& nd) const {
    const std::string t = tag();
    const auto node = [&](int signal) {
        if (signal < 0) return std::string("null");
        return signal < pinCount() ? nd[size_t(signal)] : t + "_" + spec_->nets[size_t(signal)];
    };
    std::string text;
    bool alwaysOn = false;
    for (size_t i = 0; i < spec_->ops.size(); ++i) {
        const LogicOp& op = spec_->ops[i];
        if (!text.empty()) text += "\n";
        text += spiceName() + "_g" + std::to_string(i);
        const std::string out = " " + node(op.out[0]);
        const std::string both = isMemory(op.fn) ? out + " " + node(op.out[1]) : out;
        switch (op.fn) {
        case Fn::Inv: text += " " + node(op.in[0]) + out + " m_" + t + "_inv"; break;
        case Fn::Buf: text += " " + node(op.in[0]) + out + " m_" + t + "_buf"; break;
        case Fn::Tri: text += " " + node(op.in[0]) + " " + node(op.in[1]) + out + " m_" + t + "_tri"; break;
        case Fn::And:
        case Fn::Or:
        case Fn::Nor:
        case Fn::Xor:
            text += " [";
            for (size_t k = 0; k < op.in.size(); ++k) text += (k ? " " : "") + node(op.in[k]);
            text += "]" + out + " m_" + t +
                    (op.fn == Fn::And ? "_and" : op.fn == Fn::Or ? "_or" : op.fn == Fn::Nor ? "_nor" : "_xor");
            break;
        case Fn::Dff:
            text += " " + node(op.in[0]) + " " + node(op.in[1]) + " " + node(op.in[2]) + " " + node(op.in[3]) + both + " m_" + t + "_dff";
            break;
        case Fn::Latch: text += " " + node(op.in[0]) + " " + node(op.in[1]) + " null null" + both + " m_" + t + "_lat"; break;
        case Fn::SrLatch: {
            alwaysOn |= op.in[2] < 0;
            const std::string enable = op.in[2] < 0 ? t + "_one" : node(op.in[2]);
            text += " " + node(op.in[0]) + " " + node(op.in[1]) + " " + enable + " null null" + both + " m_" + t + "_sr";
            break;
        }
        }
    }
    if (alwaysOn) text += "\n" + spiceName() + "_on " + t + "_one m_" + t + "_pu";
    return text;
}

std::vector<std::string> LogicBlock::spiceModelLines() const {
    const std::string m = ".model m_" + tag(), full = toSpiceNumber(delay()), half = toSpiceNumber(delay() / 2);
    const std::string gate = "(rise_delay=" + half + " fall_delay=" + half + ")";
    const std::string async = " set_delay=" + full + " reset_delay=" + full + " ic=0)";
    std::vector<std::string> lines;
    const auto add = [&](const std::string& line) {
        if (std::find(lines.begin(), lines.end(), line) == lines.end()) lines.push_back(line);
    };
    for (const auto& op : spec_->ops) switch (op.fn) {
        case Fn::Inv: add(m + "_inv d_inverter" + gate); break;
        case Fn::Buf: add(m + "_buf d_buffer" + gate); break;
        case Fn::And: add(m + "_and d_and" + gate); break;
        case Fn::Or: add(m + "_or d_or" + gate); break;
        case Fn::Nor: add(m + "_nor d_nor" + gate); break;
        case Fn::Xor: add(m + "_xor d_xor" + gate); break;
        case Fn::Tri: add(m + "_tri d_tristate(delay=" + full + ")"); break;
        case Fn::Dff: add(m + "_dff d_dff(clk_delay=" + full + async); break;
        case Fn::Latch: add(m + "_lat d_dlatch(data_delay=" + full + " enable_delay=" + full + async); break;
        case Fn::SrLatch:
            add(m + "_sr d_srlatch(sr_delay=" + full + " enable_delay=" + full + async);
            if (op.in[2] < 0) add(m + "_pu d_pullup");
            break;
        }
    return lines;
}

} // namespace simc

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The instructions of the Cortex-M3. Each one is decoded once, before it runs.
#include "simc/stm32/Cpu.h"

#include <bit>
#include <cstring>

namespace simc::stm32 {
namespace {

enum Kind : std::uint8_t {
    kUndefined, kNop, kMovI, kMovR, kAddI, kSubI, kCmpI, kAddR, kSubR, kCmpR, kShiftI, kDpI, kDpR, kShiftR,
    kMul, kMla, kMls, kUmull, kSmull, kUmlal, kSmlal, kUdiv, kSdiv, kMovT, kSbfx, kUbfx, kBfi, kSsat, kUsat,
    kClz, kRbit, kRev, kRev16, kRevsh, kExtend, kB, kBc, kBl, kBx, kBlx, kCbz, kCbnz, kTable,
    kLoadAt, kLdrI, kStrI, kLoadI, kLoadR, kLoadWb, kLdm, kStm, kLdrd, kStrd, kLdrex, kStrex, kClrex,
    kSvc, kBkpt, kCps, kMrs, kMsr, kIt, kWfi, kWfe, kSev
};

// `shift` of the loads and stores.
enum Access : std::uint8_t { kStr, kStrb, kStrh, kLdr, kLdrb, kLdrh, kLdrsb, kLdrsh };

// `amount` of kDpI and `imm` of kDpR.
enum Alu : std::uint8_t { kAnd = 0, kBic = 1, kOrr = 2, kOrn = 3, kEor = 4, kMov = 5, kMvn = 6, kAdd = 8, kAdc = 10, kSbc = 11, kSub = 13, kRsb = 14 };

enum Shift : std::uint8_t { kLsl, kLsr, kAsr, kRor, kRrx };

constexpr std::uint8_t kNoWrite = 0x80; // in `d`: only the flags matter

std::uint32_t signExtend(std::uint32_t v, int bits) {
    return std::uint32_t(std::int32_t(v << (32 - bits)) >> (32 - bits));
}
std::uint32_t ror(std::uint32_t v, int n) {
    n &= 31;
    return n ? v >> n | v << (32 - n) : v;
}

// ThumbExpandImm_C. `carry`: 0 keeps C, 1 clears it, 2 sets it.
std::uint32_t expandImm(int imm12, std::uint8_t& carry) {
    const std::uint32_t v = std::uint32_t(imm12) & 0xFF;
    carry = 0;
    if (imm12 >> 10 == 0) {
        switch (imm12 >> 8 & 3) {
        case 0: return v;
        case 1: return v << 16 | v;
        case 2: return v << 24 | v << 8;
        default: return v * 0x01010101u;
        }
    }
    const std::uint32_t r = ror(0x80 | (v & 0x7F), imm12 >> 7);
    carry = r >> 31 ? 2 : 1;
    return r;
}

} // namespace

Cpu::Op Cpu::decode(std::uint32_t address, std::uint16_t a, std::uint16_t b) {
    if ((a & 0xE000) == 0xE000 && (a & 0x1800) != 0) {
        Op op = decode32(address, a, b);
        op.size = 4;
        return op;
    }
    return decode16(address, a);
}

Cpu::Op Cpu::decode16(std::uint32_t address, std::uint16_t a) {
    Op op;
    const std::uint32_t pc = address + 4;
    const auto low = [&](int bit) { return std::uint8_t(a >> bit & 7); };
    const auto bits = [&](int from, int count) { return std::uint32_t(a >> from & ((1 << count) - 1)); };
    const auto alu = [&](Alu what, int d, int n, int m, int s) {
        op.kind = kDpR;
        op.imm = what;
        op.d = std::uint8_t(d);
        op.n = std::uint8_t(n);
        op.m = std::uint8_t(m);
        op.s = std::uint8_t(s);
    };
    const auto access = [&](Access what, int t, int n, std::uint32_t offset) {
        op.kind = what == kLdr ? kLdrI : what == kStr ? kStrI : kLoadI;
        op.shift = what;
        op.d = std::uint8_t(t);
        op.n = std::uint8_t(n);
        op.imm = offset;
    };

    switch (a >> 12) {
    case 0:
    case 1:
        op.s = 2;
        op.d = low(0);
        if (bits(11, 2) != 3) { // LSL, LSR, ASR by a constant
            op.kind = kShiftI;
            op.m = low(3);
            op.shift = std::uint8_t(bits(11, 2));
            op.amount = std::uint8_t(bits(6, 5));
            if (op.shift != kLsl && op.amount == 0) op.amount = 32;
        } else {
            op.n = low(3);
            const bool sub = bits(9, 1);
            if (bits(10, 1)) {
                op.kind = sub ? kSubI : kAddI;
                op.imm = bits(6, 3);
            } else {
                op.kind = sub ? kSubR : kAddR;
                op.m = low(6);
            }
        }
        return op;
    case 2:
    case 3:
        op.kind = std::array<std::uint8_t, 4>{kMovI, kCmpI, kAddI, kSubI}[bits(11, 2)];
        op.d = op.n = low(8);
        op.imm = bits(0, 8);
        op.s = op.kind == kCmpI ? 1 : 2;
        return op;
    case 4:
        if (bits(10, 2) == 0) {
            const int d = low(0), m = low(3);
            switch (bits(6, 4)) {
            case 0: alu(kAnd, d, d, m, 2); break;
            case 1: alu(kEor, d, d, m, 2); break;
            case 2: case 3: case 4: case 7:
                op.kind = kShiftR;
                op.d = op.n = std::uint8_t(d);
                op.m = std::uint8_t(m);
                op.s = 2;
                op.shift = bits(6, 4) == 7 ? std::uint8_t(kRor) : std::uint8_t(bits(6, 4) - 2);
                break;
            case 5: alu(kAdc, d, d, m, 2); break;
            case 6: alu(kSbc, d, d, m, 2); break;
            case 8: alu(kAnd, kNoWrite, d, m, 1); break; // TST
            case 9: // RSB #0
                op.kind = kDpI;
                op.amount = kRsb;
                op.d = std::uint8_t(d);
                op.n = std::uint8_t(m);
                op.s = 2;
                break;
            case 10: op.kind = kCmpR; op.n = std::uint8_t(d); op.m = std::uint8_t(m); break;
            case 11: alu(kAdd, kNoWrite, d, m, 1); break; // CMN
            case 12: alu(kOrr, d, d, m, 2); break;
            case 13:
                op.kind = kMul;
                op.d = op.m = std::uint8_t(d);
                op.n = std::uint8_t(m);
                op.s = 2;
                break;
            case 14: alu(kBic, d, d, m, 2); break;
            default: alu(kMvn, d, 0, m, 2); break;
            }
            return op;
        }
        if (bits(10, 2) == 1) { // any register
            op.m = std::uint8_t(bits(3, 4));
            const std::uint8_t d = std::uint8_t(bits(0, 3) | bits(7, 1) << 3);
            switch (bits(8, 2)) {
            case 0: op.kind = kAddR; op.d = op.n = d; break;
            case 1: op.kind = kCmpR; op.n = d; break;
            case 2: op.kind = kMovR; op.d = d; break;
            default: op.kind = bits(7, 1) ? kBlx : kBx; break;
            }
            return op;
        }
        op.kind = kLoadAt;
        op.shift = kLdr;
        op.d = low(8);
        op.imm = (pc & ~3u) + bits(0, 8) * 4;
        return op;
    case 5:
        op.kind = kLoadR;
        op.shift = std::array<std::uint8_t, 8>{kStr, kStrh, kStrb, kLdrsb, kLdr, kLdrh, kLdrb, kLdrsh}[bits(9, 3)];
        op.d = low(0);
        op.n = low(3);
        op.m = low(6);
        return op;
    case 6: access(bits(11, 1) ? kLdr : kStr, low(0), low(3), bits(6, 5) * 4); return op;
    case 7: access(bits(11, 1) ? kLdrb : kStrb, low(0), low(3), bits(6, 5)); return op;
    case 8: access(bits(11, 1) ? kLdrh : kStrh, low(0), low(3), bits(6, 5) * 2); return op;
    case 9: access(bits(11, 1) ? kLdr : kStr, low(8), 13, bits(0, 8) * 4); return op;
    case 10:
        op.d = low(8);
        if (bits(11, 1)) {
            op.kind = kAddI;
            op.n = 13;
            op.imm = bits(0, 8) * 4;
        } else {
            op.kind = kMovI;
            op.imm = (pc & ~3u) + bits(0, 8) * 4;
        }
        return op;
    case 11:
        switch (bits(8, 4)) {
        case 0:
            op.kind = bits(7, 1) ? kSubI : kAddI;
            op.d = op.n = 13;
            op.imm = bits(0, 7) * 4;
            return op;
        case 1: case 3: case 9: case 11:
            op.kind = bits(11, 1) ? kCbnz : kCbz;
            op.n = low(0);
            op.imm = pc + (bits(9, 1) << 6 | bits(3, 5) << 1);
            return op;
        case 2:
            op.kind = kExtend;
            op.shift = std::array<std::uint8_t, 4>{kLdrsh, kLdrsb, kLdrh, kLdrb}[bits(6, 2)];
            op.d = low(0);
            op.m = low(3);
            return op;
        case 4: case 5:
            op.kind = kStm;
            op.n = 13;
            op.shift = 1; // before, downwards
            op.amount = 1; // changes the base
            op.imm = bits(0, 8) | bits(8, 1) << 14;
            return op;
        case 6:
            if ((a & 0xFFE8) == 0xB660) {
                op.kind = kCps;
                op.d = std::uint8_t(bits(4, 1)); // 1: disable
                op.imm = bits(0, 2);
            }
            return op;
        case 10:
            op.kind = std::array<std::uint8_t, 4>{kRev, kRev16, kUndefined, kRevsh}[bits(6, 2)];
            op.d = low(0);
            op.m = low(3);
            return op;
        case 12: case 13:
            op.kind = kLdm;
            op.n = 13;
            op.amount = 1;
            op.imm = bits(0, 8) | bits(8, 1) << 15;
            return op;
        case 14: op.kind = kBkpt; op.imm = bits(0, 8); return op;
        case 15:
            if (bits(0, 4)) {
                op.kind = kIt;
                op.imm = bits(0, 8);
            } else {
                switch (bits(4, 4)) {
                case 2: op.kind = kWfe; break;
                case 3: op.kind = kWfi; break;
                case 4: op.kind = kSev; break;
                default: op.kind = kNop; break;
                }
            }
            return op;
        default: return op;
        }
    case 12:
        op.kind = bits(11, 1) ? kLdm : kStm;
        op.n = low(8);
        op.imm = bits(0, 8);
        // LDM keeps the base when it is in the list.
        op.amount = bits(11, 1) ? !(op.imm >> op.n & 1) : 1;
        return op;
    case 13:
        if (bits(8, 4) == 14) return op;
        if (bits(8, 4) == 15) {
            op.kind = kSvc;
            return op;
        }
        op.kind = kBc;
        op.d = std::uint8_t(bits(8, 4));
        op.imm = pc + signExtend(bits(0, 8) << 1, 9);
        return op;
    default: // 14
        op.kind = kB;
        op.imm = pc + signExtend(bits(0, 11) << 1, 12);
        return op;
    }
}

Cpu::Op Cpu::decode32(std::uint32_t address, std::uint16_t a, std::uint16_t b) {
    Op op;
    const std::uint32_t pc = address + 4;
    const auto hi = [&](int from, int count) { return std::uint32_t(a >> from & ((1 << count) - 1)); };
    const auto lo = [&](int from, int count) { return std::uint32_t(b >> from & ((1 << count) - 1)); };
    const std::uint8_t n = std::uint8_t(hi(0, 4)), t = std::uint8_t(lo(12, 4)), d = std::uint8_t(lo(8, 4)), m = std::uint8_t(lo(0, 4));
    const auto undefined = [&] { return Op{}; };

    // The operation of both "data processing" groups; -1: not on the M3.
    const auto aluOf = [&]() -> int {
        const bool s = hi(4, 1);
        op.s = s;
        op.d = d;
        op.n = n;
        const auto test = [&] { if (d == 15 && s) op.d = kNoWrite; };
        switch (hi(5, 4)) {
        case 0: test(); return kAnd;
        case 1: return kBic;
        case 2: return n == 15 ? kMov : kOrr;
        case 3: return n == 15 ? kMvn : kOrn;
        case 4: test(); return kEor;
        case 8: test(); return kAdd;
        case 10: return kAdc;
        case 11: return kSbc;
        case 13: test(); return kSub;
        case 14: return kRsb;
        default: return -1;
        }
    };

    if (hi(11, 2) == 1) {
        if (hi(10, 1)) return undefined(); // coprocessor
        if (hi(9, 1)) {                    // data processing, shifted register
            const int alu = aluOf();
            if (alu < 0) return undefined();
            op.kind = kDpR;
            op.imm = std::uint32_t(alu);
            op.m = m;
            op.shift = std::uint8_t(lo(4, 2));
            op.amount = std::uint8_t(lo(12, 3) << 2 | lo(6, 2));
            if (op.amount == 0) {
                if (op.shift == kRor) { op.shift = kRrx; op.amount = 1; }
                else if (op.shift != kLsl) op.amount = 32;
            }
            return op;
        }
        op.n = n;
        if (!hi(6, 1)) { // several registers
            if (hi(7, 2) == 0 || hi(7, 2) == 3) return undefined();
            op.kind = hi(4, 1) ? kLdm : kStm;
            op.shift = hi(7, 2) == 2; // before, downwards
            op.amount = std::uint8_t(hi(5, 1));
            op.imm = b;
            return op;
        }
        const bool p = hi(8, 1), u = hi(7, 1), w = hi(5, 1), isLoad = hi(4, 1);
        if (p || w) { // two registers
            op.kind = isLoad ? kLdrd : kStrd;
            op.d = t;
            op.m = d;
            op.shift = std::uint8_t(p | w << 1);
            op.imm = u ? lo(0, 8) * 4 : 0u - lo(0, 8) * 4;
            if (n == 15) op.imm += (pc & ~3u) - pc;
            return op;
        }
        if (!u) {
            op.kind = isLoad ? kLdrex : kStrex;
            op.d = t;
            op.m = d;
            op.amount = 4;
            op.imm = lo(0, 8) * 4;
            return op;
        }
        if (lo(4, 4) == 4 || lo(4, 4) == 5) {
            op.kind = isLoad ? kLdrex : kStrex;
            op.d = t;
            op.m = m;
            op.amount = lo(4, 4) == 4 ? 1 : 2;
            return op;
        }
        if (isLoad && lo(4, 4) <= 1) {
            op.kind = kTable;
            op.m = m;
            op.amount = std::uint8_t(lo(4, 4));
            return op;
        }
        return undefined();
    }

    if (hi(11, 2) == 2 && !lo(15, 1)) {
        const int imm12 = int(hi(10, 1) << 11 | lo(12, 3) << 8 | lo(0, 8));
        if (!hi(9, 1)) { // data processing, constant
            const int alu = aluOf();
            if (alu < 0) return undefined();
            op.imm = expandImm(imm12, op.shift);
            op.amount = std::uint8_t(alu);
            op.kind = kDpI;
            if (!op.s && op.d < 15 && alu == kAdd) op.kind = kAddI;
            if (!op.s && op.d < 15 && alu == kSub) op.kind = kSubI;
            if (!op.s && op.d < 15 && alu == kMov) op.kind = kMovI;
            return op;
        }
        op.d = d;
        op.n = n;
        const std::uint32_t lsb = lo(12, 3) << 2 | lo(6, 2);
        switch (hi(4, 5)) {
        case 0: case 10:
            op.kind = hi(4, 5) == 0 ? kAddI : kSubI;
            op.imm = std::uint32_t(imm12);
            if (n == 15) { // ADR
                op.imm = op.kind == kAddI ? (pc & ~3u) + op.imm : (pc & ~3u) - op.imm;
                op.kind = kMovI;
            }
            return op;
        case 4: case 12:
            op.kind = hi(4, 5) == 4 ? kMovI : kMovT;
            op.imm = std::uint32_t(n) << 12 | std::uint32_t(imm12);
            return op;
        case 16: case 18: case 24: case 26:
            if (hi(5, 1) && lsb == 0) return undefined(); // two halves: only the M4
            op.kind = hi(4, 5) < 20 ? kSsat : kUsat;
            op.imm = lo(0, 5) + (op.kind == kSsat ? 1 : 0);
            op.shift = hi(5, 1) ? kAsr : kLsl;
            op.amount = std::uint8_t(lsb);
            return op;
        case 20: case 28:
            op.kind = hi(4, 5) == 20 ? kSbfx : kUbfx;
            op.amount = std::uint8_t(lsb);
            op.imm = lo(0, 5) + 1;
            return op;
        case 22:
            op.kind = kBfi;
            op.amount = std::uint8_t(lsb);
            if (lo(0, 5) < lsb) return undefined();
            op.imm = lo(0, 5) - lsb + 1;
            return op;
        default: return undefined();
        }
    }

    if (hi(11, 2) == 2) { // jumps and the rest
        const std::uint32_t s = hi(10, 1), j1 = lo(13, 1), j2 = lo(11, 1);
        if (lo(12, 1)) { // B, BL
            const std::uint32_t i1 = !(j1 ^ s), i2 = !(j2 ^ s);
            op.kind = lo(14, 1) ? kBl : kB;
            op.imm = pc + signExtend(s << 24 | i1 << 23 | i2 << 22 | hi(0, 10) << 12 | lo(0, 11) << 1, 25);
            return op;
        }
        if (lo(14, 1)) return undefined();
        if (hi(7, 3) != 7) {
            op.kind = kBc;
            op.d = std::uint8_t(hi(6, 4));
            op.imm = pc + signExtend(s << 20 | j2 << 19 | j1 << 18 | hi(0, 6) << 12 | lo(0, 11) << 1, 21);
            return op;
        }
        switch (hi(4, 7)) {
        case 0x38: case 0x39:
            op.kind = kMsr;
            op.n = n;
            op.imm = lo(0, 8);
            op.amount = std::uint8_t(lo(10, 2));
            return op;
        case 0x3A:
            if (lo(8, 3) == 0) {
                op.kind = std::array<std::uint8_t, 8>{kNop, kNop, kWfe, kWfi, kSev, kNop, kNop, kNop}[lo(0, 3)];
                if (lo(3, 5)) op.kind = kNop;
            }
            return op;
        case 0x3B:
            if (lo(4, 4) == 2) op.kind = kClrex;
            else if (lo(4, 4) >= 4 && lo(4, 4) <= 6) op.kind = kNop; // DSB, DMB, ISB
            return op;
        case 0x3E: case 0x3F:
            op.kind = kMrs;
            op.d = d;
            op.imm = lo(0, 8);
            return op;
        default: return undefined();
        }
    }

    if (hi(9, 2) == 0) { // one register to or from memory
        const bool isSigned = hi(8, 1), up = hi(7, 1), isLoad = hi(4, 1);
        const std::uint32_t size = hi(5, 2);
        if (size == 3 || (isSigned && (!isLoad || size == 2))) return undefined();
        if (isLoad) op.shift = std::uint8_t(size == 2 ? int(kLdr) : int(isSigned ? kLdrsb : kLdrb) + int(size));
        else op.shift = std::uint8_t(size == 2 ? int(kStr) : int(kStrb) + int(size));
        op.d = t;
        op.n = n;
        if (isLoad && t == 15 && size != 2) return op.kind = kNop, op; // PLD
        if (n == 15) {
            if (!isLoad) return undefined();
            op.kind = kLoadAt;
            op.imm = up ? (pc & ~3u) + lo(0, 12) : (pc & ~3u) - lo(0, 12);
            return op;
        }
        const Kind plain = op.shift == kLdr ? kLdrI : op.shift == kStr ? kStrI : kLoadI;
        if (up) {
            op.kind = plain;
            op.imm = lo(0, 12);
            return op;
        }
        if (lo(11, 1)) {
            const bool p = lo(10, 1), u = lo(9, 1), w = lo(8, 1);
            op.imm = u ? lo(0, 8) : 0u - lo(0, 8);
            if (!p && !w) return undefined();
            // Offset alone, and the unprivileged LDRT and STRT.
            if (p && (!w || u) && !(u && w && lo(8, 4) == 15)) op.kind = plain;
            else {
                op.kind = kLoadWb;
                op.amount = p; // before the access
            }
            return op;
        }
        if (lo(6, 5)) return undefined();
        op.kind = kLoadR;
        op.m = m;
        op.amount = std::uint8_t(lo(4, 2));
        return op;
    }

    if (hi(8, 3) == 2) { // data processing, registers
        op.d = d;
        op.n = n;
        op.m = m;
        if (t != 15) return undefined();
        const std::uint32_t op1 = hi(4, 4), op2 = lo(4, 4);
        if (op2 == 0 && op1 < 8) {
            op.kind = kShiftR;
            op.shift = std::uint8_t(op1 >> 1);
            op.s = std::uint8_t(op1 & 1);
            return op;
        }
        if (op1 < 6 && op2 >= 8 && n == 15) {
            constexpr std::array<int, 6> what{kLdrsh, kLdrh, -1, -1, kLdrsb, kLdrb};
            if (what[op1] < 0) return undefined();
            op.kind = kExtend;
            op.shift = std::uint8_t(what[op1]);
            op.amount = std::uint8_t(lo(4, 2) * 8);
            return op;
        }
        if (op1 == 9 && op2 >> 2 == 2) {
            op.kind = std::array<std::uint8_t, 4>{kRev, kRev16, kRbit, kRevsh}[op2 & 3];
            return op;
        }
        if (op1 == 11 && op2 == 8) return op.kind = kClz, op;
        return undefined();
    }
    if (hi(7, 4) == 6) {
        op.d = d;
        op.n = n;
        op.m = m;
        op.amount = t;
        if (hi(4, 3) != 0 || lo(4, 4) > 1) return undefined();
        op.kind = lo(4, 4) == 1 ? kMls : t == 15 ? kMul : kMla;
        return op;
    }
    if (hi(7, 4) == 7) {
        op.d = d;       // high word, or the result of the division
        op.amount = t;  // low word
        op.n = n;
        op.m = m;
        const std::uint32_t key = hi(4, 3) << 4 | lo(4, 4);
        switch (key) {
        case 0x00: op.kind = kSmull; return op;
        case 0x1F: op.kind = kSdiv; return op;
        case 0x20: op.kind = kUmull; return op;
        case 0x3F: op.kind = kUdiv; return op;
        case 0x40: op.kind = kSmlal; return op;
        case 0x60: op.kind = kUmlal; return op;
        default: return undefined();
        }
    }
    return undefined();
}

// --- running -----------------------------------------------------------------

bool Cpu::condition(int c) const {
    bool r;
    switch (c >> 1) {
    case 0: r = z_; break;
    case 1: r = c_; break;
    case 2: r = n_; break;
    case 3: r = v_; break;
    case 4: r = c_ && !z_; break;
    case 5: r = n_ == v_; break;
    case 6: r = n_ == v_ && !z_; break;
    default: return true;
    }
    return (c & 1) ? !r : r;
}

inline std::uint32_t Cpu::add(std::uint32_t a, std::uint32_t b, bool carry, bool flags) {
    const std::uint64_t sum = std::uint64_t(a) + b + carry;
    const std::uint32_t r = std::uint32_t(sum);
    if (flags) {
        setNz(r);
        c_ = sum >> 32;
        v_ = ((a ^ r) & (b ^ r)) >> 31;
    }
    return r;
}

std::uint32_t Cpu::shifted(std::uint32_t v, int type, int amount, bool& carry) const {
    if (type == kRrx) {
        const std::uint32_t r = v >> 1 | std::uint32_t(c_) << 31;
        carry = v & 1;
        return r;
    }
    if (amount == 0) return v;
    switch (type) {
    case kLsl:
        carry = amount <= 32 && (v >> (32 - amount) & 1);
        return amount < 32 ? v << amount : 0;
    case kLsr:
        carry = amount <= 32 && (v >> (amount - 1) & 1);
        return amount < 32 ? v >> amount : 0;
    case kAsr:
        if (amount >= 32) {
            carry = v >> 31;
            return carry ? ~0u : 0u;
        }
        carry = v >> (amount - 1) & 1;
        return std::uint32_t(std::int32_t(v) >> amount);
    default: {
        const std::uint32_t r = ror(v, amount);
        carry = r >> 31;
        return r;
    }
    }
}

void Cpu::dataProcessing(const Op& op, std::uint32_t y, bool carry) {
    const int what = op.kind == kDpI ? op.amount : int(op.imm);
    const bool s = op.s == 1 || (op.s == 2 && !inIt_);
    const std::uint32_t x = r_[op.n];
    std::uint32_t r = 0;
    bool logic = true;
    switch (what) {
    case kAnd: r = x & y; break;
    case kBic: r = x & ~y; break;
    case kOrr: r = x | y; break;
    case kOrn: r = x | ~y; break;
    case kEor: r = x ^ y; break;
    case kMov: r = y; break;
    case kMvn: r = ~y; break;
    default:
        logic = false;
        switch (what) {
        case kAdd: r = add(x, y, false, s); break;
        case kAdc: r = add(x, y, c_, s); break;
        case kSbc: r = add(x, ~y, c_, s); break;
        case kSub: r = add(x, ~y, true, s); break;
        default: r = add(~x, y, true, s); break; // RSB
        }
    }
    if (logic && s) {
        setNz(r);
        c_ = carry;
    }
    if (op.d & kNoWrite) return;
    if (op.d == 15) branch(r);
    else r_[op.d] = op.d == 13 ? r & ~3u : r;
}

void Cpu::branch(std::uint32_t target) {
    next_ = target & ~1u;
    cycle += 2; // the pipeline fills again
}

void Cpu::branchExchange(std::uint32_t target) {
    if (ipsr_ && (target >> 28) == 0xF) return leave(target);
    if (!(target & 1)) return fault(UsageFault, 1u << 17); // INVSTATE: ARM code
    branch(target);
}

// At a jump back. If the processor is exactly as it was the last time here and
// nothing changed in between, it goes round until the next event: skip the
// laps that do not matter, without losing a cycle of the count.
void Cpu::waitingLoop() {
    Loop& l = loops_[pc_ >> 1 & 3];
    const std::uint8_t flags = std::uint8_t(n_ | z_ << 1 | c_ << 2 | v_ << 3 | q_ << 4);
    if (l.pc == pc_ && l.changes == changes_ && l.flags == flags &&
        std::memcmp(l.r.data(), r_.data(), sizeof(l.r)) == 0) {
        const Cycle lap = cycle - l.at;
        if (limit_ > cycle && lap > 0) cycle += (limit_ - cycle) / lap * lap;
    } else {
        l.pc = pc_;
        l.changes = changes_;
        l.flags = flags;
        l.r = r_;
    }
    l.at = cycle;
}

template <typename T>
inline std::uint32_t Cpu::load(std::uint32_t address) {
    T v;
    if (address - kRamBase <= ram_.size() - sizeof(T)) {
        std::memcpy(&v, &ram_[address - kRamBase], sizeof(T));
        return v;
    }
    if (address - kFlashBase <= flash_.size() - sizeof(T)) {
        std::memcpy(&v, &flash_[address - kFlashBase], sizeof(T));
        return v;
    }
    return loadSlow(address, int(sizeof(T)));
}

template <typename T>
inline void Cpu::store(std::uint32_t address, std::uint32_t value) {
    if (address - kRamBase <= ram_.size() - sizeof(T)) {
        const T v = T(value);
        T old;
        std::uint8_t* at = &ram_[address - kRamBase];
        std::memcpy(&old, at, sizeof(T));
        if (old != v) {
            std::memcpy(at, &v, sizeof(T));
            ++changes_;
        }
        return;
    }
    storeSlow(address, int(sizeof(T)), value);
}

std::uint32_t Cpu::loadSlow(std::uint32_t address, int size) {
    if (address <= flash_.size() - size_t(size)) { // the flash also shows at 0
        std::uint32_t v = 0;
        std::memcpy(&v, &flash_[address], size_t(size));
        return v;
    }
    // Bit banding: each bit of the RAM and of the peripherals has a word.
    if ((address & 0xFE000000) == 0x22000000 || (address & 0xFE000000) == 0x42000000) {
        const std::uint32_t offset = address & 0x1FFFFFF;
        const std::uint32_t word = load<std::uint32_t>((address & 0xF0000000) + (offset >> 5 & ~3u));
        return word >> (offset >> 2 & 31) & 1;
    }
    if (address & std::uint32_t(size - 1)) { // not aligned: in pieces
        if (address >= 0x40000000) return fault(UsageFault, 1u << 24), 0;
        std::uint32_t v = 0;
        for (int i = 0; i < size && !aborted_; ++i) v |= load<std::uint8_t>(address + std::uint32_t(i)) << (8 * i);
        return v;
    }
    if ((address & 0xFFFF0000) == 0xE0000000) {
        const std::uint32_t v = readSystem(address & ~3u) >> (8 * (address & 3));
        return size == 4 ? v : v & ((1u << (8 * size)) - 1);
    }
    std::uint32_t v = 0;
    if (bus_.read(address, size, v)) return v;
    bfar_ = address;
    fault(BusFault, 1u << 9 | 1u << 15);
    return 0;
}

void Cpu::storeSlow(std::uint32_t address, int size, std::uint32_t value) {
    ++changes_;
    if ((address & 0xFE000000) == 0x22000000 || (address & 0xFE000000) == 0x42000000) {
        const std::uint32_t offset = address & 0x1FFFFFF, word = (address & 0xF0000000) + (offset >> 5 & ~3u);
        const std::uint32_t bit = 1u << (offset >> 2 & 31), old = load<std::uint32_t>(word);
        if (!aborted_) store<std::uint32_t>(word, value & 1 ? old | bit : old & ~bit);
        return;
    }
    if (address & std::uint32_t(size - 1)) {
        if (address >= 0x40000000) return fault(UsageFault, 1u << 24);
        for (int i = 0; i < size && !aborted_; ++i) store<std::uint8_t>(address + std::uint32_t(i), value >> (8 * i));
        return;
    }
    if (size < 4) value &= (1u << (8 * size)) - 1;
    if ((address & 0xFFFF0000) == 0xE0000000) {
        const std::uint32_t word = address & ~3u, shift = 8 * (address & 3);
        if (size < 4) {
            // The priorities are written a byte at a time; elsewhere the rest is 0.
            const bool priorities = (word >= 0xE000E400 && word < 0xE000E500) || (word >= 0xE000ED18 && word < 0xE000ED24);
            const std::uint32_t mask = ((1u << (8 * size)) - 1) << shift;
            value = value << shift | (priorities ? readSystem(word) & ~mask : 0);
        }
        return writeSystem(word, value);
    }
    if (bus_.write(address, size, value)) return;
    bfar_ = address;
    fault(BusFault, 1u << 9 | 1u << 15);
}

void Cpu::loadStore(const Op& op, std::uint32_t address) {
    switch (op.shift) {
    case kStr: return store<std::uint32_t>(address, r_[op.d]);
    case kStrb: return store<std::uint8_t>(address, r_[op.d]);
    case kStrh: return store<std::uint16_t>(address, r_[op.d]);
    default: break;
    }
    std::uint32_t v;
    switch (op.shift) {
    case kLdr: v = load<std::uint32_t>(address); break;
    case kLdrb: v = load<std::uint8_t>(address); break;
    case kLdrh: v = load<std::uint16_t>(address); break;
    case kLdrsb: v = signExtend(load<std::uint8_t>(address), 8); break;
    default: v = signExtend(load<std::uint16_t>(address), 16); break;
    }
    if (aborted_) return;
    ++cycle;
    if (op.d == 15) return; // the caller jumps after it changed the base
    r_[op.d] = v;
}

void Cpu::loadMultiple(const Op& op) {
    const std::uint32_t count = std::uint32_t(std::popcount(op.imm)), base = r_[op.n];
    std::uint32_t at = op.shift ? base - 4 * count : base;
    if (at & 3) return fault(UsageFault, 1u << 24);
    const std::uint32_t after = op.shift ? at : base + 4 * count;
    std::array<std::uint32_t, 16> v{};
    for (size_t i = 0; i < 16; ++i)
        if (op.imm >> i & 1) {
            v[i] = load<std::uint32_t>(at);
            if (aborted_) return;
            at += 4;
        }
    cycle += count;
    if (op.amount) r_[op.n] = after;
    for (size_t i = 0; i < 15; ++i)
        if (op.imm >> i & 1) r_[i] = v[i];
    if (op.imm >> 15 & 1) branchExchange(v[15]);
}

void Cpu::storeMultiple(const Op& op) {
    const std::uint32_t count = std::uint32_t(std::popcount(op.imm)), base = r_[op.n];
    std::uint32_t at = op.shift ? base - 4 * count : base;
    if (at & 3) return fault(UsageFault, 1u << 24);
    const std::uint32_t after = op.shift ? at : base + 4 * count;
    for (size_t i = 0; i < 16; ++i)
        if (op.imm >> i & 1) {
            store<std::uint32_t>(at, r_[i]);
            if (aborted_) return;
            at += 4;
        }
    cycle += count;
    if (op.amount) r_[op.n] = after;
}

inline void Cpu::execute(const Op& op) {
    const auto flags = [&] { return op.s == 1 || (op.s == 2 && !inIt_); };
    switch (op.kind) {
    case kNop: break;
    case kMovI:
        r_[op.d] = op.imm;
        if (op.s && flags()) setNz(op.imm);
        break;
    case kMovR:
        if (op.d == 15) branch(r_[op.m]);
        else r_[op.d] = op.d == 13 ? r_[op.m] & ~3u : r_[op.m];
        break;
    case kAddI:
        r_[op.d] = add(r_[op.n], op.imm, false, op.s && flags());
        if (op.d == 13) r_[13] &= ~3u;
        break;
    case kSubI:
        r_[op.d] = add(r_[op.n], ~op.imm, true, op.s && flags());
        if (op.d == 13) r_[13] &= ~3u;
        break;
    case kCmpI: add(r_[op.n], ~op.imm, true, true); break;
    case kAddR: {
        const std::uint32_t r = add(r_[op.n], r_[op.m], false, op.s && flags());
        if (op.d == 15) branch(r);
        else r_[op.d] = op.d == 13 ? r & ~3u : r;
        break;
    }
    case kSubR: r_[op.d] = add(r_[op.n], ~r_[op.m], true, op.s && flags()); break;
    case kCmpR: add(r_[op.n], ~r_[op.m], true, true); break;
    case kShiftI: {
        bool carry = c_;
        const std::uint32_t r = shifted(r_[op.m], op.shift, op.amount, carry);
        r_[op.d] = r;
        if (flags()) {
            setNz(r);
            c_ = carry;
        }
        break;
    }
    case kDpI: dataProcessing(op, op.imm, op.shift ? op.shift == 2 : c_); break;
    case kDpR: {
        bool carry = c_;
        const std::uint32_t y = shifted(r_[op.m], op.shift, op.amount, carry);
        dataProcessing(op, y, carry);
        break;
    }
    case kShiftR: {
        bool carry = c_;
        const std::uint32_t r = shifted(r_[op.n], op.shift, int(r_[op.m] & 0xFF), carry);
        r_[op.d] = r;
        if (flags()) {
            setNz(r);
            c_ = carry;
        }
        break;
    }
    case kMul:
        r_[op.d] = r_[op.n] * r_[op.m];
        if (op.s && flags()) setNz(r_[op.d]);
        break;
    case kMla: r_[op.d] = r_[op.amount] + r_[op.n] * r_[op.m]; ++cycle; break;
    case kMls: r_[op.d] = r_[op.amount] - r_[op.n] * r_[op.m]; ++cycle; break;
    case kUmull: case kUmlal: case kSmull: case kSmlal: {
        std::uint64_t r = op.kind == kUmull || op.kind == kUmlal
            ? std::uint64_t(r_[op.n]) * r_[op.m]
            : std::uint64_t(std::int64_t(std::int32_t(r_[op.n])) * std::int32_t(r_[op.m]));
        if (op.kind == kUmlal || op.kind == kSmlal) r += std::uint64_t(r_[op.d]) << 32 | r_[op.amount];
        r_[op.amount] = std::uint32_t(r);
        r_[op.d] = std::uint32_t(r >> 32);
        cycle += 3;
        break;
    }
    case kUdiv: case kSdiv: {
        const std::uint32_t x = r_[op.n], y = r_[op.m];
        if (y == 0) {
            if (ccr_ & 1u << 4) return fault(UsageFault, 1u << 25); // DIVBYZERO
            r_[op.d] = 0;
        } else if (op.kind == kUdiv) {
            r_[op.d] = x / y;
        } else {
            r_[op.d] = x == 0x80000000u && y == ~0u ? x : std::uint32_t(std::int32_t(x) / std::int32_t(y));
        }
        // 2 to 12 cycles: it stops early for small quotients.
        cycle += Cycle(1 + std::max(0, int(std::bit_width(x)) - int(std::bit_width(y))) / 4);
        break;
    }
    case kMovT: r_[op.d] = (r_[op.d] & 0xFFFF) | op.imm << 16; break;
    case kSbfx: r_[op.d] = signExtend(r_[op.n] >> op.amount, int(op.imm)); break;
    case kUbfx: r_[op.d] = r_[op.n] >> op.amount & (op.imm == 32 ? ~0u : (1u << op.imm) - 1); break;
    case kBfi: {
        const std::uint32_t mask = (op.imm == 32 ? ~0u : (1u << op.imm) - 1) << op.amount;
        const std::uint32_t from = op.n == 15 ? 0 : r_[op.n] << op.amount;
        r_[op.d] = (r_[op.d] & ~mask) | (from & mask);
        break;
    }
    case kSsat: case kUsat: {
        bool carry = false;
        const std::int32_t v = std::int32_t(shifted(r_[op.n], op.shift, op.amount, carry));
        const std::int64_t top = op.kind == kSsat ? (std::int64_t(1) << (op.imm - 1)) - 1 : (std::int64_t(1) << op.imm) - 1;
        const std::int64_t bottom = op.kind == kSsat ? -top - 1 : 0;
        const std::int64_t r = v > top ? top : v < bottom ? bottom : v;
        if (r != v) q_ = true;
        r_[op.d] = std::uint32_t(r);
        break;
    }
    case kClz: r_[op.d] = std::uint32_t(std::countl_zero(r_[op.m])); break;
    case kRbit: {
        std::uint32_t v = r_[op.m], r = 0;
        for (int i = 0; i < 32; ++i, v >>= 1) r = r << 1 | (v & 1);
        r_[op.d] = r;
        break;
    }
    case kRev: {
        const std::uint32_t v = r_[op.m];
        r_[op.d] = v << 24 | (v & 0xFF00) << 8 | (v >> 8 & 0xFF00) | v >> 24;
        break;
    }
    case kRev16: {
        const std::uint32_t v = r_[op.m];
        r_[op.d] = (v & 0x00FF00FF) << 8 | (v >> 8 & 0x00FF00FF);
        break;
    }
    case kRevsh: {
        const std::uint32_t v = r_[op.m];
        r_[op.d] = signExtend((v & 0xFF) << 8 | (v >> 8 & 0xFF), 16);
        break;
    }
    case kExtend: {
        const std::uint32_t v = ror(r_[op.m], op.amount);
        switch (op.shift) {
        case kLdrb: r_[op.d] = v & 0xFF; break;
        case kLdrh: r_[op.d] = v & 0xFFFF; break;
        case kLdrsb: r_[op.d] = signExtend(v, 8); break;
        default: r_[op.d] = signExtend(v, 16); break;
        }
        break;
    }

    case kB:
        branch(op.imm);
        if (op.imm <= pc_) {
            // "Stop here" inside the handler of a fault: the program broke.
            if (op.imm == pc_ && ipsr_ >= HardFault && ipsr_ <= UsageFault) {
                lost_ = true;
                look();
            }
            waitingLoop();
        }
        break;
    case kBc:
        if (condition(op.d)) {
            branch(op.imm);
            if (op.imm <= pc_) waitingLoop();
        }
        break;
    case kBl:
        r_[14] = next_ | 1;
        branch(op.imm);
        break;
    case kBx: branchExchange(r_[op.m]); break;
    case kBlx: {
        const std::uint32_t to = r_[op.m];
        r_[14] = next_ | 1;
        branchExchange(to);
        break;
    }
    case kCbz: if (r_[op.n] == 0) branch(op.imm); break;
    case kCbnz: if (r_[op.n] != 0) branch(op.imm); break;
    case kTable: {
        const std::uint32_t v = op.amount ? load<std::uint16_t>(r_[op.n] + r_[op.m] * 2) : load<std::uint8_t>(r_[op.n] + r_[op.m]);
        if (aborted_) break;
        branch(r_[15] + v * 2);
        ++cycle;
        break;
    }

    case kLoadAt:
        if (op.d == 15) {
            const std::uint32_t to = load<std::uint32_t>(op.imm);
            if (!aborted_) branchExchange(to);
        } else {
            loadStore(op, op.imm);
        }
        break;
    case kLdrI: {
        const std::uint32_t v = load<std::uint32_t>(r_[op.n] + op.imm);
        if (aborted_) break;
        ++cycle;
        if (op.d == 15) branchExchange(v);
        else r_[op.d] = v;
        break;
    }
    case kStrI: store<std::uint32_t>(r_[op.n] + op.imm, r_[op.d]); break;
    case kLoadI: loadStore(op, r_[op.n] + op.imm); break;
    case kLoadR: {
        const std::uint32_t at = r_[op.n] + (r_[op.m] << op.amount);
        if (op.d == 15) {
            const std::uint32_t to = load<std::uint32_t>(at);
            if (!aborted_) branchExchange(to);
        } else {
            loadStore(op, at);
        }
        break;
    }
    case kLoadWb: {
        const std::uint32_t moved = r_[op.n] + op.imm, at = op.amount ? moved : r_[op.n];
        if (op.d == 15) {
            const std::uint32_t to = load<std::uint32_t>(at);
            if (aborted_) break;
            r_[op.n] = moved;
            branchExchange(to);
            break;
        }
        loadStore(op, at);
        if (!aborted_) r_[op.n] = moved;
        break;
    }
    case kLdm: loadMultiple(op); break;
    case kStm: storeMultiple(op); break;
    case kLdrd: case kStrd: {
        const std::uint32_t moved = r_[op.n] + op.imm, at = op.shift & 1 ? moved : r_[op.n];
        if (at & 3) return fault(UsageFault, 1u << 24);
        if (op.kind == kLdrd) {
            const std::uint32_t x = load<std::uint32_t>(at);
            const std::uint32_t y = aborted_ ? 0 : load<std::uint32_t>(at + 4);
            if (aborted_) break;
            r_[op.d] = x;
            r_[op.m] = y;
        } else {
            store<std::uint32_t>(at, r_[op.d]);
            if (!aborted_) store<std::uint32_t>(at + 4, r_[op.m]);
            if (aborted_) break;
        }
        if (op.shift & 2) r_[op.n] = moved;
        cycle += 2;
        break;
    }
    case kLdrex: {
        const std::uint32_t at = r_[op.n] + op.imm;
        const std::uint32_t v = op.amount == 4 ? load<std::uint32_t>(at) : op.amount == 2 ? load<std::uint16_t>(at) : load<std::uint8_t>(at);
        if (aborted_) break;
        r_[op.d] = v;
        exclusive_ = at;
        exclusiveOn_ = true;
        ++changes_;
        ++cycle;
        break;
    }
    case kStrex: {
        const std::uint32_t at = r_[op.n] + op.imm;
        const bool mine = exclusiveOn_ && exclusive_ == at;
        exclusiveOn_ = false;
        ++changes_;
        if (mine) {
            if (op.amount == 4) store<std::uint32_t>(at, r_[op.d]);
            else if (op.amount == 2) store<std::uint16_t>(at, r_[op.d]);
            else store<std::uint8_t>(at, r_[op.d]);
            if (aborted_) break;
        }
        r_[op.m] = !mine;
        ++cycle;
        break;
    }
    case kClrex: exclusiveOn_ = false; break;

    case kSvc:
        if (priorityOf(SvCall) >= executionPriority()) { // cannot run now
            hfsr_ |= 1u << 30;
            pc_ = next_;
            fault(HardFault, 0);
        } else {
            pending_[SvCall] = true;
            ++changes_;
            look();
        }
        break;
    case kBkpt:
        if (onBreakpoint && onBreakpoint(int(op.imm))) break;
        hfsr_ |= 1u << 31; // without a debugger it is a fault
        fault(HardFault, 0);
        break;
    case kCps:
        if (op.imm & 2) primask_ = op.d;
        if (op.imm & 1) faultmask_ = op.d;
        ++changes_;
        look();
        break;
    case kMrs: r_[op.d] = special(int(op.imm)); ++cycle; break;
    case kMsr: setSpecial(int(op.imm), r_[op.n], op.amount); ++cycle; break;
    case kIt: it_ = std::uint8_t(op.imm); break;
    case kWfi:
        ++changes_;
        bus_.sleep(scr_ & 4);
        break;
    case kWfe:
        ++changes_;
        if (event_) event_ = false;
        else bus_.sleep(scr_ & 4);
        break;
    case kSev: event_ = true; break;
    default: fault(UsageFault, 1u << 16); break; // UNDEFINSTR
    }
}

bool Cpu::fetch(Op& op) {
    std::uint16_t half[2] = {0, 0};
    for (int i = 0; i < 2; ++i) {
        const std::uint32_t at = pc_ + std::uint32_t(2 * i);
        const std::uint8_t* from = nullptr;
        if (at - kRamBase <= ram_.size() - 2) from = &ram_[at - kRamBase];
        else if (at - kFlashBase <= flash_.size() - 2) from = &flash_[at - kFlashBase];
        else if (at <= flash_.size() - 2) from = &flash_[at];
        else if (i == 0) return false;
        if (from) std::memcpy(&half[i], from, 2);
    }
    op = decode(pc_, half[0], half[1]);
    return true;
}

void Cpu::run(Cycle limit) {
    setLimit(limit);
    const std::uint32_t codeBytes = std::uint32_t(flash_.size());
    for (;;) {
        if (lost_) return;
        if (attention_) {
            attention_ = false;
            limit_ = wanted_;
            if (const int e = nextException()) enter(e);
            continue;
        }
        if (cycle >= limit_) return;
        while (cycle < limit_) {
            const std::uint32_t offset = pc_ - kFlashBase;
            Op copy;
            const Op* op;
            if (offset < codeBytes) {
                op = &code_[offset >> 1];
            } else {
                if (!fetch(copy)) {
                    fault(BusFault, 1u << 8); // IBUSERR
                    aborted_ = false;
                    break;
                }
                op = &copy;
            }
            next_ = pc_ + op->size;
            r_[15] = pc_ + 4;
            ++cycle;
            inIt_ = it_ != 0;
            if (inIt_) {
                const int c = it_ >> 4;
                it_ = it_ & 7 ? std::uint8_t((it_ & 0xE0) | (it_ << 1 & 0x1F)) : 0;
                if (!condition(c)) {
                    pc_ = next_;
                    continue;
                }
            }
            execute(*op);
            if (aborted_) {
                aborted_ = false;
                break;
            }
            pc_ = next_;
        }
    }
}

void Cpu::setMemory(std::uint32_t flashBytes, std::uint32_t ramBytes) {
    flash_.assign(flashBytes, 0xFF);
    ram_.assign(ramBytes, 0);
    code_.assign(flashBytes / 2, Op{});
    flashChanged(0, flashBytes);
}

void Cpu::flashChanged(std::uint32_t offset, std::uint32_t bytes) {
    const auto half = [&](std::uint32_t at) {
        return at + 1 < flash_.size() ? std::uint16_t(flash_[at] | flash_[at + 1] << 8) : std::uint16_t(0xFFFF);
    };
    // The one before may be the first half of an instruction of two.
    for (std::uint32_t at = offset < 2 ? 0 : (offset - 2) & ~1u; at < offset + bytes && at + 1 < flash_.size(); at += 2)
        code_[at / 2] = decode(kFlashBase + at, half(at), half(at + 2));
    ++changes_;
}

} // namespace simc::stm32

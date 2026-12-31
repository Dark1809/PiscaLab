// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The processor: decoding and the instructions, with the flags and the number
// of clock cycles of the "AVR Instruction Set Manual".
#include "simc/avr/Machine.h"

namespace simc::avr {
namespace {

enum Kind : std::uint8_t {
    Unknown, Nop, Movw, Muls, Mulsu, Fmul, Fmuls, Fmulsu, Cpc, Sbc, Add, Cpse, Cp, Sub, Adc, And, Eor, Or, Mov,
    Cpi, Sbci, Subi, Ori, Andi, LddZ, LddY, StdZ, StdY, Lds, LdZInc, LdZDec, LpmZ, LpmZInc, ElpmZ, ElpmZInc,
    LdYInc, LdYDec, LdX, LdXInc, LdXDec, Pop, Sts, StZInc, StZDec, StYInc, StYDec, StX, StXInc, StXDec, Push,
    Com, Neg, Swap, Inc, Asr, Lsr, Ror, Dec, Bset, Bclr, Ijmp, Eijmp, Icall, Eicall, Ret, Reti, Sleep, Break, Wdr,
    Spm, Jmp, Call, Adiw, Sbiw, Cbi, Sbic, Sbi, Sbis, Mul, In, Out, Rjmp, Rcall, Ldi, Brbs, Brbc, Bld, Bst, Sbrc,
    Sbrs
};

// Status register.
enum : std::uint8_t { C = 1, Z = 2, N = 4, V = 8, S = 16, H = 32, T = 64, I = 128 };

constexpr std::uint8_t bit(int n) { return std::uint8_t(1u << n); }

// S is always N xor V.
std::uint8_t withSign(unsigned f) { return std::uint8_t(f | (((f & N) != 0) != ((f & V) != 0) ? S : 0)); }

// Flags of an addition: the carries out of bits 3 and 7, bit by bit.
std::uint8_t addFlags(std::uint8_t a, std::uint8_t b, std::uint8_t r) {
    const unsigned carry = (a & b) | (b & ~r) | (~r & a);
    unsigned f = 0;
    if (carry & 0x80) f |= C;
    if (carry & 0x08) f |= H;
    if (((a & b & ~r) | (~a & ~b & r)) & 0x80) f |= V;
    if (r & 0x80) f |= N;
    if (r == 0) f |= Z;
    return withSign(f);
}
std::uint8_t subFlags(std::uint8_t a, std::uint8_t b, std::uint8_t r) {
    const unsigned borrow = (~a & b) | (b & r) | (r & ~a);
    unsigned f = 0;
    if (borrow & 0x80) f |= C;
    if (borrow & 0x08) f |= H;
    if (((a & ~b & ~r) | (~a & b & r)) & 0x80) f |= V;
    if (r & 0x80) f |= N;
    if (r == 0) f |= Z;
    return withSign(f);
}
std::uint8_t logicFlags(std::uint8_t r) { return withSign((r & 0x80 ? N : 0) | (r == 0 ? Z : 0)); }
// Shifts to the right: V is N xor C.
std::uint8_t shiftFlags(std::uint8_t before, std::uint8_t r) {
    unsigned f = (before & 1 ? C : 0) | (r & 0x80 ? N : 0) | (r == 0 ? Z : 0);
    if (((f & N) != 0) != ((f & C) != 0)) f |= V;
    return withSign(f);
}

constexpr std::uint8_t kArithmetic = C | Z | N | V | S | H;
constexpr std::uint8_t kLogic = Z | N | V | S;

int sign(int value, int bits) { return value & (1 << (bits - 1)) ? value - (1 << bits) : value; }

} // namespace

Machine::Op Machine::decode(std::uint16_t w, std::uint16_t next, const ChipData& chip) {
    const auto op = [](Kind k, int d = 0, int r = 0, int v = 0) {
        return Op{k, std::uint8_t(d), std::uint8_t(r), 0, v};
    };
    const int d5 = (w >> 4) & 31, r5 = (w & 15) | ((w >> 5) & 16);
    const int d4 = 16 + ((w >> 4) & 15), k8 = (w & 15) | ((w >> 4) & 0xF0);
    const bool hasMul = chip.core != ChipData::Core::Tiny;
    switch (w >> 12) {
    case 0x0:
        switch ((w >> 8) & 15) {
        case 0: return op(w == 0 ? Nop : Unknown);
        case 1: return op(Movw, ((w >> 4) & 15) * 2, (w & 15) * 2);
        case 2: return op(hasMul ? Muls : Unknown, d4, 16 + (w & 15));
        case 3: {
            const Kind k[] = {Mulsu, Fmul, Fmuls, Fmulsu};
            return op(hasMul ? k[((w >> 6) & 2) | ((w >> 3) & 1)] : Unknown, 16 + ((w >> 4) & 7), 16 + (w & 7));
        }
        default: {
            const Kind k[] = {Unknown, Cpc, Sbc, Add};
            return op(k[(w >> 10) & 3], d5, r5);
        }
        }
    case 0x1: {
        const Kind k[] = {Cpse, Cp, Sub, Adc};
        return op(k[(w >> 10) & 3], d5, r5);
    }
    case 0x2: {
        const Kind k[] = {And, Eor, Or, Mov};
        return op(k[(w >> 10) & 3], d5, r5);
    }
    case 0x3: return op(Cpi, d4, 0, k8);
    case 0x4: return op(Sbci, d4, 0, k8);
    case 0x5: return op(Subi, d4, 0, k8);
    case 0x6: return op(Ori, d4, 0, k8);
    case 0x7: return op(Andi, d4, 0, k8);
    case 0x8:
    case 0xA: {
        const int q = (w & 7) | ((w >> 7) & 0x18) | ((w >> 8) & 0x20);
        const bool y = w & 8, store = w & 0x200;
        return op(store ? (y ? StdY : StdZ) : (y ? LddY : LddZ), d5, 0, q);
    }
    case 0x9: break;
    case 0xB: {
        const int a = (w & 15) | ((w >> 5) & 0x30);
        return op(w & 0x800 ? Out : In, d5, 0, a + 0x20);
    }
    case 0xC: return op(Rjmp, 0, 0, sign(w & 0xFFF, 12));
    case 0xD: return op(Rcall, 0, 0, sign(w & 0xFFF, 12));
    case 0xE: return op(Ldi, d4, 0, k8);
    default:
        if (!(w & 0x800)) return op(w & 0x400 ? Brbc : Brbs, w & 7, 0, sign((w >> 3) & 0x7F, 7));
        if (w & 8) return op(Unknown);
        const Kind k[] = {Bld, Bst, Sbrc, Sbrs};
        return op(k[(w >> 9) & 3], d5, w & 7);
    }

    // 1001 xxxx xxxx xxxx
    switch ((w >> 9) & 7) {
    case 0:
        switch (w & 15) {
        case 0: return op(Lds, d5, 0, next);
        case 1: return op(LdZInc, d5);
        case 2: return op(LdZDec, d5);
        case 4: return op(LpmZ, d5);
        case 5: return op(LpmZInc, d5);
        case 6: return op(ElpmZ, d5);
        case 7: return op(ElpmZInc, d5);
        case 9: return op(LdYInc, d5);
        case 10: return op(LdYDec, d5);
        case 12: return op(LdX, d5);
        case 13: return op(LdXInc, d5);
        case 14: return op(LdXDec, d5);
        case 15: return op(Pop, d5);
        default: return op(Unknown);
        }
    case 1:
        switch (w & 15) {
        case 0: return op(Sts, d5, 0, next);
        case 1: return op(StZInc, d5);
        case 2: return op(StZDec, d5);
        case 9: return op(StYInc, d5);
        case 10: return op(StYDec, d5);
        case 12: return op(StX, d5);
        case 13: return op(StXInc, d5);
        case 14: return op(StXDec, d5);
        case 15: return op(Push, d5);
        default: return op(Unknown);
        }
    case 2:
        switch (w & 15) {
        case 0: return op(Com, d5);
        case 1: return op(Neg, d5);
        case 2: return op(Swap, d5);
        case 3: return op(Inc, d5);
        case 5: return op(Asr, d5);
        case 6: return op(Lsr, d5);
        case 7: return op(Ror, d5);
        case 10: return op(Dec, d5);
        case 8:
            if (!(w & 0x100)) return op(w & 0x80 ? Bclr : Bset, (w >> 4) & 7);
            switch ((w >> 4) & 15) {
            case 0: return op(Ret);
            case 1: return op(Reti);
            case 8: return op(Sleep);
            case 9: return op(Break);
            case 10: return op(Wdr);
            case 12: return op(LpmZ, 0);
            case 13: return op(ElpmZ, 0);
            case 14: return op(Spm);
            default: return op(Unknown);
            }
        case 9:
            switch ((w >> 4) & 31) {
            case 0: return op(Ijmp);
            case 1: return op(Eijmp);
            case 16: return op(Icall);
            case 17: return op(Eicall);
            default: return op(Unknown);
            }
        case 12:
        case 13:
        case 14:
        case 15: {
            const int high = ((w >> 3) & 0x3E) | (w & 1);
            return op(w & 2 ? Call : Jmp, 0, 0, (high << 16) | next);
        }
        default: return op(Unknown);
        }
    case 3: {
        const int k6 = (w & 15) | ((w >> 2) & 0x30);
        return op(w & 0x100 ? Sbiw : Adiw, 24 + ((w >> 3) & 6), 0, k6);
    }
    case 4:
    case 5: {
        const Kind k[] = {Cbi, Sbic, Sbi, Sbis};
        return op(k[(w >> 8) & 3], w & 7, 0, ((w >> 3) & 31) + 0x20);
    }
    default: return op(hasMul ? Mul : Unknown, d5, r5);
    }
}

std::uint8_t Machine::load(int a) {
    if (size_t(a) >= data_.size()) return 0;
    if (a == sregAddr_) return sreg_;
    if (Peripheral* p = hooks_[size_t(a)]) return p->read(a);
    return data_[size_t(a)];
}

void Machine::store(int a, std::uint8_t v) {
    if (size_t(a) >= data_.size()) return;
    if (a == sregAddr_) {
        if (!(sreg_ & I) && (v & I)) hold_ = true;
        sreg_ = v;
        attention_ = true;
        return;
    }
    if (Peripheral* p = hooks_[size_t(a)]) {
        p->write(a, v);
        if (p != portRegisters_) irqChanged(); // it may be a flag or an enable bit
        return;
    }
    data_[size_t(a)] = v;
}

void Machine::setBit(int a, int n, bool on) {
    if (strobe_[size_t(a)] && !chip_.classicIo) {
        // Only the bit named is written: the other flags stay as they are.
        if (on) store(a, bit(n));
        return;
    }
    const std::uint8_t v = load(a);
    store(a, std::uint8_t(on ? v | bit(n) : v & ~bit(n)));
}

void Machine::push(std::uint8_t v) {
    const int sp = data_[size_t(spl_)] | (sph_ >= 0 ? data_[size_t(sph_)] << 8 : 0);
    store(sp, v);
    data_[size_t(spl_)] = std::uint8_t(sp - 1);
    if (sph_ >= 0) data_[size_t(sph_)] = std::uint8_t((sp - 1) >> 8);
}

std::uint8_t Machine::pop() {
    const int sp = (data_[size_t(spl_)] | (sph_ >= 0 ? data_[size_t(sph_)] << 8 : 0)) + 1;
    data_[size_t(spl_)] = std::uint8_t(sp);
    if (sph_ >= 0) data_[size_t(sph_)] = std::uint8_t(sp >> 8);
    return load(sp & 0xFFFF);
}

void Machine::pushPc() {
    push(std::uint8_t(pc_));
    push(std::uint8_t(pc_ >> 8));
    if (wide_) push(std::uint8_t(pc_ >> 16));
}

void Machine::popPc() {
    std::uint32_t v = wide_ ? std::uint32_t(pop()) << 16 : 0;
    v |= std::uint32_t(pop()) << 8;
    v |= pop();
    pc_ = v & pcMask_;
}

void Machine::skipNext() {
    const Kind k = Kind(code_[pc_].kind);
    const int words = k == Lds || k == Sts || k == Jmp || k == Call ? 2 : 1;
    pc_ = (pc_ + unsigned(words)) & pcMask_;
    cycle_ += unsigned(words);
}

// One instruction. The clock moves at the end, so a register is read and
// written in the first cycle of its instruction.
void Machine::execute() {
    const Op op = code_[pc_];
    std::uint8_t* const reg = data_.data();
    pc_ = (pc_ + 1) & pcMask_;
    int cycles = 1;

    const auto flags = [&](std::uint8_t mask, std::uint8_t f) { sreg_ = std::uint8_t((sreg_ & ~mask) | f); };
    const auto pair = [&](int r) { return int(reg[r] | reg[r + 1] << 8); };
    const auto setPair = [&](int r, int v) {
        reg[r] = std::uint8_t(v);
        reg[r + 1] = std::uint8_t(v >> 8);
    };
    const auto subtract = [&](std::uint8_t b, bool withCarry, bool keep) {
        const std::uint8_t a = reg[op.d];
        const std::uint8_t r = std::uint8_t(a - b - (withCarry && (sreg_ & C) ? 1 : 0));
        std::uint8_t f = subFlags(a, b, r);
        if (withCarry && !(sreg_ & Z)) f &= std::uint8_t(~Z); // Z: the whole number so far is 0
        flags(kArithmetic, f);
        if (keep) reg[op.d] = r;
    };
    const auto logic = [&](std::uint8_t r) {
        reg[op.d] = r;
        flags(kLogic, logicFlags(r));
    };
    const auto product = [&](int p, bool fractional) {
        flags(C | Z, std::uint8_t((p & 0x8000 ? C : 0)));
        if (fractional) p *= 2;
        if ((p & 0xFFFF) == 0) sreg_ |= Z;
        setPair(0, p);
        cycles = 2;
    };
    const auto loadFrom = [&](int pointer, int before, int after) {
        const int a = (pair(pointer) + before) & 0xFFFF;
        const std::uint8_t v = load(a);
        if (before || after) setPair(pointer, a + after);
        reg[op.d] = v;
        cycles = 2;
    };
    const auto storeTo = [&](int pointer, int before, int after) {
        const int a = (pair(pointer) + before) & 0xFFFF;
        const std::uint8_t v = reg[op.d];
        if (before || after) setPair(pointer, a + after);
        store(a, v);
        cycles = 2;
    };
    const auto fromFlash = [&](bool extended, bool increment) {
        std::uint32_t z = std::uint32_t(pair(30));
        if (extended && rampz_ >= 0) z |= std::uint32_t(data_[size_t(rampz_)]) << 16;
        std::uint8_t v = z < flash_.size() ? flash_[z] : 0xFF;
        // Signature row: SIGRD in SPMCSR, then LPM.
        if (spmcsr_ >= 0 && (data_[size_t(spmcsr_)] & 0x21) == 0x21) {
            v = (z & 1) || z > 4 ? 0xFF : std::uint8_t(chip_.signature >> (16 - 4 * z));
            data_[size_t(spmcsr_)] &= std::uint8_t(~0x21);
        }
        reg[op.d] = v;
        if (increment) {
            ++z;
            setPair(30, int(z & 0xFFFF));
            if (extended && rampz_ >= 0) data_[size_t(rampz_)] = std::uint8_t(z >> 16);
        }
        cycles = 3;
    };

    switch (Kind(op.kind)) {
    case Unknown:
    case Nop:
    case Break:
    case Spm: // the program memory cannot be written by the program
        break;
    case Movw:
        reg[op.d] = reg[op.r];
        reg[op.d + 1] = reg[op.r + 1];
        break;
    case Mul: product(reg[op.d] * reg[op.r], false); break;
    case Muls: product(std::int8_t(reg[op.d]) * std::int8_t(reg[op.r]), false); break;
    case Mulsu: product(std::int8_t(reg[op.d]) * reg[op.r], false); break;
    case Fmul: product(reg[op.d] * reg[op.r], true); break;
    case Fmuls: product(std::int8_t(reg[op.d]) * std::int8_t(reg[op.r]), true); break;
    case Fmulsu: product(std::int8_t(reg[op.d]) * reg[op.r], true); break;

    case Add:
    case Adc: {
        const std::uint8_t a = reg[op.d], b = reg[op.r];
        const std::uint8_t r = std::uint8_t(a + b + (op.kind == Adc && (sreg_ & C) ? 1 : 0));
        reg[op.d] = r;
        flags(kArithmetic, addFlags(a, b, r));
        break;
    }
    case Sub: subtract(reg[op.r], false, true); break;
    case Subi: subtract(std::uint8_t(op.k), false, true); break;
    case Sbc: subtract(reg[op.r], true, true); break;
    case Sbci: subtract(std::uint8_t(op.k), true, true); break;
    case Cp: subtract(reg[op.r], false, false); break;
    case Cpc: subtract(reg[op.r], true, false); break;
    case Cpi: subtract(std::uint8_t(op.k), false, false); break;

    case And: logic(reg[op.d] & reg[op.r]); break;
    case Andi: logic(std::uint8_t(reg[op.d] & op.k)); break;
    case Or: logic(reg[op.d] | reg[op.r]); break;
    case Ori: logic(std::uint8_t(reg[op.d] | op.k)); break;
    case Eor: logic(reg[op.d] ^ reg[op.r]); break;
    case Mov: reg[op.d] = reg[op.r]; break;
    case Ldi: reg[op.d] = std::uint8_t(op.k); break;
    case Com:
        logic(std::uint8_t(~reg[op.d]));
        sreg_ |= C;
        break;
    case Neg: {
        const std::uint8_t a = reg[op.d], r = std::uint8_t(-a);
        reg[op.d] = r;
        flags(kArithmetic, subFlags(0, a, r));
        break;
    }
    case Swap: reg[op.d] = std::uint8_t(reg[op.d] << 4 | reg[op.d] >> 4); break;
    case Inc: {
        const std::uint8_t r = ++reg[op.d];
        flags(kLogic, withSign((r & 0x80 ? N : 0) | (r == 0 ? Z : 0) | (r == 0x80 ? V : 0)));
        break;
    }
    case Dec: {
        const std::uint8_t r = --reg[op.d];
        flags(kLogic, withSign((r & 0x80 ? N : 0) | (r == 0 ? Z : 0) | (r == 0x7F ? V : 0)));
        break;
    }
    case Asr:
    case Lsr:
    case Ror: {
        const std::uint8_t a = reg[op.d];
        const std::uint8_t top = op.kind == Asr ? a & 0x80 : op.kind == Ror && (sreg_ & C) ? 0x80 : 0;
        const std::uint8_t r = std::uint8_t(a >> 1 | top);
        reg[op.d] = r;
        flags(kLogic | C, shiftFlags(a, r));
        break;
    }
    case Adiw:
    case Sbiw: {
        const int a = pair(op.d), r = (op.kind == Adiw ? a + op.k : a - op.k) & 0xFFFF;
        setPair(op.d, r);
        const bool a15 = a & 0x8000, r15 = r & 0x8000;
        const bool over = op.kind == Adiw ? !a15 && r15 : a15 && !r15;
        const bool carry = op.kind == Adiw ? a15 && !r15 : !a15 && r15;
        flags(kLogic | C, withSign((carry ? C : 0) | (r == 0 ? Z : 0) | (r15 ? N : 0) | (over ? V : 0)));
        cycles = 2;
        break;
    }

    case Bset:
        if (op.d == 7 && !(sreg_ & I)) hold_ = true;
        sreg_ |= bit(op.d);
        attention_ = true;
        break;
    case Bclr: sreg_ &= std::uint8_t(~bit(op.d)); break;
    case Bst: flags(T, reg[op.d] & bit(op.r) ? T : 0); break;
    case Bld: reg[op.d] = std::uint8_t((reg[op.d] & ~bit(op.r)) | (sreg_ & T ? bit(op.r) : 0)); break;

    case LddZ: {
        reg[op.d] = load((pair(30) + op.k) & 0xFFFF);
        cycles = 2;
        break;
    }
    case LddY: {
        reg[op.d] = load((pair(28) + op.k) & 0xFFFF);
        cycles = 2;
        break;
    }
    case StdZ:
        store((pair(30) + op.k) & 0xFFFF, reg[op.d]);
        cycles = 2;
        break;
    case StdY:
        store((pair(28) + op.k) & 0xFFFF, reg[op.d]);
        cycles = 2;
        break;
    case Lds:
        reg[op.d] = load(op.k);
        pc_ = (pc_ + 1) & pcMask_;
        cycles = 2;
        break;
    case Sts:
        store(op.k, reg[op.d]);
        pc_ = (pc_ + 1) & pcMask_;
        cycles = 2;
        break;
    case LdX: loadFrom(26, 0, 0); break;
    case LdXInc: loadFrom(26, 0, 1); break;
    case LdXDec: loadFrom(26, -1, 0); break;
    case LdYInc: loadFrom(28, 0, 1); break;
    case LdYDec: loadFrom(28, -1, 0); break;
    case LdZInc: loadFrom(30, 0, 1); break;
    case LdZDec: loadFrom(30, -1, 0); break;
    case StX: storeTo(26, 0, 0); break;
    case StXInc: storeTo(26, 0, 1); break;
    case StXDec: storeTo(26, -1, 0); break;
    case StYInc: storeTo(28, 0, 1); break;
    case StYDec: storeTo(28, -1, 0); break;
    case StZInc: storeTo(30, 0, 1); break;
    case StZDec: storeTo(30, -1, 0); break;
    case Push:
        push(reg[op.d]);
        cycles = 2;
        break;
    case Pop:
        reg[op.d] = pop();
        cycles = 2;
        break;
    case In: reg[op.d] = load(op.k); break;
    case Out: store(op.k, reg[op.d]); break;
    case Sbi:
        setBit(op.k, op.d, true);
        cycles = 2;
        break;
    case Cbi:
        setBit(op.k, op.d, false);
        cycles = 2;
        break;
    case LpmZ: fromFlash(false, false); break;
    case LpmZInc: fromFlash(false, true); break;
    case ElpmZ: fromFlash(true, false); break;
    case ElpmZInc: fromFlash(true, true); break;

    case Cpse:
        if (reg[op.d] == reg[op.r]) skipNext();
        break;
    case Sbrc:
        if (!(reg[op.d] & bit(op.r))) skipNext();
        break;
    case Sbrs:
        if (reg[op.d] & bit(op.r)) skipNext();
        break;
    case Sbic:
        if (!(load(op.k) & bit(op.d))) skipNext();
        break;
    case Sbis:
        if (load(op.k) & bit(op.d)) skipNext();
        break;
    case Brbs:
        if (sreg_ & bit(op.d)) {
            pc_ = (pc_ + std::uint32_t(op.k)) & pcMask_;
            cycles = 2;
        }
        break;
    case Brbc:
        if (!(sreg_ & bit(op.d))) {
            pc_ = (pc_ + std::uint32_t(op.k)) & pcMask_;
            cycles = 2;
        }
        break;
    case Rjmp:
        pc_ = (pc_ + std::uint32_t(op.k)) & pcMask_;
        cycles = 2;
        break;
    case Jmp:
        pc_ = std::uint32_t(op.k) & pcMask_;
        cycles = 3;
        break;
    case Ijmp:
    case Eijmp:
        pc_ = (std::uint32_t(pair(30)) | (op.kind == Eijmp && eind_ >= 0 ? std::uint32_t(data_[size_t(eind_)]) << 16 : 0)) &
              pcMask_;
        cycles = 2;
        break;
    case Rcall:
        pushPc();
        pc_ = (pc_ + std::uint32_t(op.k)) & pcMask_;
        cycles = wide_ ? 4 : 3;
        break;
    case Icall:
    case Eicall:
        pushPc();
        pc_ = (std::uint32_t(pair(30)) | (op.kind == Eicall && eind_ >= 0 ? std::uint32_t(data_[size_t(eind_)]) << 16 : 0)) &
              pcMask_;
        cycles = wide_ ? 4 : 3;
        break;
    case Call:
        pc_ = (pc_ + 1) & pcMask_;
        pushPc();
        pc_ = std::uint32_t(op.k) & pcMask_;
        cycles = wide_ ? 5 : 4;
        break;
    case Reti:
        sreg_ |= I;
        hold_ = attention_ = true;
        [[fallthrough]];
    case Ret:
        popPc();
        cycles = wide_ ? 5 : 4;
        break;
    case Sleep: sleep(); break;
    case Wdr:
        if (onWatchdogReset) onWatchdogReset();
        break;
    }
    cycle_ += unsigned(cycles);
}

} // namespace simc::avr

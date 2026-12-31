// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Serial ports (USART) and SPI. The bits go out on the pins at their time.
#include "simc/stm32/Machine.h"

namespace simc::stm32 {
namespace {

class Usart final : public Peripheral {
public:
    Usart(Machine& m, int number) : Peripheral(m, number == 1 ? 0x40013800 : 0x40004000 + 0x400 * std::uint32_t(number - 1)),
                                    number_(number), bus_(number == 1 ? 2 : 1) {
        enableRegister = number == 1 ? 0x18 : 0x1C;
        enableBit = number == 1 ? 14 : 15 + number;
        tx_ = m.function("USART" + std::to_string(number) + "_TX");
    }

    void reset() override {
        sr_ = kTxe | kTc;
        brr_ = cr1_ = cr2_ = cr3_ = gtpr_ = 0;
        received_ = waiting_ = arriving_ = 0;
        srRead_ = false;
        bitsLeft_ = 0;
        txDue_ = rxDue_ = idleDue_ = kNever;
        idle();
        update();
    }

    bool steady(std::uint32_t offset) const override { return offset != 4; }

    std::uint32_t read(std::uint32_t offset) override {
        switch (offset) {
        case 0x00: srRead_ = true; return sr_;
        case 0x04:
            sr_ &= ~kRxne;
            if (srRead_) sr_ &= ~(kOre | kIdle | 7u);
            srRead_ = false;
            update();
            return received_;
        case 0x08: return brr_;
        case 0x0C: return cr1_;
        case 0x10: return cr2_;
        case 0x14: return cr3_;
        case 0x18: return gtpr_;
        default: return 0;
        }
    }

    void write(std::uint32_t offset, std::uint32_t v) override {
        switch (offset) {
        case 0x00: sr_ &= v | ~(kRxne | kTc); break; // only these two, writing 0
        case 0x04:
            if (srRead_) sr_ &= ~kTc;
            srRead_ = false;
            if (!sending()) break;
            waiting_ = v & 0x1FF;
            sr_ &= ~kTxe;
            if (bitsLeft_ == 0) load();
            break;
        case 0x08: brr_ = v & 0xFFFF; break;
        case 0x0C:
            cr1_ = v & 0x3FFF;
            if (!sending() && bitsLeft_) {
                bitsLeft_ = 0;
                txDue_ = kNever;
                sr_ |= kTxe | kTc;
            }
            if (bitsLeft_ == 0) idle();
            serialArrived();
            break;
        case 0x10: cr2_ = v & 0x7F6F; break;
        case 0x14: cr3_ = v & 0x7FF; break;
        case 0x18: gtpr_ = v & 0xFFFF; break;
        default: return;
        }
        update();
        plan();
        m_.scheduleChanged();
    }

    void event() override {
        const Cycle now = m_.now();
        if (txDue_ <= now) nextBit();
        if (rxDue_ <= now) {
            rxDue_ = kNever;
            if (sr_ & kRxne) sr_ |= kOre; // nobody read the last one: this is lost
            else {
                received_ = arriving_;
                sr_ |= kRxne;
            }
            idleDue_ = now + frameBits() * bit();
            serialArrived();
        }
        if (idleDue_ <= now) {
            idleDue_ = kNever;
            sr_ |= kIdle;
        }
        update();
        plan();
    }

    void dmaReady(int) override {
        update();
        plan();
    }

    bool serialArrived() override {
        if (!(cr1_ & kUe) || !(cr1_ & kRe) || !brr_) return false;
        std::uint8_t byte = 0;
        if (rxDue_ == kNever && m_.nextSerial && m_.nextSerial(number_, byte)) {
            arriving_ = byte;
            rxDue_ = m_.now() + frameBits() * bit();
            idleDue_ = kNever;
            plan();
        }
        return true;
    }

private:
    static constexpr std::uint32_t kOre = 8, kIdle = 16, kRxne = 32, kTc = 64, kTxe = 128;
    static constexpr std::uint32_t kRe = 4, kTe = 8, kUe = 1u << 13;

    bool sending() const { return (cr1_ & kUe) && (cr1_ & kTe); }
    Cycle bit() const { return Cycle(std::max(1u, brr_)) * Cycle(m_.apbDivider(bus_)); }
    int dataBits() const { return cr1_ & 1u << 12 ? 9 : 8; } // the parity bit is one of them
    int stopBits() const { return (cr2_ >> 12 & 3) == 2 || (cr2_ >> 12 & 3) == 3 ? 2 : 1; }
    Cycle frameBits() const { return Cycle(1 + dataBits() + stopBits()); }
    void idle() { m_.drive(tx_, sending(), true); }

    void load() {
        std::uint32_t data = waiting_;
        const int bits = dataBits();
        if (cr1_ & 1u << 10) { // parity in the last bit
            data &= (1u << (bits - 1)) - 1;
            bool odd = cr1_ & 1u << 9;
            for (int i = 0; i < bits - 1; ++i) odd ^= data >> i & 1;
            data |= std::uint32_t(odd) << (bits - 1);
        }
        data &= (1u << bits) - 1;
        const std::uint8_t byte = std::uint8_t(cr1_ & 1u << 10 ? data & ((1u << (bits - 1)) - 1) : data);
        shift_ = data << 1 | 3u << (bits + 1); // start, data, stop
        bitsLeft_ = int(frameBits());
        sr_ |= kTxe;
        sr_ &= ~kTc;
        txDue_ = m_.now();
        if (m_.onSerial) m_.onSerial(number_, byte);
        nextBit();
    }

    void nextBit() {
        if (bitsLeft_ == 0) return;
        if (sent_ == bitsLeft_) { // the stop bit has ended
            sent_ = bitsLeft_ = 0;
            txDue_ = kNever;
            if (!(sr_ & kTxe)) load();
            else sr_ |= kTc;
            return;
        }
        m_.drive(tx_, true, shift_ & 1);
        shift_ >>= 1;
        ++sent_;
        txDue_ += bit();
    }

    void update() {
        // Channels of each port: send, receive.
        static constexpr int kDma[3][2] = {{4, 5}, {7, 6}, {2, 3}};
        if (busy_) return; // the DMA writes here from inside this function
        busy_ = true;
        if (m_.dma) {
            while ((cr3_ & 0x80) && (sr_ & kTxe) && sending() && m_.dma(kDma[number_ - 1][0])) {}
            while ((cr3_ & 0x40) && (sr_ & kRxne) && m_.dma(kDma[number_ - 1][1])) {}
        }
        busy_ = false;
        const std::uint32_t on = sr_ & cr1_ & (kTxe | kTc | kRxne | kIdle);
        const bool overrun = (sr_ & kOre) && (cr1_ & kRxne);
        m_.irq(36 + number_, on || overrun);
    }

    void plan() { due = std::min({txDue_, rxDue_, idleDue_}); }

    const int number_, bus_;
    int tx_;
    std::uint32_t sr_ = kTxe | kTc, brr_ = 0, cr1_ = 0, cr2_ = 0, cr3_ = 0, gtpr_ = 0;
    std::uint32_t received_ = 0, waiting_ = 0, arriving_ = 0, shift_ = 0;
    int bitsLeft_ = 0, sent_ = 0;
    bool srRead_ = false, busy_ = false;
    Cycle txDue_ = kNever, rxDue_ = kNever, idleDue_ = kNever;
};

class Spi final : public Peripheral {
public:
    Spi(Machine& m, int number) : Peripheral(m, number == 1 ? 0x40013000 : 0x40003800), number_(number), bus_(number == 1 ? 2 : 1) {
        enableRegister = number == 1 ? 0x18 : 0x1C;
        enableBit = number == 1 ? 12 : 14;
        const std::string name = "SPI" + std::to_string(number) + "_";
        sck_ = m.function(name + "SCK");
        mosi_ = m.function(name + "MOSI");
        miso_ = m.function(name + "MISO");
        nss_ = m.function(name + "NSS");
    }

    void reset() override {
        cr1_ = cr2_ = 0;
        sr_ = kTxe;
        crc_ = 7;
        waiting_ = received_ = 0;
        shifting_ = false;
        pins();
        update();
    }

    bool steady(std::uint32_t offset) const override { return offset != 0xC && !(offset == 8 && (sr_ & kOvr)); }

    std::uint32_t read(std::uint32_t offset) override {
        switch (offset) {
        case 0x00: return cr1_;
        case 0x04: return cr2_;
        case 0x08: {
            const std::uint32_t v = sr_ | (shifting_ || !(sr_ & kTxe) ? kBsy : 0);
            if (drRead_) sr_ &= ~kOvr;
            drRead_ = false;
            return v;
        }
        case 0x0C:
            sr_ &= ~kRxne;
            drRead_ = true;
            update();
            return received_;
        case 0x10: return crc_;
        default: return 0;
        }
    }

    void write(std::uint32_t offset, std::uint32_t v) override {
        switch (offset) {
        case 0x00:
            cr1_ = v & 0xFFFF;
            if (!(cr1_ & kSpe)) {
                shifting_ = false;
                due = kNever;
            }
            pins();
            if (listens()) load();
            break;
        case 0x04: cr2_ = v & 0xE7; pins(); break;
        case 0x0C:
            waiting_ = v & (cr1_ & 1u << 11 ? 0xFFFF : 0xFF);
            sr_ &= ~kTxe;
            if (!shifting_) load();
            break;
        case 0x10: crc_ = v & 0xFFFF; break;
        default: return;
        }
        update();
        m_.scheduleChanged();
    }

    void event() override {
        if (!shifting_) return;
        if (half() >= kSlow) {
            clockEdge();
            if (edge_ < 2 * bits_) {
                due = m_.now() + half();
                return;
            }
        }
        shifting_ = false;
        if (sr_ & kRxne) sr_ |= kOvr;
        else {
            received_ = in_;
            sr_ |= kRxne;
        }
        if (!(sr_ & kTxe) || listens()) load();
        update();
    }

    void dmaReady(int) override { update(); }

private:
    static constexpr std::uint32_t kRxne = 1, kTxe = 2, kOvr = 64, kBsy = 128, kSpe = 64;
    static constexpr Cycle kSlow = 8; // faster than this, the edges go out together

    bool listens() const { // only receives: the clock runs by itself
        return (cr1_ & kSpe) && (cr1_ & 4) && ((cr1_ & 1u << 10) || (cr1_ >> 14 & 3) == 2);
    }
    Cycle half() const { return Cycle(1u << (cr1_ >> 3 & 7)) * Cycle(m_.apbDivider(bus_)); }

    void pins() {
        const bool on = (cr1_ & kSpe) && (cr1_ & 4);
        m_.drive(sck_, on, cr1_ & 2);
        m_.drive(mosi_, on && !listens(), out_ >> (std::max(bits_, 1) - 1) & 1);
        m_.drive(nss_, on && (cr2_ & 4) && !(cr1_ & 1u << 9), false);
    }

    void load() {
        if (!(cr1_ & kSpe) || !(cr1_ & 4) || shifting_) return;
        shifting_ = true;
        bits_ = cr1_ & 1u << 11 ? 16 : 8;
        out_ = in_ = 0;
        for (int i = 0; i < bits_; ++i) // the first bit to go is the highest
            if (waiting_ >> (cr1_ & 0x80 ? bits_ - 1 - i : i) & 1) out_ |= 1u << i;
        sr_ |= kTxe;
        edge_ = 0;
        if (!(cr1_ & 1)) put(0);
        if (half() >= kSlow) {
            due = m_.now() + half();
            return;
        }
        while (edge_ < 2 * bits_) clockEdge();
        due = m_.now() + 2 * Cycle(bits_) * half();
    }

    void put(int index) {
        if (!listens()) m_.drive(mosi_, true, out_ >> (bits_ - 1 - index) & 1);
    }

    void clockEdge() {
        const bool first = !(edge_ & 1), late = cr1_ & 1, polarity = cr1_ & 2;
        const int index = edge_ / 2;
        if (late && first) put(index);
        m_.drive(sck_, true, first != polarity);
        if (first != late) { // sample
            const bool one = m_.pinLevel(m_.pinOf(miso_));
            if (one) in_ |= 1u << (cr1_ & 0x80 ? index : bits_ - 1 - index);
        }
        if (!late && !first && index + 1 < bits_) put(index + 1);
        ++edge_;
    }

    void update() {
        static constexpr int kDma[2][2] = {{3, 2}, {5, 4}}; // send, receive
        if (busy_) return;
        busy_ = true;
        if (m_.dma) {
            while ((cr2_ & 1) && (sr_ & kRxne) && m_.dma(kDma[number_ - 1][1])) {}
            while ((cr2_ & 2) && (sr_ & kTxe) && (cr1_ & kSpe) && m_.dma(kDma[number_ - 1][0])) {}
        }
        busy_ = false;
        m_.irq(34 + number_, ((cr2_ & 0x40) && (sr_ & kRxne)) || ((cr2_ & 0x80) && (sr_ & kTxe)) || ((cr2_ & 0x20) && (sr_ & kOvr)));
    }

    const int number_, bus_;
    int sck_, mosi_, miso_, nss_;
    std::uint32_t cr1_ = 0, cr2_ = 0, sr_ = kTxe, crc_ = 7, waiting_ = 0, received_ = 0, out_ = 0, in_ = 0;
    int bits_ = 8, edge_ = 0;
    bool shifting_ = false, drRead_ = false, busy_ = false;
};

} // namespace

void addSerial(Machine& m, Parts& to) {
    for (int n = 1; n <= 3; ++n)
        if (const std::string name = "USART" + std::to_string(n); m.chip().has(name)) to.emplace_back(name, std::make_unique<Usart>(m, n));
    for (int n = 1; n <= 2; ++n)
        if (const std::string name = "SPI" + std::to_string(n); m.chip().has(name)) to.emplace_back(name, std::make_unique<Spi>(m, n));
}

} // namespace simc::stm32

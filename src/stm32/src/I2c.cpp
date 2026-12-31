// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// I2C, as the master of the bus. The bytes go to the devices of the circuit
// through TwiBus, each at the time its nine bits take.
#include "simc/stm32/Machine.h"

namespace simc::stm32 {
namespace {

class I2c final : public Peripheral {
public:
    I2c(Machine& m, int number) : Peripheral(m, 0x40005400 + 0x400 * std::uint32_t(number - 1)), number_(number) {
        enableRegister = 0x1C;
        enableBit = 20 + number;
        const std::string name = "I2C" + std::to_string(number) + "_";
        sda_ = m.function(name + "SDA");
        scl_ = m.function(name + "SCL");
    }

    void reset() override {
        cr1_ = cr2_ = oar1_ = oar2_ = sr1_ = ccr_ = data_ = 0;
        trise_ = 2;
        master_ = sends_ = held_ = waiting_ = acknowledged_ = false;
        doing_ = Doing::Nothing;
        due = kNever;
        update();
    }

    // Reading SR1 and then SR2 clears ADDR: that is told apart below.
    bool steady(std::uint32_t offset) const override { return offset != 0x10; }

    std::uint32_t read(std::uint32_t offset) override {
        switch (offset) {
        case 0x00: return cr1_;
        case 0x04: return cr2_;
        case 0x08: return oar1_;
        case 0x0C: return oar2_;
        case 0x10: { // data
            const std::uint32_t v = data_;
            if (sr1_ & kRxne) {
                sr1_ &= ~(kRxne | kBtf);
                if (held_) { // a byte was waiting behind it
                    held_ = false;
                    data_ = shift_;
                    sr1_ |= kRxne;
                    if (acknowledged_) receive();
                }
                update();
            }
            return v;
        }
        case 0x14:
            if ((sr1_ & kAddr) && !seen_) {
                seen_ = true;
                m_.changed();
            }
            return sr1_;
        case 0x18: {
            const std::uint32_t v = (master_ ? 1u : 0) | (master_ || doing_ == Doing::Start ? 2u : 0) | (sends_ ? 4u : 0);
            if ((sr1_ & kAddr) && seen_) {
                sr1_ &= ~kAddr;
                m_.changed();
                if (sends_) sr1_ |= kTxe;
                else {
                    second_ = false;
                    receive();
                }
                update();
                m_.scheduleChanged();
            }
            return v;
        }
        case 0x1C: return ccr_;
        case 0x20: return trise_;
        default: return 0;
        }
    }

    void write(std::uint32_t offset, std::uint32_t v) override {
        switch (offset) {
        case 0x00:
            if (v & kSwrst) {
                reset();
                cr1_ = kSwrst;
                return m_.scheduleChanged();
            }
            cr1_ = v & 0xBFFB;
            if (!(cr1_ & kPe)) {
                if (master_ && m_.twi) m_.twi->stop(number_);
                master_ = sends_ = held_ = waiting_ = false;
                doing_ = Doing::Nothing;
                due = kNever;
                sr1_ = 0;
                cr1_ &= ~(kStart | kStop);
            }
            if (doing_ == Doing::Nothing) command();
            break;
        case 0x04: cr2_ = v & 0x1F3F; break;
        case 0x08: oar1_ = v & 0xFFFF; break;
        case 0x0C: oar2_ = v & 0xFF; break;
        case 0x10:
            if (sr1_ & kSb) { // the address
                sr1_ &= ~kSb;
                shift_ = v & 0xFF;
                doing_ = Doing::Address;
                due = m_.now() + 9 * period();
            } else if (master_ && sends_) {
                data_ = v & 0xFF;
                sr1_ &= ~(kTxe | kBtf);
                waiting_ = true;
                if (doing_ == Doing::Nothing) send();
            }
            break;
        case 0x14: sr1_ &= v | 0xFF; break; // the error flags, writing 0
        case 0x1C: ccr_ = v & 0xCFFF; break;
        case 0x20: trise_ = v & 0x3F; break;
        default: return;
        }
        update();
        m_.scheduleChanged();
    }

    void event() override {
        const Doing done = doing_;
        doing_ = Doing::Nothing;
        switch (done) {
        case Doing::Start:
            cr1_ &= ~kStart;
            master_ = true;
            sends_ = held_ = waiting_ = false;
            sr1_ &= ~(kTxe | kRxne | kBtf | kAddr);
            sr1_ |= kSb;
            break;
        case Doing::Address: {
            const bool reads = shift_ & 1;
            const PinRef sda = m_.pinOf(sda_), scl = m_.pinOf(scl_);
            if (m_.twi && sda && scl && m_.twi->start(number_, sda, scl, int(shift_ >> 1), reads)) {
                sr1_ |= kAddr;
                seen_ = false;
                sends_ = !reads;
            } else {
                sr1_ |= kAf;
            }
            break;
        }
        case Doing::Send:
            if (m_.twi) m_.twi->write(number_, std::uint8_t(shift_));
            if (waiting_) send();
            else sr1_ |= kBtf;
            break;
        case Doing::Receive: {
            shift_ = m_.twi ? m_.twi->read(number_) : 0xFF;
            // POS: the ACK bit speaks of the next byte, and this one is taken.
            acknowledged_ = (cr1_ & kPos) ? !second_ || (cr1_ & kAck) : bool(cr1_ & kAck);
            second_ = true;
            if ((cr2_ & kDmaen) && (cr2_ & kLast) && m_.dmaLeft) acknowledged_ = m_.dmaLeft(channel(false)) > 1;
            if (sr1_ & kRxne) {
                held_ = true;
                sr1_ |= kBtf;
            } else {
                data_ = shift_;
                sr1_ |= kRxne;
                if (acknowledged_ && !(cr1_ & (kStop | kStart))) receive();
            }
            break;
        }
        case Doing::Stop:
            cr1_ &= ~kStop;
            if (m_.twi) m_.twi->stop(number_);
            master_ = sends_ = false;
            sr1_ &= ~(kTxe | kBtf);
            break;
        case Doing::Nothing: break;
        }
        if (doing_ == Doing::Nothing) command();
        update();
    }

    void dmaReady(int) override { update(); }

private:
    static constexpr std::uint32_t kPe = 1, kStart = 1u << 8, kStop = 1u << 9, kAck = 1u << 10, kPos = 1u << 11, kSwrst = 1u << 15;
    static constexpr std::uint32_t kSb = 1, kAddr = 2, kBtf = 4, kRxne = 64, kTxe = 128, kAf = 1u << 10;
    static constexpr std::uint32_t kDmaen = 1u << 11, kLast = 1u << 12;
    enum class Doing { Nothing, Start, Address, Send, Receive, Stop };

    Cycle period() const { // of SCL
        const Cycle c = std::max(1u, ccr_ & 0xFFF);
        const Cycle parts = !(ccr_ & 1u << 15) ? 2 : ccr_ & 1u << 14 ? 25 : 3;
        return c * parts * Cycle(m_.apbDivider(1));
    }

    // A start or a stop that the program asked for, when the bus is free of bytes.
    void command() {
        if (!(cr1_ & kPe)) return;
        if ((cr1_ & kStop) && master_ && !(sr1_ & kSb)) {
            // The byte written before the stop still goes out.
            if (sends_ && waiting_) return;
            doing_ = Doing::Stop;
            due = m_.now() + period();
        } else if (cr1_ & kStart) {
            if (sends_ && waiting_) return;
            doing_ = Doing::Start;
            due = m_.now() + period();
        } else if ((cr1_ & kStop) && !master_) {
            cr1_ &= ~kStop;
        }
    }

    void send() {
        shift_ = data_;
        waiting_ = false;
        sr1_ |= kTxe;
        sr1_ &= ~kBtf;
        doing_ = Doing::Send;
        due = m_.now() + 9 * period();
    }

    void receive() {
        if (doing_ != Doing::Nothing) return;
        doing_ = Doing::Receive;
        due = m_.now() + 9 * period();
        m_.scheduleChanged();
    }

    int channel(bool send) const { return number_ == 1 ? (send ? 6 : 7) : (send ? 4 : 5); }

    void update() {
        if (busy_) return;
        busy_ = true;
        if (m_.dma && (cr2_ & kDmaen)) {
            while (master_ && sends_ && (sr1_ & kTxe) && !(sr1_ & kAddr) && m_.dma(channel(true))) {}
            while ((sr1_ & kRxne) && m_.dma(channel(false))) {}
        }
        busy_ = false;
        const bool buffer = (cr2_ & 1u << 10) && (sr1_ & (kTxe | kRxne));
        m_.irq(29 + 2 * number_, (cr2_ & 1u << 9) && ((sr1_ & (kSb | kAddr | kBtf)) || buffer));
        m_.irq(30 + 2 * number_, (cr2_ & 1u << 8) && (sr1_ & 0xDF00));
    }

    const int number_;
    int sda_, scl_;
    std::uint32_t cr1_ = 0, cr2_ = 0, oar1_ = 0, oar2_ = 0, sr1_ = 0, ccr_ = 0, trise_ = 2;
    std::uint32_t data_ = 0, shift_ = 0;
    bool master_ = false, sends_ = false;
    bool waiting_ = false;      // `data_` has a byte to send
    bool held_ = false;         // `shift_` has one that did not fit in `data_`
    bool acknowledged_ = false; // the device will send another
    bool second_ = false;       // not the first byte of this read
    bool seen_ = false;         // SR1 was read with ADDR in it
    bool busy_ = false;
    Doing doing_ = Doing::Nothing;
};

} // namespace

void addI2c(Machine& m, Parts& to) {
    for (int n = 1; n <= 2; ++n)
        if (const std::string name = "I2C" + std::to_string(n); m.chip().has(name)) to.emplace_back(name, std::make_unique<I2c>(m, n));
}

} // namespace simc::stm32

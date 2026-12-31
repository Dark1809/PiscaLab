// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// USART, SPI, TWI (I2C) and USI.
#include "simc/avr/Machine.h"

#include <algorithm>
#include <utility>

namespace simc::avr {
namespace {

// Bits of UCSRnA and UCSRnB, the same on every chip.
enum : std::uint8_t { TXC = 0x40, UDRE = 0x20, FE = 0x10, DOR = 0x08, UPE = 0x04, U2X = 0x02, MPCM = 0x01 };
enum : std::uint8_t { RXEN = 0x10, TXEN = 0x08, UCSZ2 = 0x04, RXB8 = 0x02, TXB8 = 0x01 };

class Usart final : public Peripheral {
public:
    Usart(Machine& m, int number, const std::string& n) : Peripheral(m), n_(number) {
        const ChipData& c = m.chip();
        a_ = c.reg("UCSR" + n + "A");
        b_ = c.reg("UCSR" + n + "B");
        c_ = c.reg("UCSR" + n + "C");
        low_ = c.reg("UBRR" + n + "L");
        high_ = c.reg("UBRR" + n + "H");
        data_ = c.reg("UDR" + n);
        const std::string u = "USART" + std::to_string(number);
        received_ = m.addIrq(u + "_RX", a_, 7, b_, 7, false, this);
        empty_ = m.addIrq(u + "_UDRE", a_, 5, b_, 5, false, this);
        sent_ = m.addIrq(u + "_TX", a_, 6, b_, 6, true, this);
        txd_ = m.pinOf("TXD" + std::to_string(number));
        rxd_ = m.pinOf("RXD" + std::to_string(number));
        for (int r : {a_, b_, c_, low_, high_, data_}) m.hook(r, this);
    }

    void reset() override {
        m_.data(a_) = UDRE;
        // UCSZ1:0 = 8 bits. It shares its address with UBRRH on the oldest chips.
        control_ = 0x06;
        if (c_ != high_) m_.data(c_) = control_;
        divisorHigh_ = 0;
        sending_ = false;
        fifo_.clear();
        nextBit_ = arrives_ = sample_ = kNever;
        lost_ = false;
    }

    std::uint8_t read(int a) override {
        if (a == data_) {
            if (fifo_.empty()) return 0;
            const std::uint8_t v = std::uint8_t(fifo_.front().value);
            fifo_.erase(fifo_.begin());
            front();
            if (fifo_.empty()) m_.clearFlag(received_);
            listen();
            return v;
        }
        if (a == a_ && arrives_ == kNever) listen(); // somebody polls
        if (a == high_ && a == c_) return divisorHigh_;
        return m_.data(a);
    }

    void write(int a, std::uint8_t v) override {
        if (a == data_) {
            if (!(m_.data(b_) & TXEN) || !(m_.data(a_) & UDRE)) return;
            hold_ = v;
            m_.data(a_) &= std::uint8_t(~UDRE);
            if (!sending_) nextFrame();
            return;
        }
        if (a == a_) { // TXC is cleared by writing 1
            std::uint8_t r = m_.data(a_);
            if (v & TXC) r &= std::uint8_t(~TXC);
            m_.data(a_) = std::uint8_t((r & ~(U2X | MPCM)) | (v & (U2X | MPCM)));
            return;
        }
        if (a == c_ && c_ == high_) {
            if (v & 0x80) control_ = v & 0x7F; // URSEL
            else divisorHigh_ = v & 0x0F;
            return;
        }
        m_.data(a) = a == b_ ? std::uint8_t((v & ~RXB8) | (m_.data(b_) & RXB8)) : v;
        if (a == c_) control_ = v;
        if (a == high_) divisorHigh_ = v & 0x0F;
        if (a == b_) {
            if (!(v & RXEN)) {
                if (!fifo_.empty()) m_.clearFlag(received_);
                fifo_.clear();
                front();
                sample_ = kNever;
                lost_ = false;
            }
            m_.overridePin(rxd_, v & RXEN, false, Machine::Force::Input);
            if (!sending_) m_.overridePin(txd_, v & TXEN, true, Machine::Force::Output);
            listen();
        }
    }

    void event() override {
        const Cycle now = m_.cycle();
        if (nextBit_ <= now) sendBit();
        if (sample_ <= now) sampleBit(m_.pinLevel(rxd_));
        if (arrives_ <= now) {
            arrives_ = kNever;
            std::uint8_t byte = 0;
            if (m_.nextSerial && m_.nextSerial(n_, byte)) take({byte, 0});
            listen();
        }
        due = std::min({nextBit_, arrives_, sample_});
    }

    // The wire goes down: the start bit of a frame that somebody sends.
    void pinsChanged(int port, std::uint8_t changed, std::uint8_t level) override {
        if (!rxd_ || port != rxd_.port || !(changed & rxd_.mask())) return;
        const bool high = level & rxd_.mask();
        const Cycle at = m_.inputAt();
        if (sample_ < at) { // a bit whose middle came before this edge
            sampleBit(!high);
            plan();
        }
        if (high) return;
        if (sample_ != kNever || !(m_.data(b_) & RXEN) || (control_ & 0x40)) return;
        if (fifo_.size() > 2) { // two in the buffer and one waiting: this one takes its place
            fifo_.pop_back();
            lost_ = true;
        }
        got_ = 0;
        gotBits_ = 0;
        sample_ = at + bitTime() / 2;
        plan();
    }

    void skip(Cycle cycles) override {
        for (Cycle* t : {&nextBit_, &arrives_, &sample_, &due})
            if (*t != kNever) *t += cycles;
    }

private:
    Cycle bitTime() const {
        const Cycle divisor = Cycle((divisorHigh_ << 8 | m_.data(low_)) + 1);
        if (control_ & 0x40) return divisor * 2; // synchronous
        return divisor * (m_.data(a_) & U2X ? 8 : 16);
    }
    int dataBits() const { return m_.data(b_) & UCSZ2 ? 9 : 5 + (control_ >> 1 & 3); }
    int parity() const { return control_ >> 4 & 3; } // 2: even, 3: odd
    int stopBits() const { return control_ & 0x08 ? 2 : 1; }
    void plan() {
        due = std::min({nextBit_, arrives_, sample_});
        m_.scheduleChanged();
    }

    // In the middle of a bit that comes by the wire.
    void sampleBit(bool high) {
        if (gotBits_ == 0 && high) { // too short for a start bit: noise
            sample_ = kNever;
            return;
        }
        got_ |= unsigned(high) << gotBits_++;
        const int n = dataBits(), stop = 1 + n + (parity() >= 2); // place of the first stop bit
        if (gotBits_ <= stop) {
            sample_ += bitTime();
            return;
        }
        sample_ = kNever;
        Frame f{got_ >> 1 & ((1u << n) - 1), 0};
        if (!high) f.errors |= FE;
        if (parity() >= 2) {
            unsigned odd = parity() == 3;
            for (unsigned v = got_ >> 1 & ((1u << (n + 1)) - 1); v; v >>= 1) odd ^= v & 1;
            if (odd) f.errors |= UPE;
        }
        // Several chips on one wire: only the frames with an address count.
        if ((m_.data(a_) & MPCM) && !(n == 9 ? f.value & 0x100 : unsigned(high))) return;
        take(f);
    }

    struct Frame {
        unsigned value = 0;
        std::uint8_t errors = 0; // bits of UCSRnA
    };
    void take(Frame f) {
        if (std::exchange(lost_, false)) f.errors |= DOR;
        fifo_.push_back(f);
        front();
        m_.raise(received_);
    }
    // What the registers tell about the byte that is read next.
    void front() {
        const Frame f = fifo_.empty() ? Frame{} : fifo_.front();
        m_.data(a_) = std::uint8_t((m_.data(a_) & ~(FE | DOR | UPE)) | f.errors);
        m_.data(b_) = std::uint8_t((m_.data(b_) & ~RXB8) | (f.value & 0x100 ? RXB8 : 0));
    }

    void nextFrame() {
        shift_ = hold_;
        sending_ = true;
        const int n = dataBits();
        unsigned value = hold_ & ((1u << std::min(n, 8)) - 1);
        if (n == 9 && (m_.data(b_) & TXB8)) value |= 0x100;
        // Start bit (0), data from the lowest bit, parity, stop bits (1).
        frame_ = value << 1;
        bits_ = 1 + n;
        if (parity() >= 2) {
            unsigned odd = 0;
            for (unsigned v = value; v; v >>= 1) odd ^= v & 1;
            frame_ |= (odd ^ (parity() == 3 ? 1u : 0u)) << bits_++;
        }
        for (int i = 0; i < stopBits(); ++i) frame_ |= 1u << bits_++;
        at_ = 0;
        nextBit_ = m_.cycle() + 1; // the buffer empties at once into the shifter
        m_.raise(empty_);
        plan();
    }

    void sendBit() {
        if (at_ < bits_) {
            m_.overridePin(txd_, true, frame_ >> at_ & 1, Machine::Force::Output);
            ++at_;
            nextBit_ += bitTime();
            return;
        }
        if (m_.onSerial) m_.onSerial(n_, shift_);
        sending_ = false;
        nextBit_ = kNever;
        if (!(m_.data(a_) & UDRE)) {
            nextFrame();
            nextBit_ = m_.cycle();
            sendBit();
        } else {
            m_.raise(sent_);
            if (!(m_.data(b_) & TXEN)) m_.overridePin(txd_, false);
        }
    }

    // The computer sends the next byte when there is room for it.
    void listen() {
        if (arrives_ != kNever || !(m_.data(b_) & RXEN) || fifo_.size() >= 2 || !m_.serialWaiting) return;
        if (!m_.serialWaiting(n_)) return;
        arrives_ = m_.cycle() + bitTime() * Cycle(1 + dataBits() + (parity() >= 2) + stopBits());
        plan();
    }

public:
    void poke() { listen(); }

private:
    int n_;
    int a_, b_, c_, low_, high_, data_;
    int received_, empty_, sent_;
    PinRef txd_, rxd_;
    std::uint8_t control_ = 0x06, divisorHigh_ = 0;
    std::uint8_t hold_ = 0, shift_ = 0;
    bool sending_ = false;
    unsigned frame_ = 0;
    int bits_ = 0, at_ = 0;
    Cycle nextBit_ = kNever, arrives_ = kNever;
    Cycle sample_ = kNever; // middle of the next bit that arrives
    unsigned got_ = 0;
    int gotBits_ = 0;
    bool lost_ = false; // a byte had no room
    std::vector<Frame> fifo_;
};

class Spi final : public Peripheral, public SpiSlave {
public:
    explicit Spi(Machine& m) : Peripheral(m) {
        const ChipData& c = m.chip();
        control_ = c.reg("SPCR");
        status_ = c.reg("SPSR");
        data_ = c.reg("SPDR");
        done_ = m.addIrq("SPI_STC", status_, 7, control_, 7, true, this);
        mosi_ = m.pinOf("MOSI");
        miso_ = m.pinOf("MISO");
        sck_ = m.pinOf("SCK");
        ss_ = m.pinOf("SS");
        direction_ = c.reg(std::string("DDR") + char('A' + miso_.port));
        for (int r : {control_, status_, data_}) m.hook(r, this);
        m.spiSlave = this;
    }
    void reset() override {
        left_ = 0;
        seen_ = false;
        clock_ = false;
        out_ = true;
        busy_ = false;
        shift_ = received_ = 0;
        reply_.reset();
    }
    std::uint8_t read(int a) override {
        if (a == status_) seen_ = m_.data(status_) & 0xC0;
        if (a == data_) {
            release();
            return received_;
        }
        return m_.data(a);
    }
    void write(int a, std::uint8_t v) override {
        if (a == status_) {
            m_.data(status_) = std::uint8_t((m_.data(status_) & 0xC0) | (v & 1));
            return;
        }
        if (a == control_) {
            m_.data(a) = v;
            if (!(v & 0x40)) left_ = 0, busy_ = false, due = kNever, m_.scheduleChanged();
            clock_ = v & 0x08; // idle level
            wire();
            return;
        }
        release();
        const std::uint8_t c = m_.data(control_);
        if (!(c & 0x40)) return;
        if (left_ || busy_) {
            m_.data(status_) |= 0x40; // WCOL: written too early
            return;
        }
        shift_ = onWire(v);
        if (!(c & 0x10)) { // a slave: it goes out when the master wants
            wire();
            return;
        }
        sent_ = shift_;
        in_ = 0;
        left_ = 16;
        reply_ = m_.spi ? m_.spi->begin({falling(), 2.0 * double(half()) / m_.frequency()}) : std::nullopt;
        // CPHA = 0: the first bit is out before the first edge.
        if (!(c & 0x04)) present();
        due = m_.cycle() + half();
        m_.scheduleChanged();
    }
    void event() override {
        const bool phase = m_.data(control_) & 0x04;
        const bool leading = left_ % 2 == 0;
        clock_ = !clock_;
        if (leading == phase) {
            if (left_ > 1) present(); // the last bit stays on the pin
        } else {
            const bool bit = reply_ ? *reply_ >> ((left_ - 1) / 2) & 1 : m_.pinLevel(miso_);
            in_ = std::uint8_t(in_ << 1 | (bit ? 1 : 0));
        }
        wire();
        if (--left_) {
            due += half();
            return;
        }
        due = kNever;
        received_ = onWire(in_);
        seen_ = false;
        m_.raise(done_);
        if (m_.spi) m_.spi->end(sent_);
    }
    // SS as an input at 0 takes the master out: another master wants the bus.
    void pinsChanged(int port, std::uint8_t changed, std::uint8_t level) override {
        if (!ss_ || port != ss_.port || !(changed & ss_.mask())) return;
        if ((m_.data(control_) & 0x50) == 0x40) wire(); // a slave lets MISO go
        if (level & ss_.mask()) return;
        if ((m_.data(control_) & 0x50) != 0x50 || (m_.port(port).out & ss_.mask())) return;
        m_.data(control_) &= std::uint8_t(~0x10);
        left_ = 0;
        due = kNever;
        m_.scheduleChanged();
        wire();
        m_.raise(done_);
    }

    // --- as a slave ---
    bool listens() const override { return (m_.data(control_) & 0x50) == 0x40; }
    std::optional<std::uint8_t> begin(const SpiFrame& f) override {
        // Each half of a bit has to last two cycles of this chip.
        busy_ = f.bitTime * m_.frequency() > 3.99;
        slipped_ = f.sampleFalling != falling();
        if (!(m_.data(direction_) & miso_.mask())) return std::nullopt; // MISO is not an output
        if (!busy_) return std::uint8_t(0xFF);
        return slip(shift_);
    }
    void end(std::uint8_t byte) override {
        if (!busy_) return;
        busy_ = false;
        shift_ = slip(byte); // goes back out unless the program writes another
        received_ = onWire(shift_);
        seen_ = false;
        wire();
        m_.raise(done_);
    }

private:
    // DORD: the lowest bit goes first.
    std::uint8_t onWire(std::uint8_t v) const {
        if (!(m_.data(control_) & 0x20)) return v;
        std::uint8_t r = 0;
        for (int i = 0; i < 8; ++i) r = std::uint8_t(r << 1 | (v >> i & 1));
        return r;
    }
    bool falling() const { return bool(m_.data(control_) & 0x08) != bool(m_.data(control_) & 0x04); }
    // Reading on the other edge, where the bits change, gets each one late.
    std::uint8_t slip(std::uint8_t v) const { return slipped_ ? std::uint8_t(v << 1 | 1) : v; }
    Cycle half() const {
        static constexpr int kDivide[] = {4, 16, 64, 128};
        const int d = kDivide[m_.data(control_) & 3];
        return Cycle(m_.data(status_) & 1 ? (d == 128 ? 64 : d / 2) : d) / 2;
    }
    void present() {
        out_ = shift_ & 0x80;
        shift_ = std::uint8_t(shift_ << 1);
        wire();
    }
    void wire() {
        const std::uint8_t mode = m_.data(control_) & 0x50;
        const bool master = mode == 0x50, slave = mode == 0x40;
        const auto force = slave ? Machine::Force::Input : Machine::Force::No;
        m_.overridePin(sck_, master || slave, master && clock_, force);
        m_.overridePin(mosi_, master || slave, master && out_, force);
        m_.overridePin(ss_, slave, false, Machine::Force::Input);
        // The slave drives MISO only while SS is at 0.
        const bool answers = slave && !m_.pinLevel(ss_);
        m_.overridePin(miso_, master || slave, answers && (shift_ & 0x80), answers ? Machine::Force::No : Machine::Force::Input);
    }
    void release() {
        if (!seen_) return;
        seen_ = false;
        m_.data(status_) &= 0x3F;
        m_.irqChanged();
    }
    int control_, status_, data_, done_, direction_;
    PinRef mosi_, miso_, sck_, ss_;
    std::uint8_t shift_ = 0, in_ = 0, received_ = 0, sent_ = 0; // all but received_ in the order of the wire
    std::optional<std::uint8_t> reply_; // of who is on MISO
    int left_ = 0; // clock edges still to come
    bool seen_ = false, clock_ = false, out_ = true;
    bool busy_ = false, slipped_ = false; // slave
};

// I2C hardware, as the master of the bus.
class Twi final : public Peripheral, public TwiSlave {
public:
    explicit Twi(Machine& m) : Peripheral(m) {
        const ChipData& c = m.chip();
        rate_ = c.reg("TWBR");
        status_ = c.reg("TWSR");
        data_ = c.reg("TWDR");
        control_ = c.reg("TWCR");
        address_ = c.reg("TWAR");
        mask_ = c.reg("TWAMR");
        irq_ = m.addIrq("TWI", control_, 7, control_, 0, false, this);
        for (int r : {status_, control_, data_}) m.hook(r, this);
        m.twiSlave = this;
    }
    void reset() override {
        m_.data(status_) = 0xF8;
        m_.data(data_) = 0xFF;
        if (address_ >= 0) m_.data(address_) = 0xFE;
        next_ = Next::Nothing;
        owns_ = holds_ = waiting_ = false;
        phase_ = Phase::Idle;
        slave_ = Slave::None;
    }
    void write(int a, std::uint8_t v) override {
        if (a == status_) {
            m_.data(a) = std::uint8_t((m_.data(a) & 0xF8) | (v & 3));
            return;
        }
        if (a == data_) {
            // Only between two steps; too early, TWWC tells (Wire looks at it).
            std::uint8_t& control = m_.data(control_);
            if (control & 0x80) {
                m_.data(a) = v;
                control &= std::uint8_t(~0x08);
            } else {
                control |= 0x08;
            }
            return;
        }
        const bool go = v & 0x80; // writing 1 to TWINT clears it and starts the next step
        std::uint8_t r = std::uint8_t((v & 0x75) | (m_.data(a) & (go ? 0x08 : 0x88)));
        if (!(v & 0x04)) { // TWEN off
            if (owns_ && m_.twi) m_.twi->stop();
            owns_ = holds_ = waiting_ = false;
            phase_ = Phase::Idle;
            slave_ = Slave::None;
            next_ = Next::Nothing;
            due = kNever;
            m_.scheduleChanged();
            m_.data(a) = r & 0x7F;
            return;
        }
        if (go) holds_ = false;
        // The stop asked before still waits for a slave that holds the clock.
        if (next_ == Next::Stop) {
            m_.data(a) = r | 0x10;
            return;
        }
        // A start that waits for another master, and is not wanted any more.
        if (next_ == Next::Start && !owns_ && !(v & 0x20)) {
            next_ = Next::Nothing;
            due = kNever;
            m_.scheduleChanged();
        }
        if (v & 0x10) { // STOP
            if (owns_ && m_.twi && m_.twi->waits(false)) {
                m_.data(a) = r;
                begin(Next::Stop, 1);
                return;
            }
            stop();
            r &= std::uint8_t(~0x10);
        }
        m_.data(a) = r;
        if (v & 0x20) {
            if (go || phase_ == Phase::Idle) begin(Next::Start, 2);
        } else if (go && owns_ && !(v & 0x10)) {
            if (phase_ == Phase::Address) begin(Next::Address, 9);
            else if (phase_ == Phase::Write) begin(Next::Write, 9);
            else if (phase_ == Phase::Read) begin(Next::Read, 9);
        }
    }
    void event() override {
        due = kNever;
        const Next what = next_;
        if (waiting_) { // the wires may be free now: the step begins
            begin(what, bits_);
            return;
        }
        next_ = Next::Nothing;
        const std::uint8_t data = m_.data(data_);
        switch (what) {
        case Next::Nothing: return;
        case Next::Start:
            if (!owns_ && m_.twi && m_.twi->waits(true)) { // another one was faster
                begin(what, bits_);
                return;
            }
            if (owns_ && m_.twi) m_.twi->startAgain();
            state(owns_ ? 0x10 : 0x08);
            owns_ = true;
            slave_ = Slave::None;
            phase_ = Phase::Address;
            break;
        case Next::Address: {
            const bool read = data & 1;
            const bool ack = m_.twi && m_.twi->start(data >> 1, read);
            state(read ? (ack ? 0x40 : 0x48) : (ack ? 0x18 : 0x20));
            phase_ = !read ? Phase::Write : ack ? Phase::Read : Phase::Finished;
            answered_ = ack;
            break;
        }
        case Next::Write: {
            const bool ack = answered_ && m_.twi && m_.twi->write(data);
            state(ack ? 0x28 : 0x30);
            break;
        }
        case Next::Read: {
            const bool more = m_.data(control_) & 0x40;
            m_.data(data_) = m_.twi ? m_.twi->read(more) : 0xFF;
            state(more ? 0x50 : 0x58);
            break;
        }
        case Next::Stop:
            stop();
            m_.data(control_) &= std::uint8_t(~0x10);
            if (m_.data(control_) & 0x20) begin(Next::Start, 2);
            return;
        }
        m_.raise(irq_);
    }

    // --- the slave: every answer waits for the program, with the clock held ---
    bool called(int address, bool read) override {
        const std::uint8_t c = m_.data(control_);
        if ((c & 0x44) != 0x44 || owns_ || address_ < 0) return false; // TWEN and TWEA
        const int own = m_.data(address_) >> 1, free = mask_ >= 0 ? m_.data(mask_) >> 1 : 0;
        general_ = address == 0 && !read && (m_.data(address_) & 1);
        if (!general_ && ((address ^ own) & ~free & 0x7F)) return false;
        slave_ = read ? Slave::Sends : Slave::Receives;
        m_.data(data_) = std::uint8_t(address << 1 | (read ? 1 : 0));
        hold(read ? 0xA8 : general_ ? 0x70 : 0x60);
        return true;
    }
    bool receive(std::uint8_t byte) override {
        if (slave_ != Slave::Receives) return false;
        const bool ack = m_.data(control_) & 0x40;
        m_.data(data_) = byte;
        if (!ack) slave_ = Slave::None;
        hold(general_ ? (ack ? 0x90 : 0x98) : (ack ? 0x80 : 0x88));
        return ack;
    }
    std::uint8_t send(bool acknowledged) override {
        if (slave_ != Slave::Sends) return 0xFF;
        const std::uint8_t byte = m_.data(data_);
        const bool last = !(m_.data(control_) & 0x40);
        if (last || !acknowledged) slave_ = Slave::None;
        hold(!acknowledged ? 0xC0 : last ? 0xC8 : 0xB8);
        return byte;
    }
    void stopped() override {
        const Slave was = std::exchange(slave_, Slave::None);
        if (was == Slave::Receives) hold(0xA0);
    }
    bool holds() const override { return holds_; }
    bool isMaster() const override { return owns_; }

private:
    enum class Next { Nothing, Start, Address, Write, Read, Stop };
    enum class Phase { Idle, Address, Write, Read, Finished };
    enum class Slave { None, Receives, Sends };
    void state(int code) { m_.data(status_) = std::uint8_t((m_.data(status_) & 3) | code); }
    void hold(int code) {
        state(code);
        holds_ = true;
        m_.raise(irq_);
    }
    void stop() {
        if (m_.twi && owns_) m_.twi->stop();
        owns_ = holds_ = false;
        phase_ = Phase::Idle;
        slave_ = Slave::None;
        state(0xF8);
    }
    void begin(Next n, int bits) {
        next_ = n;
        bits_ = bits;
        const Cycle period = 16 + 2 * Cycle(m_.data(rate_)) * (Cycle(1) << (2 * (m_.data(status_) & 3)));
        waiting_ = m_.twi && m_.twi->waits(n == Next::Start && !owns_);
        due = m_.cycle() + (waiting_ ? 16 : period * Cycle(bits));
        m_.scheduleChanged();
    }
    int rate_, status_, data_, control_, address_, mask_, irq_;
    Next next_ = Next::Nothing;
    int bits_ = 0;         // that the next step takes
    bool waiting_ = false; // it has not begun: somebody else uses the wires
    Phase phase_ = Phase::Idle;
    bool owns_ = false, answered_ = false;
    Slave slave_ = Slave::None;
    bool holds_ = false, general_ = false;
};

// Universal Serial Interface of the ATtiny: a shift register and a counter,
// moved by the program (the usual way to make I2C and SPI with it).
class Usi final : public Peripheral {
public:
    explicit Usi(Machine& m) : Peripheral(m) {
        const ChipData& c = m.chip();
        control_ = c.reg("USICR");
        status_ = c.reg("USISR");
        data_ = c.reg("USIDR");
        buffer_ = c.reg("USIBR");
        start_ = m.addIrq("USI_START", status_, 7, control_, 7, false, this);
        overflow_ = m.addIrq("USI_OVF", status_, 6, control_, 6, false, this);
        di_ = m.pinOf("DI");
        do_ = m.pinOf("DO");
        clock_ = m.pinOf("USCK");
        for (int r : {control_, status_, data_}) m.hook(r, this);
        m.markStrobe(status_);
    }
    void write(int a, std::uint8_t v) override {
        if (a == status_) {
            // The flags are cleared by writing 1; the counter is written.
            m_.data(a) = std::uint8_t((m_.data(a) & ~v & 0xE0) | (v & 0x0F));
        } else if (a == data_) {
            m_.data(a) = v;
        } else {
            m_.data(a) = std::uint8_t(v & 0xFC);
            const int source = v >> 2 & 3;
            if (source == 0 && (v & 2)) both(); // USICLK: software strobe
            if (source >= 2 && (v & 2) && (v & 1)) count(); // USITC also moves the counter
            if ((v & 1) && clock_) m_.writeData(m_.chip().reg(std::string("PIN") + char('A' + clock_.port)), clock_.mask());
        }
        wire();
    }
    void pinsChanged(int port, std::uint8_t changed, std::uint8_t level) override {
        const std::uint8_t c = m_.data(control_);
        const int mode = c >> 4 & 3;
        if (mode >= 2 && di_ && port == di_.port && (changed & di_.mask()) && !(level & di_.mask()) && m_.pinLevel(clock_)) {
            m_.raise(start_); // start condition: data falls with the clock at 1
        } else if (mode >= 2 && di_ && port == di_.port && (changed & level & di_.mask()) && m_.pinLevel(clock_)) {
            m_.data(status_) |= 0x20; // stop condition
        }
        if (!clock_ || port != clock_.port || !(changed & clock_.mask())) return;
        const int source = c >> 2 & 3;
        const bool high = level & clock_.mask();
        if (source < 2) return;
        // The register moves in one edge, the counter in both (unless USICLK
        // leaves the counting to USITC).
        if (high == (source == 2)) shift();
        if (!(c & 2)) count();
        wire();
    }

private:
    void shift() {
        m_.data(data_) = std::uint8_t(m_.data(data_) << 1 | (m_.pinLevel(di_) ? 1 : 0));
    }
    void count() {
        const std::uint8_t s = m_.data(status_);
        const std::uint8_t n = std::uint8_t((s + 1) & 0x0F);
        m_.data(status_) = std::uint8_t((s & 0xF0) | n);
        if (n == 0) {
            if (buffer_ >= 0) m_.data(buffer_) = m_.data(data_);
            m_.raise(overflow_);
        }
    }
    void both() {
        shift();
        count();
    }
    void wire() {
        const int mode = m_.data(control_) >> 4 & 3;
        const bool bit = m_.data(data_) & 0x80;
        m_.overridePin(do_, mode == 1, bit);
        // Two wires: the pin only pulls down, for a 0 in the register or in PORT.
        const bool port = di_ && (m_.data(m_.chip().reg(std::string("PORT") + char('A' + di_.port))) & di_.mask());
        m_.overridePin(di_, mode >= 2, bit && port);
    }
    int control_, status_, data_, buffer_, start_, overflow_;
    PinRef di_, do_, clock_;
};

} // namespace

std::vector<std::unique_ptr<Peripheral>> makeSerial(Machine& m) {
    std::vector<std::unique_ptr<Peripheral>> out;
    const ChipData& c = m.chip();
    std::vector<Usart*> usarts;
    for (int n = 0; n < 4; ++n) {
        const std::string x = std::to_string(n);
        const bool numbered = c.reg("UDR" + x) >= 0;
        if (!numbered && !(n == 0 && c.reg("UDR") >= 0)) continue;
        auto u = std::make_unique<Usart>(m, n, numbered ? x : "");
        usarts.push_back(u.get());
        out.push_back(std::move(u));
    }
    m.serialArrived = [usarts] {
        for (Usart* u : usarts) u->poke();
    };
    if (c.reg("SPDR") >= 0) out.push_back(std::make_unique<Spi>(m));
    if (c.reg("TWCR") >= 0) out.push_back(std::make_unique<Twi>(m));
    if (c.reg("USIDR") >= 0) out.push_back(std::make_unique<Usi>(m));
    return out;
}

} // namespace simc::avr

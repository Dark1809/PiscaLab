// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Analog to digital converter and analog comparator.
#include "simc/avr/Machine.h"

#include <algorithm>
#include <cmath>

namespace simc::avr {
namespace {

class Adc final : public Peripheral {
public:
    explicit Adc(Machine& m) : Peripheral(m) {
        const ChipData& c = m.chip();
        mux_ = c.reg("ADMUX");
        control_ = c.reg({"ADCSRA", "ADCSR"});
        extra_ = c.reg("ADCSRB");
        old_ = c.reg("SFIOR");
        low_ = c.reg("ADCL");
        high_ = c.reg("ADCH");
        irq_ = m.addIrq("ADC", control_, 4, control_, 3, true, this);
        for (int i = 0; i < 16; ++i) channel_[size_t(i)] = m.pinOf("ADC" + std::to_string(i));
        for (int r : {mux_, control_, extra_, low_, high_}) m.hook(r, this);
        m.onAdcSleep = [this] {
            if ((m_.data(control_) & 0xC0) == 0x80) start();
        };
        m.onRaise = [this](int irq) {
            if (irq == trigger_ && automatic() && due == kNever) start();
        };
    }
    void reset() override {
        warm_ = false;
        locked_ = false;
        trigger_ = -1;
    }
    std::uint8_t read(int a) override {
        // Reading ADCL keeps the result until ADCH is read.
        if (a == low_) locked_ = true;
        if (a == high_) locked_ = false;
        return m_.data(a);
    }
    void write(int a, std::uint8_t v) override {
        if (a == low_ || a == high_) return;
        if (a != control_) {
            m_.data(a) = v;
            if (a == extra_) chooseTrigger();
            return;
        }
        const std::uint8_t before = m_.data(a);
        std::uint8_t r = std::uint8_t((v & 0xAF) | (before & 0x50));
        if (v & 0x10) r &= std::uint8_t(~0x10); // ADIF: 1 clears
        m_.data(a) = r;
        if (!(v & 0x80)) { // off
            m_.data(a) &= std::uint8_t(~0x40);
            warm_ = false;
            due = kNever;
            m_.scheduleChanged();
        } else if ((v & 0x40) && !(before & 0x40)) {
            start();
        }
        chooseTrigger();
    }
    void event() override {
        due = kNever;
        if (!locked_) {
            const std::uint16_t v = std::uint16_t(m_.data(mux_) & 0x20 && leftAdjusts() ? result_ << 6 : result_);
            m_.data(low_) = std::uint8_t(v);
            m_.data(high_) = std::uint8_t(v >> 8);
        }
        m_.raise(irq_);
        if (automatic() && freeRunning()) {
            start();
        } else {
            m_.data(control_) &= std::uint8_t(~0x40);
            m_.scheduleChanged();
        }
    }

    // What the comparator sees when it uses the multiplexer (ACME).
    double selected() const {
        const PinRef p = channel_[size_t(m_.data(mux_) & 7)];
        return m_.voltage(p);
    }

private:
    using Kind = ChipData::Adc;
    Kind kind() const { return m_.chip().adc; }
    // ADLAR is bit 5 of ADMUX, but in the ATtiny84 it is in ADCSRB.
    bool leftAdjusts() const { return kind() != Kind::Tiny84; }
    bool automatic() const { return m_.data(control_) & 0x20; }
    int triggerSource() const {
        if (extra_ >= 0) return m_.data(extra_) & 7;
        if (old_ >= 0 && kind() != Kind::Mega8) return m_.data(old_) >> 5 & 7;
        return 0;
    }
    bool freeRunning() const { return triggerSource() == 0; }

    void chooseTrigger() {
        int irq = -1;
        if (automatic() && (m_.data(control_) & 0x80) && !freeRunning()) {
            const int s = triggerSource();
            const char* names[] = {"", "ANALOG_COMP", "INT0", "TIMER0_COMPA", "TIMER0_OVF", "TIMER1_COMPB", "TIMER1_OVF", "TIMER1_CAPT"};
            const char* tiny85[] = {"", "ANALOG_COMP", "INT0", "TIMER0_COMPA", "TIMER0_OVF", "TIMER0_COMPB", "PCINT0", ""};
            irq = m_.irqNumber(kind() == Kind::Tiny85 ? tiny85[s] : names[s]);
        }
        if (irq == trigger_) return;
        trigger_ = irq;
        if (m_.watchTimers) m_.watchTimers(irq >= 0);
    }

    void start() {
        m_.data(control_) |= 0x40;
        const int s = m_.data(control_) & 7;
        const Cycle divide = Cycle(1) << (s ? s : 1);
        result_ = convert();
        due = m_.cycle() + divide * Cycle(warm_ ? 13 : 25);
        warm_ = true;
        m_.scheduleChanged();
    }

    double reference() const {
        const std::uint8_t mux = m_.data(mux_);
        const int refs = mux >> 6;
        switch (kind()) {
        case Kind::Mega328: return refs == 0 ? m_.aref() : refs == 3 ? 1.1 : m_.vcc();
        case Kind::MegaDiff: return refs == 0 ? m_.aref() : refs == 1 ? m_.vcc() : refs == 2 ? 1.1 : 2.56;
        case Kind::Mega8:
        case Kind::MegaOld: return refs == 0 ? m_.aref() : refs == 3 ? 2.56 : m_.vcc();
        case Kind::Tiny85:
            if (refs == 0) return m_.vcc();
            if (refs == 1) return m_.voltage(Machine::parsePin("PB0"));
            return mux & 0x10 ? 2.56 : 1.1;
        case Kind::Tiny84:
            return refs == 0 ? m_.vcc() : refs == 1 ? m_.voltage(Machine::parsePin("PA0")) : 1.1;
        case Kind::None: break;
        }
        return m_.vcc();
    }

    // The internal temperature sensors at 25 °C (datasheets).
    static constexpr double kSensor = 0.314;

    std::uint16_t convert() const {
        const double ref = std::max(reference(), 0.1);
        const int mux = m_.data(mux_);
        const auto v = [&](int ch) { return ch < 16 ? m_.voltage(channel_[size_t(ch)]) : 0.0; };
        const auto plain = [&](double volts) {
            return std::uint16_t(std::clamp(std::floor(volts * 1024.0 / ref), 0.0, 1023.0));
        };
        const auto difference = [&](int plus, int minus, double gain, bool bipolar) {
            const double d = (v(plus) - v(minus)) * gain / ref;
            if (!bipolar) return std::uint16_t(std::clamp(std::floor(d * 1024.0), 0.0, 1023.0));
            return std::uint16_t(int(std::clamp(std::floor(d * 512.0), -512.0, 511.0)) & 0x3FF);
        };
        switch (kind()) {
        case Kind::Mega8:
        case Kind::Mega328: {
            const int ch = mux & 15;
            if (ch < 8) return plain(v(ch));
            if (ch == 8 && kind() == Kind::Mega328) return plain(kSensor);
            if (ch == 14) return plain(kind() == Kind::Mega8 ? 1.3 : 1.1);
            return 0;
        }
        case Kind::MegaOld:
        case Kind::MegaDiff: {
            const int ch = mux & 31;
            // MUX5 (ATmega2560): the same table, eight channels further.
            const int base = channel_[8] && (m_.data(extra_) & 0x08) ? 8 : 0;
            if (ch < 8) return plain(v(base + ch));
            if (ch < 16) {
                const int pair = ch & 4 ? 2 : 0;
                return difference(base + pair + (ch & 1), base + pair, ch & 2 ? 200 : 10, true);
            }
            if (ch < 24) return difference(base + ch - 16, base + 1, 1, true);
            if (ch < 30) return difference(base + ch - 24, base + 2, 1, true);
            return ch == 30 ? plain(kind() == Kind::MegaOld ? 1.22 : 1.1) : std::uint16_t(0);
        }
        case Kind::Tiny85: {
            const int ch = mux & 15;
            if (ch < 4) return plain(v(ch));
            if (ch == 12) return plain(1.1);
            if (ch == 13) return 0;
            if (ch == 15) return plain(kSensor);
            const int plus[] = {2, 2, 2, 2, 0, 0, 0, 0}, minus[] = {2, 2, 3, 3, 0, 0, 1, 1};
            const bool swap = m_.data(extra_) & 0x20, bipolar = m_.data(extra_) & 0x80;
            if (ch >= 12) return 0;
            const int p = plus[ch - 4], n = minus[ch - 4];
            return difference(swap ? n : p, swap ? p : n, ch & 1 ? 20 : 1, bipolar);
        }
        case Kind::Tiny84: {
            const int ch = mux & 63;
            if (ch < 8) return plain(v(ch));
            if (ch == 0x21) return plain(1.1);
            if (ch == 0x22) return plain(kSensor);
            return 0; // the differential pairs are not simulated
        }
        case Kind::None: break;
        }
        return 0;
    }

    int mux_, control_, extra_, old_, low_, high_, irq_;
    std::array<PinRef, 16> channel_{};
    std::uint16_t result_ = 0;
    bool warm_ = false, locked_ = false;
    int trigger_ = -1;
};

class Comparator final : public Peripheral {
public:
    Comparator(Machine& m, const Adc* adc) : Peripheral(m), adc_(adc) {
        const ChipData& c = m.chip();
        reg_ = c.reg("ACSR");
        extra_ = c.reg({"ADCSRB", "SFIOR"});
        multiplexer_ = c.reg("ADCSRB") >= 0 ? 0x40 : 0x08; // ACME
        control_ = c.reg({"ADCSRA", "ADCSR"});
        irq_ = m.addIrq("ANALOG_COMP", reg_, 4, reg_, 3, true, this);
        plus_ = m.pinOf("AIN0");
        minus_ = m.pinOf("AIN1");
        m.hook(reg_, this);
        m.voltagesChanged = [this] { compare(); };
    }
    std::uint8_t read(int a) override {
        compare();
        return m_.data(a);
    }
    void write(int a, std::uint8_t v) override {
        std::uint8_t flags = m_.data(a) & 0x30; // ACO and ACI
        if (v & 0x10) flags &= std::uint8_t(~0x10);
        m_.data(a) = std::uint8_t((v & 0xCF) | flags);
        used_ = used_ || v != 0x80;
        compare();
    }
    void reset() override { used_ = false; }

private:
    void compare() {
        const std::uint8_t r = m_.data(reg_);
        if (!used_ || (r & 0x80)) return; // nobody uses it
        const double plus = r & 0x40 ? 1.1 : m_.voltage(plus_);
        const bool fromMux = adc_ && extra_ >= 0 && (m_.data(extra_) & multiplexer_) && !(m_.data(control_) & 0x80);
        const bool out = plus > (fromMux ? adc_->selected() : m_.voltage(minus_));
        if (out == ((r & 0x20) != 0)) return;
        m_.data(reg_) = std::uint8_t(out ? r | 0x20 : r & ~0x20);
        const int mode = r & 3; // 0: any change, 2: falling, 3: rising
        if (mode == 0 || (mode == 2 && !out) || (mode == 3 && out)) m_.raise(irq_);
        if ((r & 0x04) && m_.captureFromComparator) m_.captureFromComparator();
    }
    const Adc* adc_;
    int reg_, extra_, control_, irq_;
    std::uint8_t multiplexer_;
    PinRef plus_, minus_;
    bool used_ = false;
};

} // namespace

std::vector<std::unique_ptr<Peripheral>> makeAnalog(Machine& m) {
    std::vector<std::unique_ptr<Peripheral>> out;
    const Adc* adc = nullptr;
    if (m.chip().adc != ChipData::Adc::None) {
        auto a = std::make_unique<Adc>(m);
        adc = a.get();
        out.push_back(std::move(a));
    }
    if (m.chip().reg("ACSR") >= 0) out.push_back(std::make_unique<Comparator>(m, adc));
    return out;
}

} // namespace simc::avr

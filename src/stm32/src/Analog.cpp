// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The analog to digital converters, ADC1 and ADC2.
#include "simc/stm32/Machine.h"

#include <cmath>

namespace simc::stm32 {
namespace {

class Adc final : public Peripheral {
public:
    Adc(Machine& m, int number) : Peripheral(m, number == 1 ? 0x40012400 : 0x40012800), number_(number) {
        enableRegister = 0x18;
        enableBit = 8 + number;
    }
    Adc* other = nullptr; // ADC1 knows ADC2: they can work together

    void reset() override {
        sr_ = cr1_ = cr2_ = dr_ = ltr_ = 0;
        htr_ = 0xFFF;
        smpr_ = {};
        sqr_ = {};
        offset_ = {};
        injected_ = {};
        jsqr_ = 0;
        now_ = Now::Nothing;
        waiting_ = false;
        index_ = jindex_ = 0;
        due = kNever;
        update();
    }

    bool steady(std::uint32_t offset) const override { return offset != 0x4C; }

    std::uint32_t read(std::uint32_t offset) override {
        switch (offset) {
        case 0x00: return sr_;
        case 0x04: return cr1_;
        case 0x08: return cr2_;
        case 0x0C: case 0x10: return smpr_[(offset - 0x0C) / 4];
        case 0x14: case 0x18: case 0x1C: case 0x20: return offset_[(offset - 0x14) / 4];
        case 0x24: return htr_;
        case 0x28: return ltr_;
        case 0x2C: case 0x30: case 0x34: return sqr_[(offset - 0x2C) / 4];
        case 0x38: return jsqr_;
        case 0x3C: case 0x40: case 0x44: case 0x48: return injected_[(offset - 0x3C) / 4];
        case 0x4C:
            sr_ &= ~kEoc;
            update();
            return dr_ | (other && (cr1_ >> 16 & 15) ? other->dr_ << 16 : 0);
        default: return 0;
        }
    }

    void write(std::uint32_t offset, std::uint32_t v) override {
        switch (offset) {
        case 0x00: sr_ &= v; break;
        case 0x04: cr1_ = v & 0xCFFFFF; break;
        case 0x08: {
            const bool was = cr2_ & kAdon;
            const bool same = ((cr2_ ^ v) & ~(kAdon | kCalibrate | kSwstart | kJswstart)) == 0;
            cr2_ = v & 0xFFF9FF & ~(kCalibrate | kSwstart | kJswstart); // the calibration ends at once
            m_.adcListens = (cr2_ >> 20 & 1 && (cr2_ >> 17 & 7) != 7) || (cr2_ >> 15 & 1 && (cr2_ >> 12 & 7) != 7) ||
                            (number_ == 2 && m_.adcListens);
            if (!(v & kAdon)) {
                now_ = Now::Nothing;
                waiting_ = false;
                due = kNever;
            } else if ((v & kSwstart) && (cr2_ >> 20 & 1) && (cr2_ >> 17 & 7) == 7) {
                startRegular();
            } else if (was && same && !(v & (kJswstart | kCalibrate))) {
                startRegular(); // ADON written again starts one
            }
            if (was && (v & kAdon) && (v & kJswstart) && (cr2_ >> 15 & 1) && (cr2_ >> 12 & 7) == 7) startInjected();
            break;
        }
        case 0x0C: case 0x10: smpr_[(offset - 0x0C) / 4] = v; break;
        case 0x14: case 0x18: case 0x1C: case 0x20: offset_[(offset - 0x14) / 4] = v & 0xFFF; break;
        case 0x24: htr_ = v & 0xFFF; break;
        case 0x28: ltr_ = v & 0xFFF; break;
        case 0x2C: case 0x30: case 0x34: sqr_[(offset - 0x2C) / 4] = v; index_ = 0; break;
        case 0x38: jsqr_ = v & 0x3FFFFF; break;
        default: return;
        }
        update();
        m_.scheduleChanged();
    }

    // `event` as in Machine::adcTrigger.
    void trigger(int event) {
        static constexpr int kRegular[7] = {11, 12, 13, 22, 30, 44, 1011};
        static constexpr int kInjected[7] = {10, 14, 20, 21, 34, 40, 1015};
        if (!(cr2_ & kAdon)) return;
        const std::uint32_t r = cr2_ >> 17 & 7, j = cr2_ >> 12 & 7;
        if ((cr2_ >> 20 & 1) && r < 7 && kRegular[r] == event) startRegular();
        if ((cr2_ >> 15 & 1) && j < 7 && kInjected[j] == event) startInjected();
        m_.scheduleChanged();
    }

    void event() override {
        if (now_ == Now::Regular) endRegular();
        else if (now_ == Now::Injected) endInjected();
        update();
    }

private:
    static constexpr std::uint32_t kAwd = 1, kEoc = 2, kJeoc = 4, kJstrt = 8, kStrt = 16;
    static constexpr std::uint32_t kAdon = 1, kCont = 2, kCalibrate = 12, kSwstart = 1u << 22, kJswstart = 1u << 21;
    enum class Now { Nothing, Regular, Injected };

    int regularChannel(int i) const { return int(sqr_[size_t(2 - i / 6)] >> (5 * (i % 6)) & 31); }
    int regularCount() const { return cr1_ >> 8 & 1 ? int(sqr_[0] >> 20 & 15) + 1 : 1; }
    int injectedCount() const { return cr1_ >> 8 & 1 ? int(jsqr_ >> 20 & 3) + 1 : 1; }
    int injectedChannel(int i) const { return int(jsqr_ >> (5 * (4 - int(jsqr_ >> 20 & 3) - 1 + i)) & 31); }

    Cycle duration(int channel) const {
        // Sampling, in half cycles of the converter, and 12.5 to convert.
        static constexpr int kHalves[8] = {3, 15, 27, 57, 83, 111, 143, 479};
        const std::uint32_t s = channel < 10 ? smpr_[1] >> (3 * channel) & 7 : smpr_[0] >> (3 * (channel - 10)) & 7;
        return Cycle(kHalves[s] + 25) * Cycle(m_.adcDivider()) / 2;
    }

    void begin(Now what, int channel) {
        now_ = what;
        channel_ = channel;
        due = m_.now() + duration(channel);
    }

    void startRegular() {
        if (!(cr2_ & kAdon)) return;
        sr_ |= kStrt;
        if (now_ == Now::Injected) {
            waiting_ = true;
            return;
        }
        if (now_ == Now::Regular) return;
        if (!(cr1_ >> 11 & 1)) index_ = 0; // DISCEN goes on from where it stopped
        begin(Now::Regular, regularChannel(index_));
        if (other && (cr1_ >> 16 & 15) == 6) other->startRegular();
    }

    void startInjected() {
        sr_ |= kJstrt;
        if (now_ == Now::Injected) return;
        waiting_ = now_ == Now::Regular; // it interrupts the others
        jindex_ = 0;
        begin(Now::Injected, injectedChannel(0));
    }

    std::uint32_t convert() const {
        const double top = m_.vdda();
        double volts = 0;
        if (channel_ < 16) {
            const PinRef pin = channel_ < 8 ? PinRef{0, channel_} : channel_ < 10 ? PinRef{1, channel_ - 8} : PinRef{2, channel_ - 10};
            volts = m_.voltage(pin);
        } else if (number_ == 1 && (cr2_ >> 23 & 1)) {
            volts = channel_ == 16 ? 1.43 : 1.20; // the sensor at 25 °C, and the internal reference
        }
        return top > 0 ? std::uint32_t(std::clamp(std::floor(volts / top * 4096.0), 0.0, 4095.0)) : 0;
    }

    void watch(std::uint32_t v, bool injected) {
        if (!(cr1_ >> (injected ? 22 : 23) & 1)) return;
        if ((cr1_ >> 9 & 1) && int(cr1_ & 31) != channel_) return;
        if (v > htr_ || v < ltr_) sr_ |= kAwd;
    }

    void endRegular() {
        const std::uint32_t v = convert();
        watch(v, false);
        dr_ = cr2_ >> 11 & 1 ? v << 4 : v;
        now_ = Now::Nothing;
        ++index_;
        const bool last = index_ >= regularCount();
        if (number_ == 1 && (cr2_ >> 8 & 1) && m_.dma) {
            sr_ |= last ? kEoc : 0;
            m_.dma(1); // it reads the register, which clears the flag
        } else if (last) {
            sr_ |= kEoc;
        }
        if (last) {
            index_ = 0;
            if ((cr1_ >> 10 & 1)) startInjected(); // JAUTO
            if (cr2_ & kCont) {
                if (now_ == Now::Injected) waiting_ = true;
                else begin(Now::Regular, regularChannel(0));
            }
        } else if (cr1_ >> 11 & 1) {
            if (++group_ > int(cr1_ >> 13 & 7)) group_ = 0; // stops until the next trigger
            else begin(Now::Regular, regularChannel(index_));
        } else {
            begin(Now::Regular, regularChannel(index_));
        }
    }

    void endInjected() {
        const std::uint32_t v = convert();
        watch(v, true);
        std::uint32_t r = (v - offset_[size_t(jindex_)]) & 0xFFFF; // may be negative
        if (cr2_ >> 11 & 1) r = r << 3 & 0xFFFF;
        injected_[size_t(jindex_)] = r;
        now_ = Now::Nothing;
        if (++jindex_ < injectedCount()) return begin(Now::Injected, injectedChannel(jindex_));
        sr_ |= kJeoc | kEoc;
        if (waiting_) {
            waiting_ = false;
            begin(Now::Regular, regularChannel(index_));
        }
    }

    void update() {
        const bool on = ((sr_ & kEoc) && (cr1_ & 1u << 5)) || ((sr_ & kAwd) && (cr1_ & 1u << 6)) || ((sr_ & kJeoc) && (cr1_ & 1u << 7));
        m_.irq(18, on, number_);
    }

    const int number_;
    std::uint32_t sr_ = 0, cr1_ = 0, cr2_ = 0, dr_ = 0, htr_ = 0xFFF, ltr_ = 0, jsqr_ = 0;
    std::array<std::uint32_t, 2> smpr_{};
    std::array<std::uint32_t, 3> sqr_{};
    std::array<std::uint32_t, 4> offset_{}, injected_{};
    Now now_ = Now::Nothing;
    int channel_ = 0, index_ = 0, jindex_ = 0, group_ = 0;
    bool waiting_ = false; // a regular conversion goes on after the injected ones
};

} // namespace

void addAnalog(Machine& m, Parts& to) {
    if (!m.chip().has("ADC1")) return;
    auto one = std::make_unique<Adc>(m, 1);
    std::unique_ptr<Adc> two = m.chip().has("ADC2") ? std::make_unique<Adc>(m, 2) : nullptr;
    one->other = two.get();
    m.adcTrigger = [a = one.get(), b = two.get()](int event) {
        a->trigger(event);
        if (b) b->trigger(event);
    };
    to.emplace_back("ADC1", std::move(one));
    if (two) to.emplace_back("ADC2", std::move(two));
}

} // namespace simc::stm32

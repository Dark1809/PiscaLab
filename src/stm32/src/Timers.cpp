// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The timers: TIM1 (three-phase outputs, dead time) and TIM2..TIM4. Nothing
// happens at each count: the timer works out when the next thing will happen
// and is only called then.
#include "simc/stm32/Machine.h"

namespace simc::stm32 {
namespace {

enum : std::uint32_t { kUif = 1, kCc1if = 2, kComif = 1u << 5, kTif = 1u << 6, kBif = 1u << 7 };

class Timer final : public Peripheral {
public:
    Timer(Machine& m, int number) : Peripheral(m, number == 1 ? 0x40012C00 : 0x40000000 + 0x400 * std::uint32_t(number - 2)),
                                    number_(number), advanced_(number == 1), bus_(number == 1 ? 2 : 1) {
        enableRegister = number == 1 ? 0x18 : 0x1C;
        enableBit = number == 1 ? 11 : number - 2;
        const std::string name = "TIM" + std::to_string(number) + "_";
        for (int i = 0; i < 4; ++i) {
            const std::string channel = name + "CH" + std::to_string(i + 1);
            out_[size_t(i)] = m.function(channel);
            if (advanced_ && i < 3) outN_[size_t(i)] = m.function(channel + "N");
        }
        etr_ = m.function(name + "ETR");
        if (advanced_) break_ = m.function(name + "BKIN");
        m.triggerListeners.push_back([this](int timer, bool high) { internalTrigger(timer, high); });
        // DMA channels: update, channels 1..4, trigger.
        static constexpr int kDma[4][6] = {{5, 2, 3, 6, 4, 4}, {2, 5, 7, 1, 7, 0}, {3, 6, 0, 2, 3, 6}, {7, 1, 4, 5, 0, 0}};
        std::copy_n(kDma[number - 1], 6, dma_.begin());
    }

    void reset() override {
        cr1_ = cr2_ = smcr_ = dier_ = sr_ = ccer_ = psc_ = rcr_ = bdtr_ = dcr_ = 0;
        ccmr_ = {};
        ccr_ = {};
        ccrNow_ = {};
        arr_ = arrNow_ = 0xFFFF;
        pscNow_ = 0;
        cnt_ = 0;
        repeat_ = 0;
        down_ = false;
        at_ = m_.now();
        ref_ = {};
        prescale_ = {};
        deadUntil_.fill(kNever);
        etrCount_ = 0;
        gate_ = false;
        burst_ = 0;
        outputs();
        requests();
    }

    bool steady(std::uint32_t offset) const override { return offset != 0x24 && offset != 0x10 && offset != 0x4C; }

    std::uint32_t read(std::uint32_t offset) override {
        switch (offset) {
        case 0x00: catchUp(); return cr1_ | (down_ ? 0x10 : 0);
        case 0x04: return cr2_;
        case 0x08: return smcr_;
        case 0x0C: return dier_;
        case 0x10: catchUp(); return sr_;
        case 0x18: case 0x1C: return ccmr_[(offset - 0x18) / 4];
        case 0x20: return ccer_;
        case 0x24: catchUp(); return cnt_;
        case 0x28: return psc_;
        case 0x2C: return arr_;
        case 0x30: return rcr_;
        case 0x34: case 0x38: case 0x3C: case 0x40: {
            const size_t i = (offset - 0x34) / 4;
            if (isInput(int(i)) && (sr_ >> (i + 1) & 1)) { // reading a capture clears its flag
                sr_ &= ~(kCc1if << i);
                requests();
                m_.changed();
            }
            return ccr_[i];
        }
        case 0x44: return bdtr_;
        case 0x48: return dcr_;
        case 0x4C: return read(((dcr_ & 31) + burst_++ % ((dcr_ >> 8 & 31) + 1)) * 4);
        default: return 0;
        }
    }

    void write(std::uint32_t offset, std::uint32_t v) override {
        if (offset == 0x4C) return write(((dcr_ & 31) + burst_++ % ((dcr_ >> 8 & 31) + 1)) * 4, v);
        v &= 0xFFFF;
        catchUp();
        switch (offset) {
        case 0x00: {
            const bool was = cr1_ & 1;
            if (!(v >> 5 & 3)) down_ = v >> 4 & 1;
            else if (!(cr1_ >> 5 & 3)) down_ = false;
            cr1_ = v & 0x3EF;
            if ((cr1_ & 1) && !was) start();
            else if (was && !(cr1_ & 1) && master() == 1) m_.trigger(number_, false);
            break;
        }
        case 0x04: cr2_ = v; break;
        case 0x08:
            smcr_ = v;
            gate_ = slave() == 5 && triggerLevel();
            at_ = m_.now();
            break;
        case 0x0C: dier_ = v; requests(); break;
        case 0x10: sr_ &= v; requests(); break; // writing 0 clears
        case 0x14: generate(v); break;
        case 0x18: case 0x1C: ccmr_[(offset - 0x18) / 4] = v; preload(); break;
        case 0x20: ccer_ = v; break;
        case 0x24: cnt_ = v; at_ = m_.now(); break;
        case 0x28: psc_ = v; break;
        case 0x2C: arr_ = v; if (!(cr1_ & 0x80)) arrNow_ = v; break;
        case 0x30: rcr_ = v & 0xFF; break;
        case 0x34: case 0x38: case 0x3C: case 0x40:
            if (!isInput(int(offset - 0x34) / 4)) ccr_[(offset - 0x34) / 4] = v;
            preload();
            break;
        case 0x44: bdtr_ = v; break;
        case 0x48: dcr_ = v & 0x1F1F; burst_ = 0; break;
        default: break;
        }
        for (int i = 0; i < 4; ++i) reference(i);
        outputs();
        plan();
        m_.scheduleChanged();
    }

    void event() override {
        catchUp();
        outputs();
        plan();
    }

    void beforeClock() override { catchUp(); }
    void afterClock() override { plan(); }
    void skip(Cycle cycles) override {
        at_ += cycles;
        for (auto& d : deadUntil_)
            if (d != kNever) d += cycles;
        Peripheral::skip(cycles);
    }

    void pinsChanged(int port, std::uint16_t changed, std::uint16_t) override {
        const auto moved = [&](int f) {
            const PinRef p = f < 0 ? PinRef{} : m_.pinOf(f);
            return p.port == port && (changed & p.mask());
        };
        bool any = false;
        for (int i = 0; i < 4; ++i) {
            if (!isInput(i) && (enable(i) & 1)) continue; // its own output
            if (!moved(out_[size_t(i)]) && !(i == 0 && (cr2_ & 0x80) && (moved(out_[1]) || moved(out_[2])))) continue;
            catchUp();
            inputEdge(i, inputLevel(i));
            any = true;
        }
        if (moved(etr_)) {
            catchUp();
            externalEdge(m_.pinLevel(m_.pinOf(etr_)));
            any = true;
        }
        if (advanced_ && moved(break_) && (bdtr_ & 1u << 12) && m_.pinLevel(m_.pinOf(break_)) == bool(bdtr_ & 1u << 13)) {
            bdtr_ &= ~(1u << 15); // the brake turns the outputs off
            sr_ |= kBif;
            any = true;
        }
        if (!any) return;
        requests();
        outputs();
        plan();
        m_.scheduleChanged();
    }

private:
    int slave() const { return int(smcr_ & 7); }
    int source() const { return int(smcr_ >> 4 & 7); }
    int master() const { return int(cr2_ >> 4 & 7); }
    int centre() const { return int(cr1_ >> 5 & 3); }
    std::uint32_t half(int i) const { return ccmr_[size_t(i / 2)] >> (8 * (i & 1)) & 0xFF; }
    bool isInput(int i) const { return half(i) & 3; }
    int mode(int i) const { return int(half(i) >> 4 & 7); }
    std::uint32_t enable(int i) const { return ccer_ >> (4 * i) & 15; } // E, P, NE, NP

    // Counts by itself, from the clock of the chip.
    bool running() const {
        if (!(cr1_ & 1) || arrNow_ == 0) return false;
        if (smcr_ & 1u << 14) return false; // external clock
        const int s = slave();
        if (s == 5) return gate_;
        return s == 0 || s == 4 || s == 6;
    }
    Cycle tick() const { return Cycle(m_.timerDivider(bus_)) * (pscNow_ + 1); }

    // Counts until the overflow (or the turn, in centre mode).
    std::uint32_t toEnd() const {
        if (centre()) return down_ ? std::max(1u, cnt_) : cnt_ < arrNow_ ? arrNow_ - cnt_ : 1;
        if (down_) return cnt_ + 1;
        return cnt_ <= arrNow_ ? arrNow_ - cnt_ + 1 : 0x10000 - cnt_;
    }
    std::uint32_t toCompare(int i) const { // 0: not before the end
        const std::uint32_t c = ccrNow_[size_t(i)];
        if (down_) return c < cnt_ ? cnt_ - c : 0;
        return c > cnt_ && c <= std::max(arrNow_, cnt_) ? c - cnt_ : 0;
    }

    // Brings the counter to the present.
    void catchUp() {
        if (catching_) return; // a pin of this timer moved while it caught up
        catching_ = true;
        const Cycle now = m_.now();
        while (running() && at_ + tick() <= now) {
            Cycle n = (now - at_) / tick();
            const Cycle lap = centre() ? 2 * Cycle(arrNow_) : Cycle(arrNow_) + 1;
            if (n > 4 * lap && due == kNever && !busy()) {
                // Nobody looked at it for long: whole laps change nothing else.
                at_ += (n / lap - 2) * lap * tick();
                continue;
            }
            std::uint32_t step = toEnd();
            for (int i = 0; i < 4; ++i)
                if (const std::uint32_t c = toCompare(i)) step = std::min(step, c);
            step = std::uint32_t(std::min<Cycle>(n, step));
            at_ += step * tick();
            advance(step);
        }
        if (!running()) at_ = now;
        catching_ = false;
    }

    void advance(std::uint32_t n) {
        const bool end = n == toEnd();
        const bool was = down_;
        bool update = false;
        if (!end) {
            cnt_ = down_ ? cnt_ - n : cnt_ + n;
        } else if (centre()) {
            cnt_ = down_ ? 0 : arrNow_;
            down_ = !down_;
            update = true;
        } else if (down_) {
            cnt_ = arr_;
            update = true;
        } else {
            update = cnt_ <= arrNow_;
            cnt_ = 0;
        }
        const std::uint32_t top = arrNow_;
        if (update) overflow();
        for (int i = 0; i < 4; ++i) {
            const std::uint32_t c = ccrNow_[size_t(i)];
            if (!isInput(i) && (cnt_ == c || (update && !was && c > top))) matched(i, was);
            reference(i);
        }
        if (update && !centre() && down_) cnt_ = arrNow_;
    }

    void matched(int i, bool down) {
        const int c = centre();
        if (c == 0 || c == 3 || (c == 1 && down) || (c == 2 && !down)) {
            sr_ |= kCc1if << i;
            if (dier_ >> (9 + i) & 1) dmaRequest(1 + i);
            requests();
            if (i == 0 && master() == 3) pulse();
        }
        if (m_.adcTrigger) m_.adcTrigger(10 * number_ + i + 1);
        switch (mode(i)) {
        case 1: setReference(i, true); break;
        case 2: setReference(i, false); break;
        case 3: setReference(i, !ref_[size_t(i)]); break;
        default: break;
        }
    }

    void reference(int i) {
        if (isInput(i)) return;
        const std::uint32_t c = ccrNow_[size_t(i)];
        const bool below = down_ ? cnt_ <= c : cnt_ < c;
        switch (mode(i)) {
        case 4: setReference(i, false); break;
        case 5: setReference(i, true); break;
        case 6: setReference(i, below); break;
        case 7: setReference(i, !below); break;
        default: break;
        }
    }

    void setReference(int i, bool high) {
        if (ref_[size_t(i)] == high) return;
        ref_[size_t(i)] = high;
        if (deadTime() && (enable(i) & 5) == 5 && i < 3) deadUntil_[size_t(i)] = m_.now() + deadTime();
        if (master() == 4 + i) m_.trigger(number_, high);
        // The pins move at the instant of the count.
        outputs();
    }

    Cycle deadTime() const {
        if (!advanced_) return 0;
        const std::uint32_t g = bdtr_ & 0xFF;
        const std::uint32_t steps = g < 0x80 ? g : g < 0xC0 ? (64 + (g & 63)) * 2 : g < 0xE0 ? (32 + (g & 31)) * 8 : (32 + (g & 31)) * 16;
        return Cycle(steps) * (1u << (cr1_ >> 8 & 3)) * Cycle(m_.timerDivider(bus_));
    }

    void outputs() {
        for (int i = 0; i < 4; ++i) {
            const size_t k = size_t(i);
            const std::uint32_t e = isInput(i) ? 0 : enable(i);
            const bool on = !advanced_ || (bdtr_ >> 15 & 1);
            const bool pair = advanced_ && i < 3;
            if (!on) { // idle levels, only if OSSI asks for them
                const bool hold = bdtr_ >> 10 & 1;
                m_.drive(out_[k], hold && (e & 1), cr2_ >> (8 + 2 * i) & 1);
                if (pair) m_.drive(outN_[k], hold && (e & 4), cr2_ >> (9 + 2 * i) & 1);
                continue;
            }
            const bool both = pair && (e & 5) == 5;
            const bool dead = both && deadUntil_[k] != kNever && m_.now() < deadUntil_[k];
            if (!dead) deadUntil_[k] = kNever;
            m_.drive(out_[k], e & 1, (ref_[k] && !dead) != bool(e & 2));
            if (pair) m_.drive(outN_[k], e & 4, ((both ? !ref_[k] : ref_[k]) && !dead) != bool(e & 8));
        }
    }

    // --- update event ---
    void overflow() {
        if (repeat_ > 0) {
            --repeat_;
            return;
        }
        if (cr1_ & 8) { // one pulse
            cr1_ &= ~1u;
            if (master() == 1) m_.trigger(number_, false);
        }
        update(true);
    }

    void update(bool flag) {
        repeat_ = advanced_ ? rcr_ : 0;
        if (cr1_ & 2) return; // UDIS
        pscNow_ = psc_;
        arrNow_ = arr_;
        ccrLoad(true);
        if (flag) {
            sr_ |= kUif;
            if (dier_ & 1u << 8) dmaRequest(0);
        }
        requests();
        if (master() == 2) pulse();
    }

    void ccrLoad(bool event) {
        for (int i = 0; i < 4; ++i)
            if (event || !(half(i) & 8)) ccrNow_[size_t(i)] = ccr_[size_t(i)];
    }
    void preload() { ccrLoad(false); }

    void generate(std::uint32_t v) {
        if (v & 1) {
            cnt_ = !centre() && down_ ? arr_ : 0;
            if (centre()) down_ = false;
            at_ = m_.now();
            if (master() == 0) pulse();
            update(!(cr1_ & 4));
        }
        for (int i = 0; i < 4; ++i) {
            if (!(v >> (i + 1) & 1)) continue;
            if (isInput(i)) capture(i);
            else sr_ |= kCc1if << i;
        }
        if (v & 1u << 6) sr_ |= kTif;
        if (advanced_ && (v & 1u << 7)) {
            bdtr_ &= ~(1u << 15);
            sr_ |= kBif;
        }
        if (advanced_ && (v & 1u << 5)) sr_ |= kComif;
        requests();
    }

    void start() {
        at_ = m_.now();
        if (master() == 1) m_.trigger(number_, true);
    }

    void pulse() {
        m_.trigger(number_, true);
        m_.trigger(number_, false);
    }

    void requests() {
        const std::uint32_t on = sr_ & dier_;
        if (advanced_) {
            m_.irq(24, on & kBif);
            m_.irq(25, on & kUif);
            m_.irq(26, on & (kTif | kComif));
            m_.irq(27, on & 0x1E);
        } else {
            m_.irq(26 + number_, on & 0x5F);
        }
    }

    void dmaRequest(int what) {
        const int channel = dma_[size_t(what)];
        if (!channel || !m_.dma) return;
        const bool burst = m_.dmaPeripheral(channel) == base + 0x4C;
        for (std::uint32_t i = burst ? (dcr_ >> 8 & 31) + 1 : 1; i-- > 0;) m_.dma(channel);
    }

    // --- inputs ---
    bool inputLevel(int i) const {
        const auto level = [&](int k) { return m_.pinLevel(m_.pinOf(out_[size_t(k)])); };
        return i == 0 && (cr2_ & 0x80) ? level(0) ^ level(1) ^ level(2) : level(i);
    }
    // The input after its polarity (CC1P, CC2P).
    bool filtered(int i) const { return inputLevel(i) != bool(enable(i) & 2); }

    void inputEdge(int i, bool high) {
        for (int c = (i & ~1); c < (i & ~1) + 2; ++c) {
            const std::uint32_t select = half(c) & 3;
            if (select != (c == i ? 1u : 2u) || !(enable(c) & 1)) continue;
            if (high != bool(enable(c) & 2)) capture(c);
        }
        if (slave() >= 1 && slave() <= 3 && i < 2) encoder(i, high);
        const int s = source();
        if (i == 0 && s == 4) triggerPulse();
        if ((i == 0 && s == 5) || (i == 1 && s == 6)) triggerEdge(high != bool(enable(i) & 2));
    }

    void capture(int c) {
        const std::uint32_t each = 1u << (half(c) >> 2 & 3);
        if (++prescale_[size_t(c)] < each) return;
        prescale_[size_t(c)] = 0;
        if (sr_ >> (c + 1) & 1) sr_ |= 1u << (9 + c); // the last one was not read
        ccr_[size_t(c)] = ccrNow_[size_t(c)] = cnt_;
        sr_ |= kCc1if << c;
        if (dier_ >> (9 + c) & 1) dmaRequest(1 + c);
        if (c == 0 && master() == 3) pulse();
        requests();
    }

    void encoder(int i, bool high) {
        if (!(cr1_ & 1)) return;
        const int s = slave();
        if ((s == 1 && i != 1) || (s == 2 && i != 0)) return;
        const bool rising = high != bool(enable(i) & 2), other = filtered(1 - i);
        const bool up = i == 0 ? rising != other : rising == other;
        down_ = !up;
        count();
    }

    void count() {
        if (!(cr1_ & 1)) return;
        // The prescaler also divides the external clock.
        if (++external_ <= pscNow_) return;
        external_ = 0;
        advance(1);
    }

    bool triggerLevel() const {
        switch (source()) {
        case 5: return filtered(0);
        case 6: return filtered(1);
        case 7: return m_.pinLevel(m_.pinOf(etr_)) != bool(smcr_ & 1u << 15);
        default: return internal_;
        }
    }

    void externalEdge(bool high) {
        const bool active = high != bool(smcr_ & 1u << 15);
        if (active && ++etrCount_ < (1u << (smcr_ >> 12 & 3))) return;
        if (active) etrCount_ = 0;
        if ((smcr_ & 1u << 14) && active) count();
        if (source() == 7) triggerEdge(active);
    }

    void internalTrigger(int timer, bool high) {
        // Which timer is each ITR: TIM1, TIM2, TIM3, TIM4.
        static constexpr int kFrom[4][4] = {{5, 2, 3, 4}, {1, 8, 3, 4}, {1, 2, 5, 4}, {1, 2, 3, 8}};
        if (source() > 3 || kFrom[number_ - 1][source()] != timer || slave() < 4) return;
        catchUp();
        internal_ = high;
        triggerEdge(high);
        outputs();
        plan();
        m_.scheduleChanged();
    }

    void triggerPulse() {
        triggerEdge(true);
        triggerEdge(false);
    }

    void triggerEdge(bool high) {
        const int s = slave();
        if (s < 4) return;
        if (s == 5) {
            catchUp();
            gate_ = high;
            at_ = m_.now();
            sr_ |= kTif;
            requests();
            return;
        }
        if (!high) return;
        sr_ |= kTif;
        if (dier_ & 1u << 14) dmaRequest(5);
        if (s == 4) {
            cnt_ = !centre() && down_ ? arr_ : 0;
            at_ = m_.now();
            update(!(cr1_ & 4));
            for (int i = 0; i < 4; ++i) reference(i);
        } else if (s == 6 && !(cr1_ & 1)) {
            cr1_ |= 1;
            start();
        } else if (s == 7) {
            count();
        }
        requests();
    }

    // --- when to be called next ---
    bool watched(int i) const { // does anything see channel i match?
        if (isInput(i)) return false;
        return (enable(i) & 5) || (dier_ >> (i + 1) & 1) || (dier_ >> (9 + i) & 1) || master() == 4 + i || (i == 0 && master() == 3) || m_.adcListens;
    }
    bool busy() const {
        if ((dier_ & 0x101) || (cr1_ & 8) || master() >= 2) return true;
        for (int i = 0; i < 4; ++i)
            if (watched(i)) return true;
        return false;
    }

    void plan() {
        due = kNever;
        for (Cycle d : deadUntil_) due = std::min(due, d);
        if (!running() || !busy()) return;
        std::uint32_t n = toEnd();
        for (int i = 0; i < 4; ++i)
            if (watched(i))
                if (const std::uint32_t c = toCompare(i)) n = std::min(n, c);
        due = std::min(due, at_ + n * tick());
    }

    const int number_;
    const bool advanced_;
    const int bus_;
    std::array<int, 4> out_{-1, -1, -1, -1};
    std::array<int, 3> outN_{-1, -1, -1};
    int etr_ = -1, break_ = -1;
    std::array<int, 6> dma_{};

    std::uint32_t cr1_ = 0, cr2_ = 0, smcr_ = 0, dier_ = 0, sr_ = 0, ccer_ = 0, psc_ = 0, arr_ = 0xFFFF, rcr_ = 0, bdtr_ = 0, dcr_ = 0;
    std::array<std::uint32_t, 2> ccmr_{};
    std::array<std::uint32_t, 4> ccr_{}, ccrNow_{}; // written, and in use
    std::uint32_t pscNow_ = 0, arrNow_ = 0xFFFF;
    std::uint32_t cnt_ = 0, repeat_ = 0, external_ = 0, etrCount_ = 0, burst_ = 0;
    bool down_ = false;
    Cycle at_ = 0; // when the counter took its value
    std::array<bool, 4> ref_{};
    std::array<std::uint32_t, 4> prescale_{};
    std::array<Cycle, 4> deadUntil_{kNever, kNever, kNever, kNever};
    bool gate_ = false, internal_ = false, catching_ = false;
};

} // namespace

void addTimers(Machine& m, Parts& to) {
    for (int n = 1; n <= 4; ++n) {
        const std::string name = "TIM" + std::to_string(n);
        if (m.chip().has(name)) to.emplace_back(name, std::make_unique<Timer>(m, n));
    }
}

} // namespace simc::stm32

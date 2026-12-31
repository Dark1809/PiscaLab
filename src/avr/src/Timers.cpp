// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Timer/counters: 8 bits (old and new), 16 bits and the Timer1 of the ATtiny85.
//
// The counter is not moved at every cycle. It is brought up to date when
// somebody looks at it, and an event is set for the next instant at which
// something visible happens (an interrupt, a pin).
#include "simc/avr/Machine.h"

#include <algorithm>
#include <numeric>

namespace simc::avr {
namespace {

class Timer final : public Peripheral {
public:
    enum class Kind { Old, New8, Wide, Tiny85 }; // Old: one TCCRn (ATmega8/16/32)

    Timer(Machine& m, int number, Kind kind) : Peripheral(m), n_(number), kind_(kind) {
        const ChipData& c = m.chip();
        const std::string n = std::to_string(number);
        max_ = kind == Kind::Wide ? 0xFFFF : 0xFF;
        if (kind == Kind::Old || kind == Kind::Tiny85) {
            a_ = b_ = c.reg("TCCR" + n);
            if (kind == Kind::Old) force_ = a_;
        } else {
            a_ = c.reg("TCCR" + n + "A");
            b_ = c.reg("TCCR" + n + "B");
            force_ = kind == Kind::Wide ? c.reg("TCCR" + n + "C") : b_;
            if (force_ < 0) force_ = a_; // FOC1A and FOC1B of the oldest chips
        }
        count_ = c.reg("TCNT" + n);
        capture_ = kind == Kind::Wide ? c.reg("ICR" + n) : -1;
        assr_ = number == 2 ? c.reg("ASSR") : -1;
        gtccr_ = c.reg({"GTCCR", "SFIOR"});
        top1C_ = kind == Kind::Tiny85 ? c.reg("OCR1C") : -1;
        const int flags = c.reg({("TIFR" + n).c_str(), "TIFR"}), enables = c.reg({("TIMSK" + n).c_str(), "TIMSK"});
        const std::string t = "TIMER" + n;
        overflow_ = m.addIrq(t + "_OVF", flags, c.bit("TOV" + n), enables, c.bit("TOIE" + n), true, this);
        if (capture_ >= 0)
            captured_ = m.addIrq(t + "_CAPT", flags, c.bit("ICF" + n), enables,
                                 c.bit({("ICIE" + n).c_str(), ("TICIE" + n).c_str()}), true, this);
        for (int i = 0; i < 3; ++i) {
            const std::string x(1, char('A' + i));
            Channel ch;
            ch.reg = c.reg("OCR" + n + x);
            std::string bit = n + x;
            if (ch.reg < 0 && i == 0) {
                ch.reg = c.reg("OCR" + n);
                bit = n;
            }
            if (ch.reg < 0 || ch.reg == top1C_) continue;
            ch.index = i;
            ch.irq = m.addIrq(t + "_COMP" + x, flags, c.bit("OCF" + bit), enables, c.bit("OCIE" + bit), true, this);
            ch.pin = m.pinOf("OC" + n + x);
            ch.inverse = m.pinOf("NOC" + n + x);
            channels_.push_back(ch);
        }
        clockPin_ = m.pinOf("T" + n);
        capturePin_ = m.pinOf("ICP" + n);
        for (int r : {a_, b_, force_, count_, capture_, assr_, top1C_}) m.hook(r, this);
        for (const auto& ch : channels_) m.hook(ch.reg, this);
        if (kind == Kind::Wide) {
            m.hook(count_ + 1, this);
            m.hook(capture_ + 1, this);
            for (const auto& ch : channels_) m.hook(ch.reg + 1, this);
        }
    }

    void reset() override {
        value_ = 0;
        down_ = false;
        last_ = origin_ = m_.cycle();
        blocked_ = -1;
        temp_ = 0;
        for (auto& ch : channels_) {
            ch.active = ch.buffer = 0;
            ch.high = false;
        }
        if (top1C_ >= 0) m_.data(top1C_) = 0xFF;
        configure();
    }

    std::uint8_t read(int a) override {
        if (a == count_) {
            sync();
            if (kind_ == Kind::Wide) temp_ = std::uint8_t(value_ >> 8);
            return std::uint8_t(value_);
        }
        if (kind_ == Kind::Wide) {
            if (a == count_ + 1) return temp_;
            if (a == capture_) {
                temp_ = m_.data(capture_ + 1);
                return m_.data(capture_);
            }
            if (a == capture_ + 1) return temp_;
        }
        return m_.data(a);
    }

    void write(int a, std::uint8_t v) override {
        sync();
        if (kind_ == Kind::Wide && writeWide(a, v)) {
            plan();
            return;
        }
        if (a == count_) {
            value_ = v;
            blocked_ = v; // no compare match in the next clock
        } else if (Channel* ch = channelAt(a)) {
            m_.data(a) = v;
            setCompare(*ch, v);
        } else {
            m_.data(a) = v;
            if (a == a_ || a == b_ || a == assr_) configure();
            if (a == force_) forceCompare(v);
        }
        plan();
    }

    void event() override {
        sync();
        plan();
    }

    void skip(Cycle cycles) override {
        last_ += cycles;
        origin_ += cycles;
        if (due != kNever) due += cycles;
    }
    bool runsInDeepSleep() const override { return crystal_; }
    // A clock of its own (32 kHz crystal, PLL) goes on as it was.
    void clockChanged(double) override {
        if (!ownClock_) return;
        sync(); // still with the old numbers
        configure();
        origin_ = last_;
        plan();
    }

    void pinsChanged(int port, std::uint8_t changed, std::uint8_t level) override {
        if (clockEdge_ && clockPin_ && clockPin_.port == port && (changed & clockPin_.mask()) &&
            ((level & clockPin_.mask()) != 0) == (clockEdge_ > 0)) {
            advance(1);
        }
        if (capture_ >= 0 && capturePin_ && capturePin_.port == port && (changed & capturePin_.mask()) &&
            ((level & capturePin_.mask()) != 0) == ((m_.data(b_) & 0x40) != 0)) {
            sync();
            capture();
            plan();
        }
    }

    // Also from the analog comparator.
    void capture() {
        if (capture_ < 0 || topFromCapture()) return;
        m_.data(capture_) = std::uint8_t(value_);
        m_.data(capture_ + 1) = std::uint8_t(value_ >> 8);
        m_.raise(captured_);
    }
    int number() const { return n_; }
    bool ownPrescaler() const { return n_ == 2 || kind_ == Kind::Tiny85; }

    // Reset of the prescaler, and TSM, which holds it there.
    void restartPrescaler(bool hold) {
        sync();
        held_ = hold;
        last_ = origin_ = m_.cycle();
        plan();
    }

private:
    enum class Mode { Normal, Ctc, Fast, Phase, PhaseFrequency };
    enum class Top { Max, Fixed, CompareA, Capture, Compare1C };

    struct Channel {
        int reg = -1, index = 0, irq = -1;
        PinRef pin, inverse;
        std::uint32_t active = 0, buffer = 0; // OCRnx in use, and as last written
        int com = 0;
        bool pwm = false;  // the pin follows the PWM rules
        bool wired = false; // the pin belongs to the timer
        bool high = false;
    };

    Channel* channelAt(int a) {
        for (auto& ch : channels_)
            if (ch.reg == a) return &ch;
        return nullptr;
    }

    bool writeWide(int a, std::uint8_t v) {
        const std::uint32_t value = std::uint32_t(temp_ << 8 | v);
        // The high byte waits in TEMP for the low one.
        if (a == count_ + 1 || a == capture_ + 1) {
            temp_ = v;
            return true;
        }
        for (const auto& ch : channels_)
            if (a == ch.reg + 1) {
                temp_ = v;
                return true;
            }
        if (a == count_) {
            value_ = value;
            blocked_ = int(value);
            return true;
        }
        if (a == capture_) {
            // The datasheet only allows it when ICRn is already the top, but
            // so many programs write it just before that we take it.
            m_.data(a) = v;
            m_.data(a + 1) = temp_;
            return true;
        }
        if (Channel* ch = channelAt(a)) {
            m_.data(a) = v;
            m_.data(a + 1) = temp_;
            setCompare(*ch, value);
            return true;
        }
        return false;
    }

    void setCompare(Channel& ch, std::uint32_t v) {
        ch.buffer = v;
        if (mode_ == Mode::Normal || mode_ == Mode::Ctc) ch.active = v;
        leaveZero();
    }

    bool topFromCapture() const { return topKind_ == Top::Capture; }

    std::uint32_t top() const {
        switch (topKind_) {
        case Top::Max: return max_;
        case Top::Fixed: return fixedTop_;
        case Top::CompareA: return channels_.front().active;
        case Top::Capture: return std::uint32_t(m_.data(capture_) | m_.data(capture_ + 1) << 8);
        case Top::Compare1C: return m_.data(top1C_);
        }
        return max_;
    }

    void configure() {
        const std::uint8_t a = m_.data(a_), b = m_.data(b_);
        mode_ = Mode::Normal;
        topKind_ = Top::Max;
        bool toggleA = false; // "toggle OCnA" exists in this PWM mode
        const auto set = [&](Mode m, Top t, std::uint32_t fixed = 0) {
            mode_ = m;
            topKind_ = t;
            fixedTop_ = fixed;
        };
        if (kind_ == Kind::Old) {
            const int wgm = channels_.empty() ? 0 : (a >> 6 & 1) | (a >> 2 & 2);
            if (wgm == 1) set(Mode::Phase, Top::Max);
            if (wgm == 2) set(Mode::Ctc, Top::CompareA);
            if (wgm == 3) set(Mode::Fast, Top::Max);
        } else if (kind_ == Kind::New8) {
            switch ((a & 3) | (b >> 1 & 4)) {
            case 1: set(Mode::Phase, Top::Max); break;
            case 2: set(Mode::Ctc, Top::CompareA); break;
            case 3: set(Mode::Fast, Top::Max); break;
            case 5: set(Mode::Phase, Top::CompareA); toggleA = true; break;
            case 7: set(Mode::Fast, Top::CompareA); toggleA = true; break;
            default: break;
            }
        } else if (kind_ == Kind::Wide) {
            const int wgm = (a & 3) | (b >> 1 & 12);
            switch (wgm) {
            case 1: set(Mode::Phase, Top::Fixed, 0xFF); break;
            case 2: set(Mode::Phase, Top::Fixed, 0x1FF); break;
            case 3: set(Mode::Phase, Top::Fixed, 0x3FF); break;
            case 4: set(Mode::Ctc, Top::CompareA); break;
            case 5: set(Mode::Fast, Top::Fixed, 0xFF); break;
            case 6: set(Mode::Fast, Top::Fixed, 0x1FF); break;
            case 7: set(Mode::Fast, Top::Fixed, 0x3FF); break;
            case 8: set(Mode::PhaseFrequency, Top::Capture); break;
            case 9: set(Mode::PhaseFrequency, Top::CompareA); break;
            case 10: set(Mode::Phase, Top::Capture); break;
            case 11: set(Mode::Phase, Top::CompareA); break;
            case 12: set(Mode::Ctc, Top::Capture); break;
            case 14: set(Mode::Fast, Top::Capture); break;
            case 15: set(Mode::Fast, Top::CompareA); break;
            default: break;
            }
            toggleA = wgm == 9 || wgm == 11 || wgm == 14 || wgm == 15;
        } else {
            const bool pwmA = a & 0x40, pwmB = m_.data(gtccr_) & 0x40;
            if (pwmA || pwmB) set(Mode::Fast, Top::Compare1C);
            else if (a & 0x80) set(Mode::Ctc, Top::Compare1C);
        }

        const bool pwmMode = mode_ != Mode::Normal && mode_ != Mode::Ctc;
        if (!pwmMode || mode_ == Mode::Fast) down_ = false;
        for (auto& ch : channels_) {
            ch.pwm = pwmMode;
            if (kind_ == Kind::Old) ch.com = a >> 4 & 3;
            else if (kind_ == Kind::Tiny85) {
                ch.com = ch.index == 0 ? a >> 4 & 3 : m_.data(gtccr_) >> 4 & 3;
                ch.pwm = ch.index == 0 ? a & 0x40 : m_.data(gtccr_) & 0x40;
            } else ch.com = a >> (6 - 2 * ch.index) & 3;
            if (!ch.pwm && !pwmMode) ch.active = ch.buffer;
            bool wired = ch.com != 0;
            if (ch.pwm && ch.com == 1 && kind_ != Kind::Tiny85) wired = toggleA && ch.index == 0;
            if (wired != ch.wired || wired) {
                ch.wired = wired;
                drive(ch);
            }
        }

        leaveZero();

        // Clock.
        static constexpr int kUsual[] = {0, 1, 8, 64, 256, 1024, 0, 0};
        static constexpr int kTimer2[] = {0, 1, 8, 32, 64, 128, 256, 1024};
        Cycle multiply = 1, divide = 0;
        clockEdge_ = 0;
        ownClock_ = false;
        crystal_ = assr_ >= 0 && (m_.data(assr_) & (m_.chip().classicIo ? 0x08 : 0x20));
        if (kind_ == Kind::Tiny85) {
            const int cs = b & 15;
            divide = cs ? Cycle(1) << (cs - 1) : 0;
            // The 64 MHz of the PLL, whatever the clock of the chip.
            if (const int pll = m_.chip().reg("PLLCSR"); pll >= 0 && (m_.data(pll) & 0x06) == 0x06) {
                ownClock_ = true;
                multiply = 64000000;
                divide *= Cycle(m_.frequency() + 0.5);
            }
        } else if (n_ == 2) {
            divide = Cycle(kTimer2[b & 7]);
            if (crystal_) {
                ownClock_ = true;
                multiply = 32768;
                divide *= Cycle(m_.frequency() + 0.5);
            }
        } else {
            divide = Cycle(kUsual[b & 7]);
            if ((b & 7) >= 6) clockEdge_ = (b & 7) == 7 ? 1 : -1;
        }
        const Cycle common = std::gcd(multiply, divide);
        multiply_ = multiply / common;
        divide_ = divide / common;
        last_ = m_.cycle();
    }

    Cycle ticksUntil(Cycle when) const { return (when - origin_) * multiply_ / divide_; }

    void sync() {
        const Cycle now = m_.cycle();
        if (!divide_ || held_ || now <= last_) return;
        const Cycle ticks = ticksUntil(now) - ticksUntil(last_);
        last_ = now;
        if (ticks) advance(ticks);
    }

    // Up to the top and back down.
    bool slopes() const { return mode_ == Mode::Phase || mode_ == Mode::PhaseFrequency; }
    // Between 0 and 0 there is no "at the top" to load the new values.
    void leaveZero() {
        if (slopes() && top() == 0) loadBuffers();
    }

    // The next value at which something happens, going the way it goes.
    std::uint32_t nextStop() const {
        const std::uint32_t t = top();
        if (!down_) {
            std::uint32_t stop = value_ <= t ? t : slopes() ? value_ : max_;
            for (const auto& ch : channels_)
                if (ch.active >= value_) stop = std::min(stop, ch.active);
            return stop;
        }
        std::uint32_t stop = 1;
        for (const auto& ch : channels_)
            if (ch.active <= value_) stop = std::max(stop, ch.active);
        return std::min(stop, value_);
    }

    void advance(Cycle ticks) {
        const std::uint32_t t = top();
        const Cycle period = slopes() ? 2 * Cycle(t) : Cycle(t) + 1;
        if (period == 0) return; // stands still at 0
        // Nobody looked for a long time: whole periods change nothing more.
        if (ticks > 8 * period && value_ <= t) ticks -= (ticks / period - 4) * period;
        while (ticks) {
            const std::uint32_t stop = nextStop();
            const Cycle distance = down_ ? value_ - stop : stop - value_;
            if (ticks <= distance) {
                value_ = std::uint32_t(down_ ? value_ - ticks : value_ + ticks);
                blocked_ = -1;
                return;
            }
            if (distance) blocked_ = -1;
            ticks -= distance + 1;
            value_ = stop;
            tick();
            blocked_ = -1;
        }
    }

    // One clock of the timer, leaving `value_`.
    void tick() {
        const std::uint32_t v = value_, t = top();
        const bool match = blocked_ != int(v);
        switch (mode_) {
        case Mode::Normal:
        case Mode::Ctc:
        case Mode::Fast:
            for (auto& ch : channels_)
                if (match && ch.active == v) compared(ch, false, v == t);
            if (v == t) {
                value_ = 0;
                if (topKind_ == Top::Capture) m_.raise(captured_);
                if (mode_ == Mode::Fast) {
                    m_.raise(overflow_);
                    loadBuffers();
                    for (auto& ch : channels_)
                        if (ch.pwm) {
                            if (ch.com == 2 || (ch.com == 1 && kind_ == Kind::Tiny85)) put(ch, true);
                            if (ch.com == 3) put(ch, false);
                        }
                } else if (t == max_) {
                    m_.raise(overflow_);
                }
            } else if (v == max_) {
                value_ = 0;
                m_.raise(overflow_);
            } else {
                value_ = v + 1;
            }
            break;
        case Mode::Phase:
        case Mode::PhaseFrequency:
            for (auto& ch : channels_)
                if (match && ch.active == v) compared(ch, down_, !down_ && v >= t);
            if (!down_ && v >= t) {
                down_ = true;
                if (topKind_ == Top::Capture) m_.raise(captured_);
                if (mode_ == Mode::Phase) loadBuffers();
                // A compare value at the top (or past it) never leaves the "on" level.
                for (auto& ch : channels_)
                    if (ch.com >= 2) put(ch, (ch.active >= t) == (ch.com == 2));
            }
            if (down_) {
                if (value_ > t) value_ = t; // the top went down
                value_ = value_ ? value_ - 1 : 0;
                if (value_ == 0) {
                    down_ = false;
                    m_.raise(overflow_);
                    if (mode_ == Mode::PhaseFrequency) loadBuffers();
                }
            } else {
                value_ = v + 1;
            }
            break;
        }
    }

    void loadBuffers() {
        for (auto& ch : channels_) ch.active = ch.buffer;
    }

    // Compare match: the flag, and the pin. At the top of a PWM period the
    // pin gets the level of the next one instead.
    void compared(Channel& ch, bool goingDown, bool atTop) {
        m_.raise(ch.irq);
        if (!(atTop && ch.pwm && (ch.com >= 2 || kind_ == Kind::Tiny85))) act(ch, goingDown);
    }
    void act(Channel& ch, bool goingDown) {
        if (ch.com == 1 && !(ch.pwm && kind_ == Kind::Tiny85)) put(ch, !ch.high);
        else if (ch.com == 1 || ch.com == 2) put(ch, goingDown);
        else if (ch.com == 3) put(ch, !goingDown);
    }

    void put(Channel& ch, bool high) {
        if (ch.high == high) return;
        ch.high = high;
        drive(ch);
    }
    void drive(const Channel& ch) {
        m_.overridePin(ch.pin, ch.wired, ch.high);
        if (ch.inverse) m_.overridePin(ch.inverse, ch.wired && ch.pwm && ch.com == 1, !ch.high);
    }

    void forceCompare(std::uint8_t v) {
        if (mode_ != Mode::Normal && mode_ != Mode::Ctc) return;
        for (auto& ch : channels_) {
            const int bit = kind_ == Kind::Tiny85 ? -1 : force_ == a_ && kind_ == Kind::Wide ? 3 - ch.index : 7 - ch.index;
            if (bit >= 0 && (v >> bit & 1)) act(ch, false);
        }
        // The strobes read as 0.
        const std::uint8_t strobes = force_ == a_ && kind_ == Kind::Wide ? 0x0C : kind_ == Kind::Old ? 0x80 :
                                     kind_ == Kind::New8 ? 0xC0 : kind_ == Kind::Wide ? 0xE0 : 0;
        m_.data(force_) &= std::uint8_t(~strobes);
    }

    // When to wake up: the next value at which something may be seen.
    void plan() {
        Cycle when = kNever;
        if (divide_ && !held_ && watched() && !(top() == 0 && slopes())) {
            const std::uint32_t stop = nextStop();
            const Cycle distance = (down_ ? value_ - stop : stop - value_) + 1;
            const Cycle tick = ticksUntil(last_) + distance;
            when = origin_ + (tick * divide_ + multiply_ - 1) / multiply_;
        }
        if (when == due) return;
        due = when;
        m_.scheduleChanged();
    }

    bool watched() const {
        if (m_.enabled(overflow_) || m_.enabled(captured_) || always_) return true;
        for (const auto& ch : channels_)
            if (ch.wired || m_.enabled(ch.irq)) return true;
        return false;
    }

public:
    // The flags are read (TIFR) or their enable bits written (TIMSK).
    void refresh() {
        sync();
        plan();
    }
    void watch(bool always) {
        always_ = always;
        plan();
    }
    void reconfigure() {
        sync();
        configure();
        plan();
    }

private:
    int n_;
    Kind kind_;
    int a_ = -1, b_ = -1, force_ = -1, count_ = -1, capture_ = -1, assr_ = -1, gtccr_ = -1, top1C_ = -1;
    int overflow_ = -1, captured_ = -1;
    std::vector<Channel> channels_;
    PinRef clockPin_, capturePin_;

    std::uint32_t max_ = 0xFF, value_ = 0, fixedTop_ = 0;
    bool down_ = false;
    int blocked_ = -1;
    std::uint8_t temp_ = 0;
    Mode mode_ = Mode::Normal;
    Top topKind_ = Top::Max;
    Cycle multiply_ = 1, divide_ = 0;
    Cycle last_ = 0, origin_ = 0;
    int clockEdge_ = 0;
    bool ownClock_ = false; // not the one of the CPU
    bool crystal_ = false, held_ = false, always_ = false;
};

// What the timers share: TIFRn, TIMSKn and the reset of the prescalers.
class TimerBlock final : public Peripheral {
public:
    TimerBlock(Machine& m, std::vector<Timer*> timers) : Peripheral(m), timers_(std::move(timers)) {
        const ChipData& c = m.chip();
        for (const char* n : {"", "0", "1", "2", "3", "4", "5"}) {
            const int f = c.reg(std::string("TIFR") + n), e = c.reg(std::string("TIMSK") + n);
            if (f >= 0) {
                flags_.push_back(f);
                m.hook(f, this);
                m.markStrobe(f);
            }
            if (e >= 0) m.hook(e, this);
        }
        prescaler_ = c.reg({"GTCCR", "SFIOR"});
        if (prescaler_ >= 0) m.hook(prescaler_, this);
        if (const int pll = c.reg("PLLCSR"); pll >= 0) m.hook(pll, this);
        pll_ = c.reg("PLLCSR");
        restartMain_ = c.bit({"PSRSYNC", "PSR10", "PSR0"});
        restartOwn_ = c.bit({"PSRASY", "PSR2", "PSR1"});
        hold_ = c.bit("TSM");
    }
    std::uint8_t read(int a) override {
        if (isFlags(a))
            for (Timer* t : timers_) t->refresh();
        return m_.data(a);
    }
    void write(int a, std::uint8_t v) override {
        for (Timer* t : timers_) t->refresh();
        if (isFlags(a)) {
            m_.data(a) &= std::uint8_t(~v); // 1 clears
        } else if (a == prescaler_) {
            const bool hold = hold_ >= 0 && (v >> hold_ & 1);
            const auto asked = [&](int bit) { return bit >= 0 && (v >> bit & 1); };
            for (Timer* t : timers_) {
                const bool mine = asked(t->ownPrescaler() ? restartOwn_ : restartMain_);
                if (mine || !hold) {
                    if (mine || held_) t->restartPrescaler(hold && mine);
                }
            }
            held_ = hold;
            // The reset bits go back to 0 by themselves, unless TSM holds them.
            if (!hold)
                for (int bit : {restartMain_, restartOwn_})
                    if (bit >= 0) v &= std::uint8_t(~(1u << bit));
            m_.data(a) = v;
            for (Timer* t : timers_) t->reconfigure(); // GTCCR also has bits of the ATtiny85's Timer1
        } else if (a == pll_) {
            m_.data(a) = std::uint8_t(v | (v & 2 ? 1 : 0)); // locked at once
            for (Timer* t : timers_) t->reconfigure();
        } else {
            m_.data(a) = v;
            for (Timer* t : timers_) t->refresh();
        }
    }

private:
    bool isFlags(int a) const { return std::find(flags_.begin(), flags_.end(), a) != flags_.end(); }
    std::vector<Timer*> timers_;
    std::vector<int> flags_;
    int prescaler_ = -1, pll_ = -1, restartMain_ = -1, restartOwn_ = -1, hold_ = -1;
    bool held_ = false;
};

} // namespace

std::vector<std::unique_ptr<Peripheral>> makeTimers(Machine& m) {
    std::vector<std::unique_ptr<Peripheral>> out;
    std::vector<Timer*> all;
    const ChipData& c = m.chip();
    for (int n = 0; n <= 5; ++n) {
        const std::string x = std::to_string(n);
        if (c.reg("TCNT" + x) < 0) continue;
        const Timer::Kind kind = c.reg("ICR" + x) >= 0         ? Timer::Kind::Wide
                                 : c.reg("TCCR" + x + "A") >= 0 ? Timer::Kind::New8
                                 : n == 1                       ? Timer::Kind::Tiny85
                                                                : Timer::Kind::Old;
        auto t = std::make_unique<Timer>(m, n, kind);
        all.push_back(t.get());
        out.push_back(std::move(t));
    }
    out.push_back(std::make_unique<TimerBlock>(m, all));
    m.captureFromComparator = [all] {
        for (Timer* t : all)
            if (t->number() == 1) {
                t->refresh();
                t->capture();
            }
    };
    m.watchTimers = [all](bool on) {
        for (Timer* t : all) t->watch(on);
    };
    return out;
}

} // namespace simc::avr

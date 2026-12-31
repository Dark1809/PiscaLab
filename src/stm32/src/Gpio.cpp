// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The registers of the pins (GPIO), which peripheral uses them (AFIO), and
// the interrupts of the pins (EXTI).
#include "simc/stm32/Machine.h"

namespace simc::stm32 {
namespace {

class Gpio final : public Peripheral {
public:
    Gpio(Machine& m, int index) : Peripheral(m, 0x40010800 + 0x400 * std::uint32_t(index)), index_(index) {
        enableRegister = 0x18;
        enableBit = 2 + index;
    }

    void reset() override {
        m_.gpio[size_t(index_)] = {};
        m_.gpioChanged(index_);
    }
    bool steady(std::uint32_t) const override { return true; }

    std::uint32_t read(std::uint32_t offset) override {
        const auto& g = m_.gpio[size_t(index_)];
        switch (offset) {
        case 0x00: case 0x04: return g.config[offset / 4];
        case 0x08: return m_.port(index_).level;
        case 0x0C: return g.odr;
        case 0x18: return g.lock;
        default: return 0;
        }
    }

    void write(std::uint32_t offset, std::uint32_t v) override {
        auto& g = m_.gpio[size_t(index_)];
        switch (offset) {
        case 0x00: case 0x04: {
            std::uint32_t keep = 0; // the locked pins
            if (g.locked)
                for (int i = 0; i < 8; ++i)
                    if (g.lock >> (i + int(offset) * 2) & 1) keep |= 15u << (4 * i);
            g.config[offset / 4] = (g.config[offset / 4] & keep) | (v & ~keep);
            break;
        }
        case 0x0C: g.odr = v & 0xFFFF; break;
        case 0x10: g.odr = (g.odr & ~(v >> 16)) | (v & 0xFFFF); break;
        case 0x14: g.odr &= ~(v & 0xFFFF); break;
        case 0x18:
            // The key: bit 16 written 1, 0, 1 with the same pins, then read.
            if (g.locked) return;
            step_ = step_ == 0 && (v >> 16 & 1) ? 1 : step_ == 1 && !(v >> 16 & 1) ? 2 : step_ == 2 && (v >> 16 & 1) ? 3 : 0;
            g.lock = v & 0x1FFFF;
            if (step_ == 3) g.locked = true;
            return;
        default: return;
        }
        m_.gpioChanged(index_);
    }

private:
    int index_;
    int step_ = 0;
};

// AFIO and EXTI: which port each pin interrupt listens to, and the interrupts.
class PinInterrupts;

class Afio final : public Peripheral {
public:
    explicit Afio(Machine& m) : Peripheral(m, 0x40010000) { enableRegister = 0x18; }
    void reset() override {
        control_ = mapr_ = 0;
        exticr.fill(0);
        m_.setRemap(0);
    }
    bool steady(std::uint32_t) const override { return true; }
    std::uint32_t read(std::uint32_t offset) override {
        if (offset == 0) return control_;
        if (offset == 4) return mapr_ & ~(7u << 24); // SWJ_CFG cannot be read
        if (offset >= 8 && offset < 0x18) return exticr[(offset - 8) / 4];
        return 0;
    }
    void write(std::uint32_t offset, std::uint32_t v) override {
        if (offset == 0) control_ = v & 0xFF;
        if (offset == 4) m_.setRemap(mapr_ = v);
        if (offset >= 8 && offset < 0x18) exticr[(offset - 8) / 4] = v & 0xFFFF;
    }
    int portOf(int line) const { return int(exticr[size_t(line / 4)] >> (4 * (line & 3)) & 15); }

private:
    std::uint32_t control_ = 0, mapr_ = 0;
    std::array<std::uint32_t, 4> exticr{};
};

class PinInterrupts final : public Peripheral {
public:
    PinInterrupts(Machine& m, const Afio& afio) : Peripheral(m, 0x40010400), afio_(afio) {
        m.extiLine = [this](int line) { edge(line, true); };
    }
    void reset() override {
        r_.fill(0);
        update();
    }
    bool steady(std::uint32_t) const override { return true; }
    std::uint32_t read(std::uint32_t offset) override { return offset < 0x18 ? r_[offset / 4] : 0; }
    void write(std::uint32_t offset, std::uint32_t v) override {
        v &= 0x7FFFF;
        switch (offset) {
        case kPr:
            r_[kPr / 4] &= ~v;
            r_[kSwier / 4] &= ~v;
            break;
        case kSwier: {
            const std::uint32_t fresh = v & ~r_[kSwier / 4];
            r_[kSwier / 4] |= v;
            fire(fresh);
            break;
        }
        case kImr: case kEmr: case kRtsr: case kFtsr: r_[offset / 4] = v; break;
        default: return;
        }
        update();
    }
    void pinsChanged(int port, std::uint16_t changed, std::uint16_t level) override {
        for (int line = 0; line < 16; ++line)
            if ((changed >> line & 1) && afio_.portOf(line) == port) edge(line, level >> line & 1);
    }

private:
    enum : std::uint32_t { kImr = 0, kEmr = 4, kRtsr = 8, kFtsr = 0xC, kSwier = 0x10, kPr = 0x14 };
    void edge(int line, bool rising) {
        if (!(r_[(rising ? kRtsr : kFtsr) / 4] >> line & 1)) return;
        fire(1u << line);
        update();
        if (m_.adcTrigger) m_.adcTrigger(1000 + line);
    }
    void fire(std::uint32_t lines) {
        if (!lines) return;
        if (lines & r_[kEmr / 4]) m_.cpu().sendEvent();
        r_[kPr / 4] |= lines & (r_[kImr / 4] | r_[kEmr / 4]);
        m_.changed();
    }
    void update() {
        const std::uint32_t on = r_[kPr / 4] & r_[kImr / 4];
        for (int line = 0; line < 5; ++line) m_.irq(6 + line, on >> line & 1);
        m_.irq(23, on & 0x3E0);
        m_.irq(40, on & 0xFC00);
        m_.irq(1, on >> 16 & 1);
        m_.irq(41, on >> 17 & 1);
        m_.irq(42, on >> 18 & 1);
    }
    const Afio& afio_;
    std::array<std::uint32_t, 6> r_{};
};

} // namespace

void addGpio(Machine& m, Parts& to) {
    for (int i = 0; i < Machine::kPorts; ++i) to.emplace_back(std::string("GPIO") + char('A' + i), std::make_unique<Gpio>(m, i));
    auto afio = std::make_unique<Afio>(m);
    auto exti = std::make_unique<PinInterrupts>(m, *afio);
    to.emplace_back("AFIO", std::move(afio));
    to.emplace_back("EXTI", std::move(exti));
}

} // namespace simc::stm32

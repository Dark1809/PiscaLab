// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// EEPROM, watchdog and the clock divider.
#include "simc/avr/Machine.h"

namespace simc::avr {
namespace {

class Eeprom final : public Peripheral {
public:
    explicit Eeprom(Machine& m) : Peripheral(m) {
        const ChipData& c = m.chip();
        control_ = c.reg("EECR");
        data_ = c.reg("EEDR");
        low_ = c.reg({"EEARL", "EEAR"});
        high_ = c.reg("EEARH");
        // Asks for as long as no write is going on.
        m.addIrq("EE_READY", &ready_, 1, control_, 3, this);
        m.hook(control_, this);
    }
    void reset() override {
        allowed_ = 0;
        ready_ = 1;
    }
    std::uint8_t read(int a) override {
        const std::uint8_t v = m_.data(a);
        return std::uint8_t(m_.cycle() > allowed_ ? v & ~kMaster : v);
    }
    void write(int a, std::uint8_t v) override {
        const std::uint8_t before = read(a);
        std::uint8_t r = std::uint8_t((v & 0x38) | (before & (kWrite | kMaster)));
        const bool busy = before & kWrite;
        if (!busy && (before & kMaster) && (v & kWrite)) {
            // Erase and write 3,4 ms, only one of them 1,8 ms.
            const int mode = v >> 4 & 3;
            std::uint8_t& cell = m_.eeprom()[address()];
            if (mode == 0) cell = m_.data(data_);
            if (mode == 1) cell = 0xFF;
            if (mode == 2) cell &= m_.data(data_);
            r = std::uint8_t((r | kWrite) & ~kMaster);
            ready_ = 0;
            due = m_.cycle() + Cycle(m_.frequency() * (mode == 0 ? 3.4e-3 : 1.8e-3));
            m_.scheduleChanged();
            m_.stopCpuFor(2);
        } else if (v & kMaster) {
            // The write must come within four cycles.
            r |= kMaster;
            allowed_ = m_.cycle() + 6;
        }
        m_.data(a) = r;
        if ((v & kRead) && !busy) {
            m_.data(data_) = m_.eeprom()[address()];
            m_.stopCpuFor(4);
        }
    }
    void clockChanged(double ratio) override { stretch(ratio); }
    void event() override {
        due = kNever;
        ready_ = 1;
        m_.data(control_) &= std::uint8_t(~kWrite);
        m_.irqChanged();
    }

private:
    enum : std::uint8_t { kRead = 1, kWrite = 2, kMaster = 4 };
    size_t address() const {
        const size_t a = size_t(m_.data(low_) | (high_ >= 0 ? m_.data(high_) << 8 : 0));
        return a & m_.chip().eepromEnd;
    }
    int control_, data_, low_, high_;
    std::uint8_t ready_ = 1;
    Cycle allowed_ = 0;
};

class Watchdog final : public Peripheral {
public:
    explicit Watchdog(Machine& m) : Peripheral(m) {
        const ChipData& c = m.chip();
        reg_ = c.reg({"WDTCSR", "WDTCR"});
        status_ = c.reg({"MCUSR", "MCUCSR"});
        interrupts_ = c.vector("WDT") >= 0; // the old ones only reset
        if (interrupts_) irq_ = m.addIrq("WDT", reg_, 7, reg_, 6, true, this);
        m.hook(reg_, this);
        m.onWatchdogReset = [this] { restart(); };
    }
    void reset() override {
        open_ = 0;
        // After a reset by the watchdog it stays on until the program turns it off.
        if (interrupts_ && (m_.data(status_) & 0x08)) m_.data(reg_) = 0x08;
        restart();
    }
    void write(int a, std::uint8_t v) override {
        const std::uint8_t before = m_.data(a);
        const bool open = m_.cycle() <= open_;
        std::uint8_t r = v;
        if (interrupts_) {
            r = std::uint8_t((v & 0x7F) | (before & ~v & 0x80)); // WDIF: 1 clears
            // WDE down and a new time only inside the four cycles.
            if (!open) r = std::uint8_t((r & ~0x2F) | (before & 0x27) | ((before | v) & 0x08));
            if (m_.data(status_) & 0x08) r |= 0x08; // WDRF keeps WDE on
        } else if (!open) {
            r = std::uint8_t((r & 0x1F) | (before & 0x08));
        }
        if ((v & 0x18) == 0x18) open_ = m_.cycle() + 6;
        r &= std::uint8_t(~0x10);
        m_.data(a) = r;
        if ((r ^ before) & 0x6F) restart();
    }
    void event() override {
        const std::uint8_t r = m_.data(reg_);
        if (interrupts_ && (r & 0x40)) {
            m_.raise(irq_);
            restart();
            return;
        }
        due = kNever;
        if (r & 0x08) m_.askReset();
    }
    void interruptEntered(int) override {
        // In "interrupt and reset" mode the next time-out resets.
        if (m_.data(reg_) & 0x08) m_.data(reg_) &= std::uint8_t(~0x40);
    }
    bool runsInDeepSleep() const override { return true; }
    void clockChanged(double ratio) override { stretch(ratio); }

private:
    void restart() {
        const std::uint8_t r = m_.data(reg_);
        const int n = (r & 7) | (interrupts_ && (r & 0x20) ? 8 : 0);
        const bool on = r & (interrupts_ ? 0x48 : 0x08);
        // 16 ms for the shortest time, twice as much for each step.
        due = on ? m_.cycle() + Cycle(m_.frequency() * 0.016 * double(1 << (n > 9 ? 9 : n))) : kNever;
        m_.scheduleChanged();
    }
    int reg_, status_, irq_ = -1;
    bool interrupts_ = false;
    Cycle open_ = 0;
};

// CLKPR: the program divides the clock, in two writes. The first only turns
// CLKPCE on, and the second, within four cycles, brings the new CLKPS.
class ClockDivider final : public Peripheral {
public:
    explicit ClockDivider(Machine& m) : Peripheral(m), reg_(m.chip().reg("CLKPR")) { m.hook(reg_, this); }
    void reset() override {
        open_ = 0;
        const int divider = m_.startDivider();
        m_.data(reg_) = divider == 8 ? 3 : 0;
        m_.setClockDivider(divider);
    }
    std::uint8_t read(int a) override {
        if (m_.cycle() > open_) m_.data(a) &= 0x0F;
        return m_.data(a);
    }
    void write(int a, std::uint8_t v) override {
        const std::uint8_t before = read(a);
        if (v == kChange) {
            m_.data(a) = std::uint8_t(before | kChange);
            open_ = m_.cycle() + 6; // four cycles, and the time of the instruction itself
        } else if ((before & kChange) && !(v & kChange) && (v & 15) <= 8) {
            open_ = 0;
            m_.data(a) = v & 15;
            m_.setClockDivider(1 << (v & 15));
        }
    }

private:
    static constexpr std::uint8_t kChange = 0x80;
    int reg_;
    Cycle open_ = 0;
};

} // namespace

std::vector<std::unique_ptr<Peripheral>> makeSystem(Machine& m) {
    std::vector<std::unique_ptr<Peripheral>> out;
    if (m.chip().reg("EECR") >= 0) out.push_back(std::make_unique<Eeprom>(m));
    if (m.chip().reg({"WDTCSR", "WDTCR"}) >= 0) out.push_back(std::make_unique<Watchdog>(m));
    if (m.chip().reg("CLKPR") >= 0) out.push_back(std::make_unique<ClockDivider>(m));
    return out;
}

} // namespace simc::avr

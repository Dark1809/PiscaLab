// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Clocks (RCC), flash programming, power, backup registers and RTC, the
// watchdogs and the CRC unit.
#include "simc/stm32/Machine.h"

namespace simc::stm32 {
namespace {

constexpr double kHse = 8e6, kHsi = 8e6, kLse = 32768, kLsi = 40000;

class Rcc final : public Peripheral {
public:
    explicit Rcc(Machine& m) : Peripheral(m, 0x40021000) {
        m.onWake = [this] { // STOP mode turned the other clocks off
            cr_ = (cr_ & ~((1u << 24) | (1u << 16))) | 1;
            cfgr_ &= ~3u;
            clocks();
        };
    }
    void reset() override {
        cr_ = 0x81;
        cfgr_ = cir_ = apb2Reset_ = apb1Reset_ = 0;
        system_ = 0;
        if (m_.powered) bdcr = 0;
        clocks();
    }
    bool steady(std::uint32_t) const override { return true; }
    std::uint32_t bdcr = 0;
    bool lsi() const { return csr_ & 1; }

    std::uint32_t read(std::uint32_t offset) override {
        switch (offset) {
        case 0x00: return (cr_ & 0x010D00F9) | (cr_ & 1 ? 2 : 0) | (cr_ & 1u << 16 ? 1u << 17 : 0) | (cr_ & 1u << 24 ? 1u << 25 : 0);
        case 0x04: return (cfgr_ & ~12u) | system_ << 2;
        case 0x08: return cir_;
        case 0x0C: return apb2Reset_;
        case 0x10: return apb1Reset_;
        case 0x14: case 0x18: case 0x1C: return m_.clockEnable[(offset - 0x14) / 4];
        case 0x20: return bdcr | (bdcr & 1 ? 2 : 0);
        case 0x24: return m_.resetFlags | (csr_ & 1 ? 3 : 0);
        default: return 0;
        }
    }

    void write(std::uint32_t offset, std::uint32_t v) override {
        switch (offset) {
        case 0x00:
            // The clock in use cannot be turned off.
            if (system_ == 0) v |= 1;
            if (system_ == 1 || (system_ == 2 && (cfgr_ & 1u << 16))) v |= 1u << 16;
            if (system_ == 2) v |= 1u << 24;
            cr_ = v;
            clocks();
            break;
        case 0x04: cfgr_ = v & 0x077FFFF3; clocks(); break;
        case 0x08: cir_ = v & 0x1F00; break;
        case 0x0C: apb2Reset_ = v; m_.resetPeripherals(0x18, v); break;
        case 0x10: apb1Reset_ = v; m_.resetPeripherals(0x1C, v); break;
        case 0x14: case 0x18: case 0x1C:
            m_.clockEnable[(offset - 0x14) / 4] = v;
            m_.scheduleChanged();
            break;
        case 0x20:
            bdcr = v & 1u << 16 ? 1u << 16 : v & 0x8305;
            if (backupChanged) backupChanged(v & 1u << 16);
            break;
        case 0x24:
            csr_ = v & 1;
            if (v & 1u << 24) m_.resetFlags = 0;
            if (backupChanged) backupChanged(false);
            break;
        default: break;
        }
    }
    std::function<void(bool reset)> backupChanged;

private:
    double pll() const {
        if (!(cr_ & 1u << 24)) return 0;
        const double in = !(cfgr_ & 1u << 16) ? kHsi / 2 : !(cr_ & 1u << 16) ? 0 : cfgr_ & 1u << 17 ? kHse / 2 : kHse;
        return in * std::min(16u, (cfgr_ >> 18 & 15) + 2);
    }
    void clocks() {
        const std::array<double, 3> sources{kHsi, cr_ & 1u << 16 ? kHse : 0, pll()};
        const std::uint32_t wanted = cfgr_ & 3;
        if (wanted < 3 && sources[wanted] > 0) system_ = wanted; // waits until it is ready
        const std::uint32_t h = cfgr_ >> 4 & 15, p1 = cfgr_ >> 8 & 7, p2 = cfgr_ >> 11 & 7;
        const int ahb = h < 8 ? 1 : h < 12 ? 2 << (h - 8) : 4 << (h - 8); // there is no 32
        const auto apb = [](std::uint32_t p) { return p < 4 ? 1 : 2 << (p - 4); };
        const double source = sources[system_] > 0 ? sources[system_] : kHsi;
        m_.setClocks(source / ahb, apb(p1), apb(p2), int(((cfgr_ >> 14 & 3) + 1) * 2));
    }
    std::uint32_t cr_ = 0x81, cfgr_ = 0, cir_ = 0, apb2Reset_ = 0, apb1Reset_ = 0, csr_ = 0;
    std::uint32_t system_ = 0; // 0 HSI, 1 HSE, 2 PLL
};

// Programs that keep settings in the flash write here.
class Flash final : public Peripheral {
public:
    explicit Flash(Machine& m) : Peripheral(m, 0x40022000) {}
    void reset() override {
        acr_ = 0x30;
        cr_ = kLock;
        sr_ = ar_ = 0;
        key_ = 0;
        update();
    }
    bool steady(std::uint32_t) const override { return true; }
    std::uint32_t read(std::uint32_t offset) override {
        switch (offset) {
        case 0x00: return acr_ | (acr_ & 0x10 ? 0x20 : 0);
        case 0x0C: return sr_;
        case 0x10: return cr_;
        case 0x14: return ar_;
        case 0x1C: return 0x03FFFFFC;
        case 0x20: return 0xFFFFFFFF;
        default: return 0;
        }
    }
    void write(std::uint32_t offset, std::uint32_t v) override {
        if (offset & 0x80000000) return program(offset & 0x7FFFFFFF, v);
        switch (offset) {
        case 0x00: acr_ = v & 0x1F; break;
        case 0x04:
            if (key_ == 0 && v == 0x45670123) key_ = 1;
            else if (key_ == 1 && v == 0xCDEF89AB) { cr_ &= ~kLock; key_ = 0; }
            else key_ = 2; // locked until the next reset
            break;
        case 0x0C: sr_ &= ~(v & 0x34); break;
        case 0x10:
            if (cr_ & kLock) break;
            cr_ = v & 0x16F7;
            if (cr_ & 0x40) erase();
            break;
        case 0x14: ar_ = v; break;
        default: break;
        }
        update();
    }

private:
    static constexpr std::uint32_t kLock = 0x80;
    void busy(double seconds) { m_.cpu().cycle += Cycle(seconds * m_.frequency()); } // the program waits: it is read from there
    void program(std::uint32_t at, std::uint32_t v) {
        auto& flash = m_.cpu().flash();
        at &= ~1u;
        const std::uint32_t old = flash[at] | std::uint32_t(flash[at + 1]) << 8;
        if (!(cr_ & 1) || (cr_ & kLock) || (old != 0xFFFF && (v & 0xFFFF) != 0)) {
            sr_ |= 4; // PGERR
        } else {
            flash[at] = std::uint8_t(v);
            flash[at + 1] = std::uint8_t(v >> 8);
            m_.cpu().flashChanged(at, 2);
            busy(52.5e-6);
            sr_ |= 0x20;
        }
        update();
    }
    void erase() {
        auto& flash = m_.cpu().flash();
        const std::uint32_t page = m_.chip().pageBytes;
        std::uint32_t from = 0, count = 0;
        if (cr_ & 4) count = std::uint32_t(flash.size());
        else if ((cr_ & 2) && ar_ - Cpu::kFlashBase < flash.size()) {
            from = (ar_ - Cpu::kFlashBase) / page * page;
            count = page;
        }
        std::fill_n(flash.begin() + long(from), count, std::uint8_t(0xFF));
        if (count) m_.cpu().flashChanged(from, count);
        busy(20e-3);
        cr_ &= ~0x40u;
        sr_ |= 0x20;
    }
    void update() { m_.irq(4, ((sr_ & 0x20) && (cr_ & 1u << 12)) || ((sr_ & 0x14) && (cr_ & 1u << 10))); }
    std::uint32_t acr_ = 0x30, cr_ = kLock, sr_ = 0, ar_ = 0;
    int key_ = 0;
};

class Power final : public Peripheral {
public:
    explicit Power(Machine& m) : Peripheral(m, 0x40007000) {
        enableRegister = 0x1C;
        enableBit = 28;
        m.onStandbyWake = [this] { csr_ |= 3; };
    }
    void reset() override {
        cr_ = 0;
        csr_ = m_.powered ? 0 : csr_ & 3;
        m_.standby = false;
    }
    bool steady(std::uint32_t) const override { return true; }
    std::uint32_t read(std::uint32_t offset) override { return offset == 0 ? cr_ : offset == 4 ? csr_ : 0; }
    void write(std::uint32_t offset, std::uint32_t v) override {
        if (offset == 4) csr_ = (csr_ & 3) | (v & 0x100);
        if (offset != 0) return;
        if (v & 4) csr_ &= ~1u;
        if (v & 8) csr_ &= ~2u;
        cr_ = v & 0x1F3;
        m_.standby = cr_ & 2;
    }
    bool backupOpen() const { return cr_ & 0x100; }
    void pinsChanged(int port, std::uint16_t changed, std::uint16_t level) override {
        if (port == 0 && (changed & level & 1) && (csr_ & 0x100)) m_.standbyWake(); // WKUP is PA0
    }

private:
    std::uint32_t cr_ = 0, csr_ = 0;
};

class Backup final : public Peripheral {
public:
    Backup(Machine& m, const Power& power) : Peripheral(m, 0x40006C00), power_(power) {
        enableRegister = 0x1C;
        enableBit = 27;
    }
    bool steady(std::uint32_t) const override { return true; }
    std::uint32_t read(std::uint32_t offset) override { return offset >= 4 && offset < 0x2C ? m_.backup[offset / 4] : 0; }
    void write(std::uint32_t offset, std::uint32_t v) override {
        if (offset >= 4 && offset < 0x2C && power_.backupOpen()) m_.backup[offset / 4] = std::uint16_t(v);
    }

private:
    const Power& power_;
};

class Rtc final : public Peripheral {
public:
    Rtc(Machine& m, Rcc& rcc, const Power& power) : Peripheral(m, 0x40002800), rcc_(rcc), power_(power) {
        rcc.backupChanged = [this](bool reset) {
            count();
            if (reset) clear();
            plan();
            m_.scheduleChanged();
        };
    }
    void reset() override {
        if (m_.powered) clear();
        crh_ = 0;
        crl_ = kRtoff | (crl_ & 7);
        update();
        plan();
    }
    bool steady(std::uint32_t offset) const override { return offset < 0x10 || offset > 0x14; }
    bool runsInStop() const override { return true; }

    std::uint32_t read(std::uint32_t offset) override {
        count();
        switch (offset) {
        case 0x00: return crh_;
        case 0x04: return crl_ | kRtoff | kRsf;
        case 0x10: return divider() >> 16;
        case 0x14: return divider() & 0xFFFF;
        case 0x18: return cnt_ >> 16;
        case 0x1C: return cnt_ & 0xFFFF;
        default: return 0;
        }
    }
    void write(std::uint32_t offset, std::uint32_t v) override {
        v &= 0xFFFF;
        count();
        const auto put = [&](std::uint32_t& r, bool high) { r = high ? (r & 0xFFFF) | v << 16 : (r & 0xFFFF0000) | v; };
        if (offset == 0) crh_ = v & 7;
        else if (offset == 4) crl_ = (crl_ & v & 0xF) | (v & kCnf);
        else if (power_.backupOpen() && (crl_ & kCnf)) {
            switch (offset) {
            case 0x08: put(prl_, true); prl_ &= 0xFFFFF; break;
            case 0x0C: put(prl_, false); break;
            case 0x18: put(cnt_, true); at_ = m_.seconds(); break;
            case 0x1C: put(cnt_, false); at_ = m_.seconds(); break;
            case 0x20: put(alarm_, true); break;
            case 0x24: put(alarm_, false); break;
            default: break;
            }
        }
        update();
        plan();
        m_.scheduleChanged();
    }
    void event() override {
        count();
        update();
        plan();
    }
    void afterClock() override { plan(); }

private:
    static constexpr std::uint32_t kSecf = 1, kAlrf = 2, kOwf = 4, kRsf = 8, kCnf = 16, kRtoff = 32;
    double clock() const {
        if (!(rcc_.bdcr & 1u << 15)) return 0;
        switch (rcc_.bdcr >> 8 & 3) {
        case 1: return rcc_.bdcr & 1 ? kLse : 0;
        case 2: return rcc_.lsi() ? kLsi : 0;
        case 3: return kHse / 128;
        default: return 0;
        }
    }
    double period() const { return double(prl_ + 1) / clock(); }
    std::uint32_t divider() const {
        return clock() > 0 ? prl_ - std::min(prl_, std::uint32_t((m_.seconds() - at_) * clock())) : prl_;
    }
    void clear() {
        prl_ = 0x8000;
        cnt_ = 0;
        alarm_ = 0xFFFFFFFF;
        crl_ = kRtoff;
        at_ = m_.seconds();
    }
    void count() {
        const double now = m_.seconds();
        if (clock() <= 0) {
            at_ = now;
            return;
        }
        while (at_ + period() <= now + 1e-12) {
            at_ += period();
            if (cnt_ == alarm_) {
                crl_ |= kAlrf;
                if (m_.extiLine) m_.extiLine(17);
                m_.standbyWake();
            }
            if (++cnt_ == 0) crl_ |= kOwf;
            crl_ |= kSecf;
        }
    }
    void update() { m_.irq(3, crl_ & crh_ & 7); }
    void plan() { due = clock() > 0 ? std::max(m_.cycleAt(at_ + period()) + 1, m_.now() + 1) : kNever; }

    Rcc& rcc_;
    const Power& power_;
    std::uint32_t crh_ = 0, crl_ = kRtoff, prl_ = 0x8000, cnt_ = 0, alarm_ = 0xFFFFFFFF;
    double at_ = 0; // of the last count
};

class IndependentWatchdog final : public Peripheral {
public:
    explicit IndependentWatchdog(Machine& m) : Peripheral(m, 0x40003000) {}
    void reset() override {
        pr_ = 0;
        rlr_ = 0xFFF;
        on_ = open_ = false;
    }
    bool steady(std::uint32_t) const override { return true; }
    bool runsInStop() const override { return true; }
    std::uint32_t read(std::uint32_t offset) override { return offset == 4 ? pr_ : offset == 8 ? rlr_ : 0; }
    void write(std::uint32_t offset, std::uint32_t v) override {
        v &= 0xFFFF;
        if (offset == 0) {
            open_ = v == 0x5555;
            if (v == 0xCCCC) on_ = true;
            if (on_ && (v == 0xCCCC || v == 0xAAAA)) feed();
        } else if (open_ && offset == 4) {
            pr_ = v & 7;
        } else if (open_ && offset == 8) {
            rlr_ = v & 0xFFF;
        }
    }
    void event() override { m_.askReset(Machine::Watchdog); }
    void afterClock() override {
        if (!on_) return;
        due = m_.cycleAt(end_);
        m_.scheduleChanged();
    }

private:
    void feed() {
        end_ = m_.seconds() + (4 << std::min(6u, pr_)) * double(rlr_ + 1) / kLsi;
        due = m_.cycleAt(end_);
        m_.scheduleChanged();
    }
    std::uint32_t pr_ = 0, rlr_ = 0xFFF;
    bool on_ = false, open_ = false;
    double end_ = 0;
};

class WindowWatchdog final : public Peripheral {
public:
    explicit WindowWatchdog(Machine& m) : Peripheral(m, 0x40002C00) {
        enableRegister = 0x1C;
        enableBit = 11;
    }
    void reset() override {
        cr_ = cfr_ = 0x7F;
        sr_ = 0;
        m_.irq(0, false);
    }
    bool steady(std::uint32_t offset) const override { return offset != 0; }
    std::uint32_t read(std::uint32_t offset) override {
        return offset == 0 ? (cr_ & 0x80) | counter() : offset == 4 ? cfr_ : offset == 8 ? sr_ : 0;
    }
    void write(std::uint32_t offset, std::uint32_t v) override {
        if (offset == 0) {
            const bool on = cr_ & 0x80;
            if (on && counter() > (cfr_ & 0x7F)) return m_.askReset(Machine::WindowWatchdog); // too soon
            cr_ = (v & 0xFF) | (on ? 0x80 : 0);
            at_ = m_.now();
            if ((cr_ & 0x80) && !(cr_ & 0x40)) return m_.askReset(Machine::WindowWatchdog);
        } else if (offset == 4) {
            cfr_ = (v & 0x3FF) | (cfr_ & 0x200);
        } else if (offset == 8) {
            sr_ &= v;
            m_.irq(0, sr_ && (cfr_ & 0x200));
        }
        plan();
        m_.scheduleChanged();
    }
    void event() override {
        if (counter() < 0x40) return m_.askReset(Machine::WindowWatchdog);
        sr_ = 1;
        m_.irq(0, cfr_ & 0x200);
        plan();
    }
    void skip(Cycle cycles) override {
        at_ += cycles;
        Peripheral::skip(cycles);
    }

private:
    Cycle step() const { return Cycle(4096) * (1u << (cfr_ >> 7 & 3)) * Cycle(m_.apbDivider(1)); }
    std::uint32_t counter() const {
        if (!(cr_ & 0x80)) return cr_ & 0x7F;
        const Cycle gone = (m_.now() - at_) / step();
        return gone > (cr_ & 0x7F) ? 0 : (cr_ & 0x7F) - std::uint32_t(gone);
    }
    void plan() {
        due = kNever;
        if (!(cr_ & 0x80)) return;
        const std::uint32_t t = counter(), first = cr_ & 0x7F;
        const std::uint32_t next = t > 0x40 ? 0x40 : 0x3F; // the early warning, then the reset
        due = at_ + (first - next) * step();
    }
    std::uint32_t cr_ = 0x7F, cfr_ = 0x7F, sr_ = 0;
    Cycle at_ = 0;
};

class Crc final : public Peripheral {
public:
    explicit Crc(Machine& m) : Peripheral(m, 0x40023000) {
        enableRegister = 0x14;
        enableBit = 6;
    }
    void reset() override { dr_ = 0xFFFFFFFF; idr_ = 0; }
    std::uint32_t read(std::uint32_t offset) override { return offset == 0 ? dr_ : offset == 4 ? idr_ : 0; }
    void write(std::uint32_t offset, std::uint32_t v) override {
        if (offset == 0) {
            dr_ ^= v;
            for (int i = 0; i < 32; ++i) dr_ = dr_ & 0x80000000 ? dr_ << 1 ^ 0x04C11DB7 : dr_ << 1;
        } else if (offset == 4) {
            idr_ = v & 0xFF;
        } else if (offset == 8 && (v & 1)) {
            dr_ = 0xFFFFFFFF;
        }
    }

private:
    std::uint32_t dr_ = 0xFFFFFFFF, idr_ = 0;
};

// USB and CAN are not simulated: they keep what is written, and nobody is on
// the other side.
class NobodyThere final : public Peripheral {
public:
    NobodyThere(Machine& m, std::uint32_t base, std::uint32_t size, int bit, bool can) : Peripheral(m, base), can_(can), r_(size / 4) {
        bytes = size;
        enableRegister = 0x1C;
        enableBit = bit;
    }
    void reset() override {
        std::fill(r_.begin(), r_.end(), 0u);
        if (can_) r_[0] = 2;
    }
    bool steady(std::uint32_t) const override { return true; }
    std::uint32_t read(std::uint32_t offset) override {
        if (can_ && offset == 4) return r_[0] & 3; // CAN_MSR follows what CAN_MCR asks
        return r_[offset / 4];
    }
    void write(std::uint32_t offset, std::uint32_t v) override { r_[offset / 4] = v; }

private:
    bool can_;
    std::vector<std::uint32_t> r_;
};

} // namespace

void addSystem(Machine& m, Parts& to) {
    auto rcc = std::make_unique<Rcc>(m);
    auto power = std::make_unique<Power>(m);
    auto rtc = std::make_unique<Rtc>(m, *rcc, *power);
    auto backup = std::make_unique<Backup>(m, *power);
    to.emplace_back("RCC", std::move(rcc));
    to.emplace_back("PWR", std::move(power));
    to.emplace_back("BKP", std::move(backup));
    to.emplace_back("RTC", std::move(rtc));
    to.emplace_back("FLASH", std::make_unique<Flash>(m));
    to.emplace_back("IWDG", std::make_unique<IndependentWatchdog>(m));
    to.emplace_back("WWDG", std::make_unique<WindowWatchdog>(m));
    to.emplace_back("CRC", std::make_unique<Crc>(m));
    to.emplace_back("USB", std::make_unique<NobodyThere>(m, 0x40005C00, 0x400, 23, false));
    to.emplace_back("USB_RAM", std::make_unique<NobodyThere>(m, 0x40006000, 0x400, 23, false));
    to.emplace_back("CAN", std::make_unique<NobodyThere>(m, 0x40006400, 0x400, 25, true));
}

} // namespace simc::stm32

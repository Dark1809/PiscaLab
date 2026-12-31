// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The exceptions of the Cortex-M3 and the registers of the processor itself:
// NVIC, SysTick, system control and the cycle counter.
#include "simc/stm32/Cpu.h"

#include <algorithm>

namespace simc::stm32 {

void Cpu::reset() {
    r_.fill(0);
    r_[14] = 0xFFFFFFFF;
    n_ = z_ = c_ = v_ = q_ = false;
    it_ = 0;
    ipsr_ = 0;
    psp_ = false;
    otherSp_ = 0;
    control_ = basepri_ = 0;
    primask_ = faultmask_ = exclusiveOn_ = event_ = lost_ = aborted_ = false;
    faulted_ = 0;
    vtor_ = aircr_ = scr_ = shcsr_ = cfsr_ = hfsr_ = bfar_ = 0;
    ccr_ = 0x200;
    systemPriority_.fill(0);
    irqPriority_.fill(0);
    pending_.fill(false);
    active_.fill(false);
    enabled_.fill(false);
    line_.fill(false);
    stCtrl_ = stLoad_ = stFrom_ = stValue_ = 0;
    stFlag_ = false;
    sysTickDue_ = kNever;
    demcr_ = dwtCtrl_ = 0;
    dwtZero_ = 0;
    ++changes_;
    const auto word = [&](size_t at) {
        return std::uint32_t(flash_[at] | flash_[at + 1] << 8 | flash_[at + 2] << 16 | flash_[at + 3] << 24);
    };
    r_[13] = word(0) & ~3u;
    pc_ = word(4) & ~1u;
    if (pc_ - kFlashBase >= flash_.size() && pc_ >= flash_.size() && pc_ - kRamBase >= ram_.size()) {
        lost_ = true; // no program there
        faulted_ = Reset;
    }
    look();
}

std::uint32_t Cpu::xpsr() const {
    return std::uint32_t(n_) << 31 | std::uint32_t(z_) << 30 | std::uint32_t(c_) << 29 | std::uint32_t(v_) << 28 |
           std::uint32_t(q_) << 27 | std::uint32_t(it_ & 3) << 25 | 1u << 24 | std::uint32_t(it_ >> 2) << 10 | std::uint32_t(ipsr_);
}

void Cpu::useStack(bool process) {
    if (process == psp_) return;
    std::swap(r_[13], otherSp_);
    psp_ = process;
}

std::uint32_t Cpu::special(int number) const {
    switch (number) {
    case 0: case 1: case 2: case 3: { // APSR, IAPSR, EAPSR, XPSR
        const std::uint32_t flags = xpsr() & 0xF8000000;
        return flags | (number & 1 ? std::uint32_t(ipsr_) : 0);
    }
    case 5: case 7: return std::uint32_t(ipsr_);
    case 8: return psp_ ? otherSp_ : r_[13];
    case 9: return psp_ ? r_[13] : otherSp_;
    case 16: return primask_;
    case 17: case 18: return basepri_;
    case 19: return faultmask_;
    case 20: return control_ | (psp_ ? 2 : 0);
    default: return 0;
    }
}

void Cpu::setSpecial(int number, std::uint32_t v, int mask) {
    ++changes_;
    const bool privileged = ipsr_ || !(control_ & 1);
    if (number <= 3) {
        if (mask & 2) {
            n_ = v >> 31 & 1;
            z_ = v >> 30 & 1;
            c_ = v >> 29 & 1;
            v_ = v >> 28 & 1;
            q_ = v >> 27 & 1;
        }
        return;
    }
    if (!privileged) return;
    switch (number) {
    case 8: (psp_ ? otherSp_ : r_[13]) = v & ~3u; break;
    case 9: (psp_ ? r_[13] : otherSp_) = v & ~3u; break;
    case 16: primask_ = v & 1; break;
    case 17: basepri_ = v & 0xF0; break;
    case 18: // BASEPRI_MAX: only towards more protection
        if ((v & 0xF0) && (basepri_ == 0 || (v & 0xF0) < basepri_)) basepri_ = v & 0xF0;
        break;
    case 19:
        if (executionPriority() > -1) faultmask_ = v & 1;
        break;
    case 20:
        control_ = v & 1;
        if (!ipsr_) useStack(v & 2);
        break;
    default: break;
    }
    look();
}

// --- priorities -----------------------------------------------------------------

int Cpu::priorityOf(int e) const {
    if (e <= HardFault) return e == Reset ? -3 : e == Nmi ? -2 : -1;
    return e < FirstIrq ? systemPriority_[size_t(e)] : irqPriority_[size_t(e - FirstIrq)];
}

int Cpu::groupOf(int priority) const {
    const int below = int(aircr_ >> 8 & 7) + 1; // bits that do not interrupt
    return priority < 0 ? priority : priority >> below << below;
}

int Cpu::executionPriority() const {
    int p = 256;
    if (ipsr_)
        for (int e = 1; e < int(active_.size()); ++e)
            if (active_[size_t(e)]) p = std::min(p, groupOf(priorityOf(e)));
    if (basepri_) p = std::min(p, groupOf(int(basepri_)));
    if (primask_) p = std::min(p, 0);
    if (faultmask_) p = std::min(p, -1);
    return p;
}

int Cpu::nextException() const {
    int best = 0, bestPriority = 256;
    for (int e = Nmi; e < int(pending_.size()); ++e) {
        if (!pending_[size_t(e)] || (e >= FirstIrq && !enabled_[size_t(e - FirstIrq)])) continue;
        const int p = priorityOf(e);
        if (p < bestPriority) {
            best = e;
            bestPriority = p;
        }
    }
    return best && groupOf(bestPriority) < executionPriority() ? best : 0;
}

bool Cpu::wakePending() const {
    if (attention_ && lost_) return true;
    int p = 256;
    if (ipsr_)
        for (int e = 1; e < int(active_.size()); ++e)
            if (active_[size_t(e)]) p = std::min(p, groupOf(priorityOf(e)));
    if (basepri_) p = std::min(p, groupOf(int(basepri_))); // PRIMASK does not matter here
    for (int e = Nmi; e < int(pending_.size()); ++e)
        if (pending_[size_t(e)] && (e < FirstIrq || enabled_[size_t(e - FirstIrq)]) && groupOf(priorityOf(e)) < p) return true;
    return event_;
}

void Cpu::setIrqLine(int irq, bool high) {
    if (line_[size_t(irq)] == high) return;
    line_[size_t(irq)] = high;
    if (!high) return;
    pulseIrq(irq);
}

void Cpu::pulseIrq(int irq) {
    pending_[size_t(FirstIrq + irq)] = true;
    ++changes_;
    look();
}

// --- entering and leaving -----------------------------------------------------------

void Cpu::fault(int e, std::uint32_t bits) {
    aborted_ = true;
    ++changes_;
    cfsr_ |= bits;
    const int now = executionPriority();
    if (e != HardFault) {
        const bool on = shcsr_ >> (e - MemManage + 16) & 1;
        if (!on || groupOf(priorityOf(e)) >= now) {
            e = HardFault;
            hfsr_ |= 1u << 30; // FORCED
        }
    }
    faulted_ = e;
    if (e == HardFault && now <= -1) { // a fault inside the handler of faults: lockup
        lost_ = true;
        look();
        return;
    }
    enter(e);
    aborted_ = true;
}

void Cpu::enter(int e) {
    ++changes_;
    std::uint32_t sp = r_[13];
    const bool align = (ccr_ & 0x200) && (sp & 4);
    if (align) sp -= 4;
    sp -= 32;
    if (sp - kRamBase > ram_.size() - 32) { // the stack left the RAM
        lost_ = true;
        faulted_ = faulted_ ? faulted_ : int(HardFault);
        look();
        return;
    }
    const std::uint32_t frame[8] = {r_[0], r_[1], r_[2], r_[3], r_[12], r_[14], pc_, xpsr() | (align ? 1u << 9 : 0)};
    std::copy_n(reinterpret_cast<const std::uint8_t*>(frame), 32, &ram_[sp - kRamBase]);
    r_[13] = sp;
    r_[14] = ipsr_ ? 0xFFFFFFF1 : psp_ ? 0xFFFFFFFD : 0xFFFFFFF9;
    useStack(false);
    ipsr_ = e;
    active_[size_t(e)] = true;
    pending_[size_t(e)] = false;
    it_ = 0;
    exclusiveOn_ = false;
    cycle += 12;
    const std::uint32_t at = vtor_ + 4 * std::uint32_t(e);
    std::uint32_t to = 0;
    for (std::uint32_t i = 0; i < 4; ++i) {
        const std::uint32_t a = at + i;
        std::uint8_t b = 0;
        if (a - kFlashBase < flash_.size()) b = flash_[a - kFlashBase];
        else if (a < flash_.size()) b = flash_[a];
        else if (a - kRamBase < ram_.size()) b = ram_[a - kRamBase];
        to |= std::uint32_t(b) << (8 * i);
    }
    pc_ = to & ~1u;
    if (!(to & 1) || (pc_ >= flash_.size() && pc_ - kFlashBase >= flash_.size() && pc_ - kRamBase >= ram_.size())) {
        // The vector does not lead to a routine.
        if (e != HardFault) fault(UsageFault, 1u << 17);
        else {
            lost_ = true;
            look();
        }
        faulted_ = faulted_ ? faulted_ : e;
        aborted_ = false;
    }
}

void Cpu::leave(std::uint32_t code) {
    ++changes_;
    const std::uint32_t how = code & 0xF;
    if (how != 1 && how != 9 && how != 13) return fault(UsageFault, 1u << 18); // INVPC
    const int e = ipsr_;
    active_[size_t(e)] = false;
    if (e >= FirstIrq && line_[size_t(e - FirstIrq)]) pending_[size_t(e)] = true; // still asking
    if (e != Nmi) faultmask_ = false;
    if (e >= HardFault && e <= UsageFault) faulted_ = 0; // the program dealt with it
    useStack(how == 13);
    const std::uint32_t sp = r_[13];
    if (sp - kRamBase > ram_.size() - 32) {
        lost_ = true;
        faulted_ = HardFault;
        return look();
    }
    std::uint32_t frame[8];
    std::copy_n(&ram_[sp - kRamBase], 32, reinterpret_cast<std::uint8_t*>(frame));
    r_[0] = frame[0];
    r_[1] = frame[1];
    r_[2] = frame[2];
    r_[3] = frame[3];
    r_[12] = frame[4];
    r_[14] = frame[5];
    next_ = frame[6] & ~1u;
    const std::uint32_t psr = frame[7];
    r_[13] = sp + 32 + (psr & 1u << 9 ? 4 : 0);
    n_ = psr >> 31 & 1;
    z_ = psr >> 30 & 1;
    c_ = psr >> 29 & 1;
    v_ = psr >> 28 & 1;
    q_ = psr >> 27 & 1;
    it_ = std::uint8_t((psr >> 25 & 3) | (psr >> 10 & 0x3F) << 2);
    ipsr_ = int(psr & 0x1FF);
    exclusiveOn_ = false;
    cycle += 9;
    look();
    if (how != 1 && (scr_ & 2)) bus_.sleep(scr_ & 4); // SLEEPONEXIT
}

// --- SysTick --------------------------------------------------------------------------

std::uint32_t Cpu::sysTickValue() const {
    if (!(stCtrl_ & 1)) return stValue_;
    if (cycle < stStart_) return 0;
    const Cycle gone = (cycle - stStart_) / sysTickUnit();
    return gone >= stFrom_ ? 0 : stFrom_ - std::uint32_t(gone);
}

void Cpu::sysTickEvent() {
    stFlag_ = true;
    if (stCtrl_ & 2) {
        pending_[SysTick] = true;
        look();
    }
    ++changes_;
    stStart_ = sysTickDue_ + sysTickUnit();
    stFrom_ = stLoad_;
    sysTickDue_ = stLoad_ ? stStart_ + Cycle(stLoad_) * sysTickUnit() : kNever;
}

void Cpu::holdSysTick(Cycle cycles) {
    stStart_ += cycles;
    if (sysTickDue_ != kNever) sysTickDue_ += cycles;
    if (dwtCtrl_ & 1) dwtZero_ += cycles;
}

// --- registers ---------------------------------------------------------------------------

std::uint32_t Cpu::readSystem(std::uint32_t a) {
    const auto irqBits = [&](std::uint32_t base, const auto& of) {
        std::uint32_t v = 0;
        for (std::uint32_t i = 0; i < 32; ++i) {
            const std::uint32_t irq = (a - base) * 8 + i;
            if (irq < std::uint32_t(kIrqs) && of(irq)) v |= 1u << i;
        }
        return v;
    };
    if (a < 0xE0000400) return 1; // ITM: always ready to take a character
    if (a >= 0xE000E100 && a < 0xE000E200) return irqBits(a & ~0x7Fu, [&](size_t i) { return enabled_[i]; });
    if (a >= 0xE000E200 && a < 0xE000E300) return irqBits(a & ~0x7Fu, [&](size_t i) { return pending_[FirstIrq + i]; });
    if (a >= 0xE000E300 && a < 0xE000E320) return irqBits(0xE000E300, [&](size_t i) { return active_[FirstIrq + i]; });
    if (a >= 0xE000E400 && a < 0xE000E500) {
        std::uint32_t v = 0;
        for (std::uint32_t i = 0; i < 4; ++i)
            if (a - 0xE000E400 + i < std::uint32_t(kIrqs)) v |= std::uint32_t(irqPriority_[a - 0xE000E400 + i]) << (8 * i);
        return v;
    }
    switch (a) {
    case 0xE0001000: return dwtCtrl_ | 0x40000000;
    case 0xE0001004:
        ++changes_;
        return dwtCtrl_ & 1 ? std::uint32_t(cycle - dwtZero_) : std::uint32_t(dwtZero_);
    case 0xE000E004: return 2;
    case 0xE000E010: {
        const std::uint32_t v = stCtrl_ | (stFlag_ ? 1u << 16 : 0);
        if (stFlag_) ++changes_;
        stFlag_ = false;
        return v;
    }
    case 0xE000E014: return stLoad_;
    case 0xE000E018:
        if (stCtrl_ & 1) ++changes_;
        return sysTickValue();
    case 0xE000E01C: return 9000 | 1u << 31; // STCALIB: 1 ms at 9 MHz, no reference clock
    case 0xE000ED00: return 0x411FC231;      // Cortex-M3 r1p1
    case 0xE000ED04: {
        std::uint32_t v = std::uint32_t(ipsr_);
        const int next = nextException();
        v |= std::uint32_t(next) << 12;
        for (int i = 0; i < kIrqs; ++i)
            if (pending_[size_t(FirstIrq + i)] && enabled_[size_t(i)]) v |= 1u << 22;
        if (std::count(active_.begin(), active_.end(), true) == 1) v |= 1u << 11;
        if (pending_[SysTick]) v |= 1u << 26;
        if (pending_[PendSv]) v |= 1u << 28;
        return v;
    }
    case 0xE000ED08: return vtor_;
    case 0xE000ED0C: return 0xFA050000 | aircr_;
    case 0xE000ED10: return scr_;
    case 0xE000ED14: return ccr_;
    case 0xE000ED18: case 0xE000ED1C: case 0xE000ED20: {
        std::uint32_t v = 0;
        for (std::uint32_t i = 0; i < 4; ++i) v |= std::uint32_t(systemPriority_[a - 0xE000ED14 + i]) << (8 * i);
        return v;
    }
    case 0xE000ED24: {
        std::uint32_t v = shcsr_;
        if (active_[MemManage]) v |= 1;
        if (active_[BusFault]) v |= 2;
        if (active_[UsageFault]) v |= 8;
        if (active_[SvCall]) v |= 1u << 7;
        if (active_[PendSv]) v |= 1u << 10;
        if (active_[SysTick]) v |= 1u << 11;
        if (pending_[SvCall]) v |= 1u << 15;
        return v;
    }
    case 0xE000ED28: return cfsr_;
    case 0xE000ED2C: return hfsr_;
    case 0xE000ED38: return bfar_;
    case 0xE000EDFC: return demcr_;
    default: return 0;
    }
}

void Cpu::writeSystem(std::uint32_t a, std::uint32_t v) {
    ++changes_;
    const auto forBits = [&](std::uint32_t base, const auto& what) {
        for (std::uint32_t i = 0; i < 32; ++i) {
            const std::uint32_t irq = (a - base) * 8 + i;
            if ((v >> i & 1) && irq < std::uint32_t(kIrqs)) what(irq);
        }
        look();
    };
    if (a >= 0xE000E100 && a < 0xE000E180) return forBits(0xE000E100, [&](size_t i) { enabled_[i] = true; });
    if (a >= 0xE000E180 && a < 0xE000E200) return forBits(0xE000E180, [&](size_t i) { enabled_[i] = false; });
    if (a >= 0xE000E200 && a < 0xE000E280) return forBits(0xE000E200, [&](size_t i) { pending_[FirstIrq + i] = true; });
    if (a >= 0xE000E280 && a < 0xE000E300)
        // A peripheral that keeps asking puts it back at once.
        return forBits(0xE000E280, [&](size_t i) { pending_[FirstIrq + i] = line_[i] && !active_[FirstIrq + i]; });
    if (a >= 0xE000E400 && a < 0xE000E500) {
        for (std::uint32_t i = 0; i < 4; ++i)
            if (a - 0xE000E400 + i < std::uint32_t(kIrqs)) irqPriority_[a - 0xE000E400 + i] = std::uint8_t(v >> (8 * i) & 0xF0);
        return look();
    }
    switch (a) {
    case 0xE0001000: {
        const bool was = dwtCtrl_ & 1;
        dwtCtrl_ = demcr_ & 1u << 24 ? v & 1 : 0;
        // Stopped, `dwtZero_` keeps the count itself.
        if (was != bool(dwtCtrl_ & 1)) dwtZero_ = cycle - dwtZero_;
        break;
    }
    case 0xE0001004: dwtZero_ = dwtCtrl_ & 1 ? cycle - v : v; break;
    case 0xE000E010: {
        const std::uint32_t value = sysTickValue();
        stCtrl_ = v & 7;
        stValue_ = value;
        if (stCtrl_ & 1) {
            stFrom_ = value ? value : stLoad_;
            stStart_ = cycle + (value ? 0 : sysTickUnit());
            sysTickDue_ = stFrom_ ? stStart_ + Cycle(stFrom_) * sysTickUnit() : kNever;
        } else {
            sysTickDue_ = kNever;
        }
        bus_.scheduleChanged();
        break;
    }
    case 0xE000E014: stLoad_ = v & 0xFFFFFF; break;
    case 0xE000E018: // any value makes it 0
        stFlag_ = false;
        stValue_ = 0;
        if (stCtrl_ & 1) {
            stFrom_ = stLoad_;
            stStart_ = cycle + sysTickUnit();
            sysTickDue_ = stLoad_ ? stStart_ + Cycle(stLoad_) * sysTickUnit() : kNever;
            bus_.scheduleChanged();
        }
        break;
    case 0xE000ED04:
        if (v >> 31 & 1) pending_[Nmi] = true;
        if (v >> 28 & 1) pending_[PendSv] = true;
        if (v >> 27 & 1) pending_[PendSv] = false;
        if (v >> 26 & 1) pending_[SysTick] = true;
        if (v >> 25 & 1) pending_[SysTick] = false;
        look();
        break;
    case 0xE000ED08: vtor_ = v & 0x3FFFFF80; break;
    case 0xE000ED0C:
        if (v >> 16 != 0x05FA) break;
        aircr_ = v & 0x700;
        if (v & 4) bus_.systemReset();
        look();
        break;
    case 0xE000ED10: scr_ = v & 0x16; break;
    case 0xE000ED14: ccr_ = v & 0x31B; break;
    case 0xE000ED18: case 0xE000ED1C: case 0xE000ED20:
        for (std::uint32_t i = 0; i < 4; ++i) systemPriority_[a - 0xE000ED14 + i] = std::uint8_t(v >> (8 * i) & 0xF0);
        look();
        break;
    case 0xE000ED24: shcsr_ = v & 0x70000; break;
    case 0xE000ED28: cfsr_ &= ~v; break;
    case 0xE000ED2C: hfsr_ &= ~v; break;
    case 0xE000EDFC: demcr_ = v & 0x01000000; break;
    case 0xE000EF00:
        if ((v & 0x1FF) < std::uint32_t(kIrqs)) pulseIrq(int(v & 0x1FF));
        break;
    default: break;
    }
}

} // namespace simc::stm32

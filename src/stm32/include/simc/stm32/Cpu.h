// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The ARM Cortex-M3 processor, written from the "ARMv7-M Architecture
// Reference Manual" and the "Cortex-M3 Technical Reference Manual": the
// instructions, the exceptions (NVIC), SysTick and the cycle counter. The
// chip around it is Machine.h.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace simc::stm32 {

using Cycle = std::uint64_t; // of the processor clock (HCLK)
constexpr Cycle kNever = ~Cycle(0);

// What the processor sees outside its flash and RAM.
class Bus {
public:
    virtual ~Bus() = default;
    // `size` in bytes: 1, 2 or 4. False: nothing lives at this address.
    virtual bool read(std::uint32_t address, int size, std::uint32_t& value) = 0;
    virtual bool write(std::uint32_t address, int size, std::uint32_t value) = 0;
    virtual void systemReset() = 0;
    virtual void sleep(bool deep) = 0;
    // Something with a `due` of the processor changed (SysTick).
    virtual void scheduleChanged() = 0;
};

class Cpu {
public:
    enum Exception { Reset = 1, Nmi = 2, HardFault = 3, MemManage = 4, BusFault = 5, UsageFault = 6, SvCall = 11,
                     DebugMonitor = 12, PendSv = 14, SysTick = 15, FirstIrq = 16 };
    static constexpr int kIrqs = 68;
    static constexpr std::uint32_t kFlashBase = 0x08000000, kRamBase = 0x20000000;

    explicit Cpu(Bus& bus) : bus_(bus) {}
    void setMemory(std::uint32_t flashBytes, std::uint32_t ramBytes);
    std::vector<std::uint8_t>& flash() { return flash_; }
    std::vector<std::uint8_t>& ram() { return ram_; }
    // After a change of the flash: looks at its instructions again.
    void flashChanged(std::uint32_t offset, std::uint32_t bytes);

    void reset(); // keeps the memories and the clock counter
    // Runs until the clock reaches `limit` (which setLimit() may move) or
    // something needs attention.
    void run(Cycle limit);
    void setLimit(Cycle limit) { limit_ = attention_ ? 0 : limit; wanted_ = limit; }
    bool lost() const { return lost_; } // the program broke: see faulted()
    int faulted() const { return faulted_; } // exception that broke it

    Cycle cycle = 0;

    // --- interrupts of the peripherals ---
    void setIrqLine(int irq, bool high); // a level, as the peripherals give it
    void pulseIrq(int irq);
    bool wakePending() const; // an interrupt that ends WFI
    void sendEvent() { event_ = true; }

    // --- SysTick, as something with an hour marked ---
    Cycle sysTickDue() const { return sysTickDue_; }
    void sysTickEvent();
    void holdSysTick(Cycle cycles); // the clock was stopped for this long

    // --- the registers of the processor itself (0xE000E000) ---
    std::uint32_t readSystem(std::uint32_t address);
    void writeSystem(std::uint32_t address, std::uint32_t value);

    // For tests and semihosting: BKPT. True: go on.
    std::function<bool(int number)> onBreakpoint;
    std::uint32_t reg(int n) const { return n == 15 ? pc_ : r_[size_t(n)]; }
    void setReg(int n, std::uint32_t v) { if (n == 15) pc_ = v & ~1u; else r_[size_t(n)] = v; }
    std::uint32_t xpsr() const;
    int exception() const { return ipsr_; }

    // Something changed that a waiting loop may be looking at.
    void changed() { ++changes_; }

private:
    struct Op {
        std::uint8_t kind = 0, d = 0, n = 0, m = 0;
        std::uint8_t s = 0;     // flags: 0 no, 1 yes, 2 only outside IT
        std::uint8_t shift = 0; // type; for a constant, what happens to C
        std::uint8_t amount = 0;
        std::uint8_t size = 2;  // bytes
        std::uint32_t imm = 0;
    };
    static Op decode(std::uint32_t address, std::uint16_t a, std::uint16_t b);
    static Op decode16(std::uint32_t address, std::uint16_t a);
    static Op decode32(std::uint32_t address, std::uint16_t a, std::uint16_t b);
    void execute(const Op& op);
    bool fetch(Op& op);

    template <typename T> std::uint32_t load(std::uint32_t address);
    template <typename T> void store(std::uint32_t address, std::uint32_t value);
    std::uint32_t loadSlow(std::uint32_t address, int size);
    void storeSlow(std::uint32_t address, int size, std::uint32_t value);
    void loadStore(const Op& op, std::uint32_t address);
    void loadMultiple(const Op& op);
    void storeMultiple(const Op& op);
    void dataProcessing(const Op& op, std::uint32_t operand, bool carry);
    std::uint32_t shifted(std::uint32_t v, int type, int amount, bool& carry) const;
    void setNz(std::uint32_t v) { n_ = v >> 31; z_ = v == 0; }
    std::uint32_t add(std::uint32_t a, std::uint32_t b, bool carry, bool flags);
    bool condition(int c) const;
    void branch(std::uint32_t target);
    void branchExchange(std::uint32_t target); // BX, and loads into PC
    void waitingLoop();
    std::uint32_t special(int number) const;
    void setSpecial(int number, std::uint32_t v, int mask);

    // --- exceptions ---
    void fault(int exception, std::uint32_t bits);
    void enter(int exception);
    void leave(std::uint32_t code);
    int priorityOf(int exception) const;
    int groupOf(int priority) const;
    int executionPriority() const;
    int nextException() const; // pending, able to run now; 0: none
    void look() { attention_ = true; limit_ = 0; }
    void useStack(bool process);

    Bus& bus_;
    std::vector<std::uint8_t> flash_, ram_;
    std::vector<Op> code_; // by half word of the flash

    std::array<std::uint32_t, 16> r_{};
    std::uint32_t pc_ = 0, next_ = 0;
    bool n_ = false, z_ = false, c_ = false, v_ = false, q_ = false;
    std::uint8_t it_ = 0;
    bool inIt_ = false;
    int ipsr_ = 0;
    std::uint32_t otherSp_ = 0; // the stack pointer not in use
    bool psp_ = false;          // the process stack is in use
    std::uint32_t control_ = 0, basepri_ = 0;
    bool primask_ = false, faultmask_ = false;
    std::uint32_t exclusive_ = 0;
    bool exclusiveOn_ = false;
    bool event_ = false;
    bool lost_ = false;
    int faulted_ = 0;
    bool aborted_ = false; // the instruction in progress took a fault

    Cycle limit_ = 0, wanted_ = 0;
    bool attention_ = false;

    // --- system registers ---
    std::uint32_t vtor_ = 0, aircr_ = 0, scr_ = 0, ccr_ = 0x200, shcsr_ = 0, cfsr_ = 0, hfsr_ = 0, bfar_ = 0;
    std::array<std::uint8_t, 16> systemPriority_{};
    std::array<std::uint8_t, kIrqs> irqPriority_{};
    std::array<bool, FirstIrq + kIrqs> pending_{}, active_{};
    std::array<bool, kIrqs> enabled_{}, line_{};
    std::uint32_t stCtrl_ = 0, stLoad_ = 0;
    Cycle stStart_ = 0; // when the counter had `stFrom_`
    std::uint32_t stFrom_ = 0;
    std::uint32_t stValue_ = 0; // while stopped
    bool stFlag_ = false;
    Cycle sysTickDue_ = kNever;
    std::uint32_t demcr_ = 0, dwtCtrl_ = 0;
    Cycle dwtZero_ = 0;
    std::uint32_t sysTickValue() const;
    std::uint32_t sysTickUnit() const { return stCtrl_ & 4 ? 1 : 8; }

    // A loop that changes nothing repeats itself until something happens:
    // these are the last ones seen (the state at the jump back).
    struct Loop {
        std::uint32_t pc = 1;
        std::uint64_t changes = 0;
        Cycle at = 0;
        std::array<std::uint32_t, 16> r{};
        std::uint8_t flags = 0;
    };
    std::array<Loop, 4> loops_;
    std::uint64_t changes_ = 0;
};

} // namespace simc::stm32

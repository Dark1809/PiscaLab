// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// A STM32F1 microcontroller: the processor (Cpu.h) and the peripherals,
// written from the reference manual RM0008 and the datasheets (docs/stm32.md).
// It knows nothing of the rest of the app: Stm32Backend.h connects it.
#pragma once

#include "simc/stm32/ChipData.h"
#include "simc/stm32/Cpu.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace simc::stm32 {

class Machine;

struct PinRef {
    int port = -1, bit = 0; // port 0 = GPIOA
    explicit operator bool() const { return port >= 0; }
    std::uint16_t mask() const { return std::uint16_t(1u << bit); }
    bool operator==(const PinRef& o) const { return port == o.port && bit == o.bit; }
};

// What the outside sees of a port.
struct PortState {
    std::uint16_t out = 0;      // pins the chip drives (an open drain at 1 is not one)
    std::uint16_t drive = 0;    // level it gives them (bits of the other pins: 0)
    std::uint16_t level = 0;    // level of each pin: what it drives, or what comes from outside
    std::uint16_t pullup = 0;   // inputs with the pull-up on
    std::uint16_t pulldown = 0;
};

// A part of the chip that reacts to registers, to time and to pins.
class Peripheral {
public:
    Peripheral(Machine& m, std::uint32_t base) : base(base), m_(m) {}
    virtual ~Peripheral() = default;
    virtual void reset() {}
    virtual std::uint32_t read(std::uint32_t offset) = 0; // of the word
    virtual void write(std::uint32_t offset, std::uint32_t value) = 0;
    // The value read only changes when something happens (an event, a pin, a
    // write), and reading it does nothing: a loop may wait for it asleep.
    virtual bool steady(std::uint32_t offset) const { return (void)offset, false; }
    virtual void event() {} // the clock reached `due`
    virtual void pinsChanged(int port, std::uint16_t changed, std::uint16_t level) {
        (void)port, (void)changed, (void)level;
    }
    // The clock of the chip is about to change, and has changed.
    virtual void beforeClock() {}
    virtual void afterClock() {}
    // The clocks stopped (STOP mode) for `cycles`.
    virtual void skip(Cycle cycles) {
        if (due != kNever) due += cycles;
    }
    virtual bool runsInStop() const { return false; }
    virtual void dmaReady(int channel) { (void)channel; } // this DMA channel was turned on
    virtual bool serialArrived() { return false; } // true: it will take the bytes

    std::uint32_t base;
    std::uint32_t bytes = 0x400;
    // RCC bit that gives it a clock: register 0x14 (AHB), 0x18 (APB2) or
    // 0x1C (APB1). 0: always on.
    std::uint32_t enableRegister = 0;
    int enableBit = 0;
    Cycle due = kNever;

protected:
    Machine& m_;
};

// Devices on the I2C hardware of the chip (it is always the master). `bus`: 1, 2.
class TwiBus {
public:
    virtual ~TwiBus() = default;
    virtual bool start(int bus, PinRef sda, PinRef scl, int address, bool read) = 0; // true: acknowledged
    virtual void write(int bus, std::uint8_t byte) = 0;
    virtual std::uint8_t read(int bus) = 0;
    virtual void stop(int bus) = 0;
};

class Machine final : private Bus {
public:
    explicit Machine(const ChipData& chip);
    ~Machine() override;
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    const ChipData& chip() const { return chip_; }
    Cpu& cpu() { return cpu_; }
    void loadFlash(const std::vector<std::uint8_t>& image);

    enum ResetCause : std::uint32_t { PinReset = 1u << 26, PowerOn = 1u << 27, Software = 1u << 28, Watchdog = 1u << 29,
                                      WindowWatchdog = 1u << 30, LowPower = 1u << 31 };
    void reset(std::uint32_t cause); // bits of RCC_CSR

    // Runs until this instant, in seconds. False: the program broke.
    bool run(double until);
    double seconds() const { return secondsAt(now()); }
    // The cycle of what is happening: a timer moves its pin at its own time,
    // which may fall in the middle of a longer instruction.
    Cycle now() const { return std::min(eventAt_, cpu_.cycle); }
    double frequency() const { return hz_; } // of the processor, now

    // --- pins ---
    static constexpr int kPorts = 5; // A..E
    const PortState& port(int index) const { return ports_[size_t(index)]; }
    // Level that comes from outside. `quiet`: where the pin already was, so
    // nothing in the chip sees a change.
    void setInput(PinRef pin, bool high, bool quiet = false);
    void setVoltage(PinRef pin, double volts) { volts_[size_t(pin.port)][size_t(pin.bit)] = volts; }
    double voltage(PinRef pin) const { return volts_[size_t(pin.port)][size_t(pin.bit)]; }
    void setSupply(double vdda) { vdda_ = vdda; }
    double vdda() const { return vdda_; }
    static PinRef parsePin(const std::string& name); // "PB1"
    // The chip drives its pins in another way. The first runs just before the
    // chip reads the new levels, so what it sets with setInput() counts.
    std::function<void(int port)> onDrive;
    std::function<void(int port, std::uint16_t changed)> onOutput;

    // --- serial ports and I2C ---
    std::function<void(int usart, std::uint8_t byte)> onSerial; // 1, 2, 3
    std::function<bool(int usart, std::uint8_t& byte)> nextSerial;
    void serialArrived(); // call it when nextSerial() has something new
    TwiBus* twi = nullptr;

    // --- for the peripherals ---
    void scheduleChanged() override;
    void irq(int number, bool high, int source = 0); // sources share a line
    void changed() { cpu_.changed(); }
    int function(const std::string& name);                   // its number: "TIM2_CH1"
    void drive(int function, bool driven, bool high);        // an output of a peripheral
    PinRef pinOf(int function) const;                        // where it is now; may be none
    bool pinLevel(PinRef pin) const { return pin && (ports_[size_t(pin.port)].level & pin.mask()); }

    int apbDivider(int bus) const { return apb_[size_t(bus - 1)]; }
    int timerDivider(int bus) const { return std::max(1, apbDivider(bus) / 2); }
    int adcDivider() const { return apb_[1] * adc_; }
    void setClocks(double hz, int apb1, int apb2, int adc);
    double secondsAt(Cycle c) const { return markSeconds_ + double(c - markCycle_) / hz_; }
    Cycle cycleAt(double seconds) const;

    std::uint32_t readMemory(std::uint32_t address, int size); // for the DMA
    void writeMemory(std::uint32_t address, int size, std::uint32_t value);
    // One transfer of a DMA channel (1..7). False: it is off or has finished.
    std::function<bool(int channel)> dma;
    std::function<std::uint32_t(int channel)> dmaPeripheral; // its address
    std::function<std::uint32_t(int channel)> dmaLeft;       // transfers it has to do
    void dmaReady(int channel);
    // Trigger outputs of the timers, for each other and for the ADC.
    std::vector<std::function<void(int timer, bool high)>> triggerListeners;
    void trigger(int timer, bool high);
    std::function<void(int event)> adcTrigger; // 10*timer + channel, 10*timer: TRGO, 1000 + EXTI line
    bool adcListens = false;
    std::function<void(int line)> extiLine; // 17: the alarm of the RTC

    void setRemap(std::uint32_t mapr);
    void gpioChanged(int port, bool quiet = false);
    struct PortRegisters {
        std::array<std::uint32_t, 2> config{0x44444444, 0x44444444}; // CRL, CRH
        std::uint32_t odr = 0, lock = 0;
        bool locked = false;
    };
    std::array<PortRegisters, kPorts> gpio;

    std::array<std::uint32_t, 3> clockEnable{0x14, 0, 0}; // AHB, APB2, APB1
    void resetPeripherals(std::uint32_t enableRegister, std::uint32_t bits);
    void askReset(std::uint32_t cause) { resetCause_ |= cause; cpu_.setLimit(0); }
    std::uint32_t resetFlags = 0; // RCC_CSR
    bool standby = false; // PWR_CR: what the deep sleep is
    std::function<void()> onWake; // from STOP: the clock went back to the HSI
    void standbyWake(); // from the deepest sleep the chip starts again
    std::function<void()> onStandbyWake;
    bool powered = false; // this reset() is the supply coming up
    std::array<std::uint16_t, 11> backup{}; // BKP_DR1..10

private:
    bool read(std::uint32_t address, int size, std::uint32_t& value) override;
    bool write(std::uint32_t address, int size, std::uint32_t value) override;
    void systemReset() override { askReset(Software); }
    void sleep(bool deep) override;
    void wake();
    Peripheral* at(std::uint32_t address) const;
    bool clocked(const Peripheral& p) const;
    void serviceEvents();
    void updateRoutes();
    void addPeripherals();

    ChipData chip_;
    Cpu cpu_;
    std::vector<std::unique_ptr<Peripheral>> parts_;
    std::array<Peripheral*, 256> page_{}; // by 1 KB from 0x40000000

    double hz_ = 8e6;
    Cycle markCycle_ = 0;
    double markSeconds_ = 0;
    double until_ = 0;
    std::array<int, 2> apb_{1, 1};
    int adc_ = 2;

    Cycle nextDue_ = kNever, eventAt_ = kNever;
    bool sleeping_ = false, deep_ = false;
    Cycle sleptAt_ = 0;
    std::uint32_t resetCause_ = 0;
    std::array<std::uint32_t, Cpu::kIrqs> irqSources_{};

    std::array<PortState, kPorts> ports_{};
    std::array<std::uint16_t, kPorts> external_{}, updating_{};
    std::array<std::array<double, 16>, kPorts> volts_{};
    double vdda_ = 3.3;

    struct Function {
        std::string name;
        bool driven = false, high = false;
        PinRef pin;
    };
    std::vector<Function> functions_;
    std::map<std::string, int> functionIds_;
    std::array<std::array<std::vector<int>, 16>, kPorts> onPin_;
    std::uint32_t mapr_ = 0;
};

// Each one adds what the chip has.
using Parts = std::vector<std::pair<std::string, std::unique_ptr<Peripheral>>>;
void addGpio(Machine& m, Parts& to);
void addTimers(Machine& m, Parts& to);
void addSerial(Machine& m, Parts& to);
void addI2c(Machine& m, Parts& to);
void addAnalog(Machine& m, Parts& to);
void addDma(Machine& m, Parts& to);
void addSystem(Machine& m, Parts& to);

} // namespace simc::stm32

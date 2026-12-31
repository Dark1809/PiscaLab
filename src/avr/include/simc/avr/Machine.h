// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The AVR microcontroller, written from the "AVR Instruction Set Manual" and
// the datasheets of the chips (docs/avr.md). It knows nothing of the rest of
// the app: AvrBackend.h connects it.
#pragma once

#include "simc/avr/ChipData.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace simc::avr {

using Cycle = std::uint64_t;
constexpr Cycle kNever = ~Cycle(0);

class Machine;

// A part of the chip that reacts to registers, to time and to pins.
class Peripheral {
public:
    explicit Peripheral(Machine& m) : m_(m) {}
    virtual ~Peripheral() = default;
    virtual void reset() {}
    // The registers it asked for with Machine::hook(). The memory holds the
    // stored value: `write` must store.
    virtual std::uint8_t read(int address);
    virtual void write(int address, std::uint8_t value);
    // Called when the clock reaches `due`.
    virtual void event() {}
    // Pins of a port changed level.
    virtual void pinsChanged(int port, std::uint8_t changed, std::uint8_t level) {
        (void)port, (void)changed, (void)level;
    }
    // The same after a quiet setInput(): nothing moved, look at the levels.
    virtual void pinsSettled() {}
    virtual void interruptEntered(int irq) { (void)irq; }
    // The I/O clock stopped (deep sleep) for `cycles`: move every instant.
    virtual void skip(Cycle cycles) {
        if (due != kNever) due += cycles;
    }
    // The frequency of the chip is `ratio` times what it was. Whoever measures
    // real time, and not cycles, moves its instants (see stretch()).
    virtual void clockChanged(double ratio) { (void)ratio; }
    // Goes on while the I/O clock is stopped (watchdog, clock crystal).
    virtual bool runsInDeepSleep() const { return false; }

    Cycle due = kNever;

protected:
    // The same instant of `due`, in cycles of the new frequency.
    void stretch(double ratio);
    Machine& m_;
};

struct PinRef {
    int port = -1, bit = 0; // port 0 = PORTA
    explicit operator bool() const { return port >= 0; }
    std::uint8_t mask() const { return std::uint8_t(1u << bit); }
};

// What the outside sees of an I/O port.
struct PortState {
    bool exists = false;
    std::uint8_t out = 0;    // pins the chip drives
    std::uint8_t drive = 0;  // level it gives them (bits of the other pins: ignore)
    std::uint8_t level = 0;  // level of each pin: what it drives, or what comes from outside
    std::uint8_t pullup = 0; // inputs with the pull-up on
};

// What the I2C hardware of the chip finds on its wires when it is the master.
class TwiBus {
public:
    virtual ~TwiBus() = default;
    virtual bool start(int address, bool read) = 0; // true: acknowledged
    virtual bool write(std::uint8_t byte) = 0; // true: acknowledged
    virtual std::uint8_t read(bool acknowledge) = 0;
    virtual void stop() = 0;
    // A start without a stop before it.
    virtual void startAgain() {}
    // Another chip holds the clock at 0, or (before the first start) is the
    // master of the wires: the next step waits.
    virtual bool waits(bool /*firstStart*/) { return false; }
};

// The I2C hardware of the chip as others on the wires see it: the slave.
class TwiSlave {
public:
    virtual ~TwiSlave() = default;
    virtual bool called(int address, bool read) = 0; // true: it is this one
    virtual bool receive(std::uint8_t byte) = 0;     // true: acknowledged
    virtual std::uint8_t send(bool acknowledged) = 0;
    virtual void stopped() = 0;       // a stop, or another start
    virtual bool holds() const = 0;   // its program still has to answer
    virtual bool isMaster() const = 0;
};

// One byte on the SPI wires, as the master sends it. The bytes of SpiBus and
// SpiSlave are in the order of the wire: the first bit is the top one.
struct SpiFrame {
    bool sampleFalling = false; // the bits are read where SCK goes down (modes 1 and 2)
    double bitTime = 0.0;       // seconds
};

// What the SPI hardware finds on its wires when it is the master. A byte comes
// while another goes, so what comes is known when it starts.
class SpiBus {
public:
    virtual ~SpiBus() = default;
    virtual std::optional<std::uint8_t> begin(const SpiFrame& frame) = 0; // none: nobody drives MISO
    virtual void end(std::uint8_t sent) = 0;
};

// The SPI hardware of the chip as a master sees it.
class SpiSlave {
public:
    virtual ~SpiSlave() = default;
    virtual bool listens() const = 0; // it is on, as a slave
    virtual std::optional<std::uint8_t> begin(const SpiFrame& frame) = 0; // none: MISO is not an output
    virtual void end(std::uint8_t byte) = 0;
};

class Machine {
public:
    // `oscillator`: what comes from the crystal or from the internal oscillator.
    // `divideBy8`: the CKDIV8 fuse, on the chips with CLKPR.
    Machine(const ChipData& chip, double oscillator, bool divideBy8 = false);
    ~Machine();
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    const ChipData& chip() const { return chip_; }
    double frequency() const { return frequency_; } // of the CPU, now
    // The program divides the clock (CLKPR). run() returns early, for the
    // caller to count what is left in the new cycles.
    void setClockDivider(int divider);
    int startDivider() const { return divideBy8_ ? 8 : 1; }
    // Seconds since the start, whatever the frequency was on the way.
    double seconds(Cycle at) const { return baseTime_ + (double(at) - double(baseCycle_)) / frequency_; }

    void loadFlash(const std::vector<std::uint8_t>& image);
    void loadEeprom(const std::vector<std::uint8_t>& image);
    enum class Reset { PowerOn = 1, External = 2, BrownOut = 4, Watchdog = 8 }; // bits of MCUSR
    void reset(Reset cause);

    // Runs whole instructions until the clock reaches `until`. False when the
    // program left its own code (a broken program, or one of another chip).
    bool run(Cycle until);
    Cycle cycle() const { return cycle_; }
    // The instant of what is happening: a timer moves its pin at its own
    // time, which may fall in the middle of a longer instruction.
    Cycle now() const { return std::min(eventAt_, cycle_); }
    // The instant of a level that setInput() brings: the end of the last run(),
    // which the last instruction may have passed by some cycles.
    Cycle inputAt() const { return std::min(until_, cycle_); }
    bool step(); // one instruction or interrupt entry (tests)
    std::uint32_t pc() const { return pc_; } // in words
    void jumpTo(std::uint32_t word) { pc_ = word & pcMask_; } // tests
    std::uint8_t sreg() const { return sreg_; }
    std::uint8_t memory(int address) const { return data_[size_t(address)]; }
    std::uint8_t readData(int address);
    void writeData(int address, std::uint8_t value);

    // --- pins ---
    static constexpr int kPorts = 12; // A..L
    const PortState& port(int index) const { return ports_[size_t(index)].state; }
    // Level that comes from outside. `quiet`: where the pin already was, so
    // nothing in the chip sees a change.
    void setInput(PinRef pin, bool high, bool quiet = false);
    void setVoltage(PinRef pin, double volts);
    void setSupply(double vcc, double aref);
    double voltage(PinRef pin) const;
    double vcc() const { return vcc_; }
    double aref() const { return aref_; }
    PinRef pinOf(const std::string& function) const; // "OC1A"
    static PinRef parsePin(const std::string& name); // "PB1"
    // The chip drives its pins in another way. The first runs just before the
    // chip reads the new levels, so what it sets with setInput() counts.
    std::function<void(int port)> onDrive;
    std::function<void(int port, std::uint8_t changed)> onOutput;

    // --- serial port and I2C ---
    std::function<void(int usart, std::uint8_t byte)> onSerial;
    // Bytes for the chip: is there one, and take it.
    std::function<bool(int usart)> serialWaiting;
    std::function<bool(int usart, std::uint8_t& byte)> nextSerial;
    std::function<void()> serialArrived; // call it when serialWaiting() changed
    TwiBus* twi = nullptr;
    TwiSlave* twiSlave = nullptr; // set by the chip; null without this hardware

    SpiBus* spi = nullptr;
    SpiSlave* spiSlave = nullptr; // as twiSlave

    // --- for the peripherals ---
    void hook(int address, Peripheral* p); // address < 0: ignored
    std::uint8_t& data(int address) { return data_[size_t(address)]; }
    void scheduleChanged(); // a `due` changed

    struct Irq {
        int vector = 0;
        std::uint8_t* flag = nullptr; // byte with the flag, and the mask in it
        std::uint8_t flagMask = 0;
        std::uint8_t* enable = nullptr;
        std::uint8_t enableMask = 0;
        bool clears = true; // the flag goes down when the routine starts
        Peripheral* owner = nullptr;
    };
    // Returns the number of the interrupt, or -1 when the chip lacks it.
    int addIrq(const std::string& vector, int flagReg, int flagBit, int enableReg, int enableBit, bool clears,
               Peripheral* owner);
    int addIrq(const std::string& vector, std::uint8_t* flag, std::uint8_t flagMask, int enableReg, int enableBit,
               Peripheral* owner);
    void raise(int irq);          // sets the flag
    void clearFlag(int irq);
    bool enabled(int irq) const;  // its own enable bit
    bool flagged(int irq) const;
    void irqChanged() { irqDirty_ = attention_ = true; }
    // Whoever starts something when a flag goes up (the ADC).
    std::function<void(int irq)> onRaise;
    std::function<void()> captureFromComparator; // input capture of Timer1
    std::function<void(bool on)> watchTimers;    // the ADC waits for one of their flags
    std::function<void()> onAdcSleep; // sleep mode "ADC noise reduction"
    std::function<void()> onWatchdogReset; // the WDR instruction
    int irqNumber(const std::string& vector) const; // -1: none

    // A peripheral takes a pin over. `force`: also its direction.
    enum class Force { No, Output, Input };
    void overridePin(PinRef pin, bool on, bool high = false, Force force = Force::No);
    bool pinLevel(PinRef pin) const;

    void stopCpuFor(int cycles) { cycle_ += Cycle(cycles); }
    void askReset() { resetAsked_ = attention_ = true; } // from the watchdog
    void sleep();
    std::function<void()> voltagesChanged; // after setVoltage(), for the comparator
    // Registers where writing 1 clears a flag, or that act on the bits
    // written: SBI touches only its bit on the newer chips.
    void markStrobe(int address);
    std::uint8_t* eeprom() { return eeprom_.data(); }

private:
    struct Op {
        std::uint8_t kind, d, r, pad;
        std::int32_t k;
    };
    struct Port {
        PortState state;
        int pinReg = -1, ddrReg = -1, portReg = -1;
        std::uint8_t external = 0;           // levels from outside
        std::uint8_t taken = 0, takenHigh = 0; // by a peripheral
        std::uint8_t forcedOut = 0, forcedIn = 0;
    };
    class PortRegisters;
    friend class PortRegisters;

    static Op decode(std::uint16_t a, std::uint16_t b, const ChipData& chip);
    void execute();
    void serviceEvents();
    void findPending();
    void enter(int irq);
    void updatePort(int index, bool quiet = false);
    std::uint8_t load(int address);
    void store(int address, std::uint8_t value);
    void push(std::uint8_t v);
    std::uint8_t pop();
    void pushPc();
    void popPc();
    void skipNext();
    void setBit(int address, int bit, bool on);

    ChipData chip_;
    double oscillator_, frequency_;
    bool divideBy8_ = false;
    bool clockMoved_ = false;   // run() has to return
    double baseTime_ = 0.0;     // when the frequency last changed
    Cycle baseCycle_ = 0;
    std::vector<std::uint8_t> data_;
    std::vector<Peripheral*> hooks_; // by address, nullptr: plain memory
    std::vector<std::uint8_t> strobe_;
    std::vector<std::uint8_t> flash_, eeprom_;
    std::vector<Op> code_;
    std::uint32_t pcMask_ = 0, codeEnd_ = 0;
    int spl_ = -1, sph_ = -1, sregAddr_ = -1, rampz_ = -1, eind_ = -1, spmcsr_ = -1, mcusr_ = -1;
    bool wide_ = false; // 3 bytes of return address

    std::uint32_t pc_ = 0;
    std::uint8_t sreg_ = 0;
    Cycle cycle_ = 0;
    Cycle nextDue_ = kNever;
    Cycle eventAt_ = kNever;
    Cycle until_ = 0; // of the last run()
    bool attention_ = false; // interrupts to look at
    bool irqDirty_ = false;
    bool hold_ = false; // the instruction after SEI and RETI always runs
    int pending_ = -1;
    bool sleeping_ = false, deepSleep_ = false;
    Cycle sleptAt_ = 0;
    bool lost_ = false;
    bool resetAsked_ = false;
    int sleepReg_ = -1, sleepEnable_ = -1, sleepBits_[3] = {-1, -1, -1};
    int pudReg_ = -1, pudBit_ = -1;

    std::vector<Irq> irqs_;
    std::vector<std::string> irqNames_;
    std::array<Port, kPorts> ports_;
    std::array<std::array<double, 8>, kPorts> volts_{};
    double vcc_ = 5.0, aref_ = 5.0;
    std::vector<std::unique_ptr<Peripheral>> parts_;
    Peripheral* portRegisters_ = nullptr;
    std::array<bool, kPorts> updating_{};

    friend class Peripheral;
};

// Each adds what the chip has (its registers tell).
std::vector<std::unique_ptr<Peripheral>> makeTimers(Machine& m);
std::vector<std::unique_ptr<Peripheral>> makePinInterrupts(Machine& m);
std::vector<std::unique_ptr<Peripheral>> makeSerial(Machine& m);
std::vector<std::unique_ptr<Peripheral>> makeAnalog(Machine& m);
std::vector<std::unique_ptr<Peripheral>> makeSystem(Machine& m);

} // namespace simc::avr

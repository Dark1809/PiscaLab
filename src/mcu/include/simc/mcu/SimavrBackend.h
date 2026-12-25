// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// ATmega328P backend (as on Uno/Nano-style boards) built on simavr.
#pragma once
#include "simc/mcu/McuBackend.h"
#include <array>
#include <deque>
#include <map>

struct avr_t;
struct avr_irq_t;

namespace simc::mcu {

class SimavrBackend : public McuBackend {
public:
    // `chip`: a simavr core name ("atmega328p", "attiny85", "atmega2560"...).
    explicit SimavrBackend(uint32_t frequency = 16000000, std::string chip = "atmega328p");
    ~SimavrBackend() override;

    bool load(const std::string& path, std::string& error) override;
    void reset() override;
    bool runFor(double seconds) override;
    double time() const override;
    std::vector<PinState> pins() const override;
    void serialWrite(const std::string& data) override;
    std::string serialRead() override;
    void setInput(const std::string& pin, bool high) override;
    void settleInput(const std::string& pin, bool high) override;
    void setAnalog(int channel, double volts) override;
    void setSupply(double vcc, double aref) override;
    void watchPins(const std::vector<std::string>& names) override;
    void setI2cDevices(const std::vector<I2cDevice>& devices) override;
    void holdInput(const std::string& pin, std::optional<bool> high) override;

private:
    void destroy();
    bool create(std::string& error);
    void feedUart();
    void repeatLowLevelInterrupts();
    static void onUartOutput(avr_irq_t*, uint32_t value, void* self);
    static void onXon(avr_irq_t*, uint32_t, void* self);
    static void onXoff(avr_irq_t*, uint32_t, void* self);
    static void onPin(avr_irq_t*, uint32_t value, void* port);
    static void onDirection(avr_irq_t*, uint32_t value, void* port);
    static void onPortRegister(avr_irq_t*, uint32_t value, void* port);
    static void onTwi(avr_irq_t*, uint32_t value, void* self);

    uint32_t freq_;
    std::string chip_;
    uint64_t targetCycle_ = 0; // runFor() keeps an exact total, without drift
    avr_t* avr_ = nullptr;
    avr_irq_t* uartIn_ = nullptr;
    std::vector<uint8_t> flash_;
    std::vector<char> ports_; // I/O ports of the core: 'A'..'L'
    // Level of each pin of a port as the chip drives it, and how it moved in
    // the last step. The PORT register is not enough: the timers (PWM) drive
    // their pins without writing to it.
    struct PinTrace {
        bool high = false;
        uint64_t since = 0;      // cycle of the last change
        uint64_t highCycles = 0; // cycles at 1 in this step, up to `since`
        int edges = 0;           // changes in this step
    };
    struct PortEdges {
        SimavrBackend* owner = nullptr;
        char name = 0;
        std::array<PinTrace, 8> pins{};
        std::array<int, 8> watch{-1, -1, -1, -1, -1, -1, -1, -1}; // index in watchPins()
        uint8_t ddr = 0, port = 0; // registers, as last written
        // Looking an IRQ up asks every part of the chip, too slow for each step.
        std::array<avr_irq_t*, 8> irq{};
    };
    std::map<char, PortEdges> edges_; // map: the callbacks keep addresses
    std::array<avr_irq_t*, 16> adc_{};
    uint64_t stepStart_ = 0;
    std::deque<uint8_t> rx_;
    std::string tx_;
    bool xon_ = false;
    bool feeding_ = false;

    // --- I2C ---
    std::vector<std::string> watched_;
    std::map<std::string, bool> held_; // inputs that a device being read drives
    void pinEvent(int watch, bool high);
    std::vector<I2cDevice> devices_;
    int deviceAt(const std::string& sda, const std::string& scl, int address);
    std::string twiSda_, twiScl_; // pins of the I2C hardware, or empty
    avr_irq_t* twiIn_ = nullptr;
    int twiDevice_ = -1;
    // Many libraries move the two wires with plain pin writes (the ATtiny has
    // no I2C hardware at all). One of these follows each pair of wires.
    struct Wires {
        std::string sda, scl;
        bool crossed = false; // only listens, to notice that the two wires are swapped
        bool sdaLevel = true, sclLevel = true; // as the chip leaves them
        bool answering = false;                // the device holds SDA at 0
        enum class State { Idle, Address, Write, Read } state = State::Idle;
        int bit = 0;
        uint8_t shift = 0;
        int device = -1;
        bool started = false; // the next byte is the first of a message
        bool last = false;    // the master did not acknowledge: stop sending
    };
    std::vector<Wires> wires_;
    bool line(const std::string& pin) const; // level the chip gives an I2C wire
    void followWires();
    void follow(Wires& w, bool sda, bool scl);
    void driveWires(); // what the chip reads on the wires
    void setUpFast();  // applies watched_ and devices_ to the simulator
    bool isWire(const std::string& pin) const;
};

} // namespace simc::mcu

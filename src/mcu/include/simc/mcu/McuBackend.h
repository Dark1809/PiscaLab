// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Common interface for every microcontroller backend.
// To support a new chip, derive a class from McuBackend. The UI only knows
// this interface, never the emulator underneath (simavr, Renode, ...).
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace simc::mcu {

struct PinState {
    std::string name;
    bool output;  // configured as output?
    bool high;    // current logic level (outputs) or pull-up on (inputs)
    bool pullup = false; // input with the internal pull-up on
    bool pulldown = false; // input with the internal pull-down on
    // Average level (0..1) of an output during the last step, when it moved
    // inside the step (fast PWM) or is analog (DAC); -1: just `high`.
    double level = -1.0;
    // Seconds into the last step at which an output took its present level;
    // 0 when it did not move or the simulator of the chip cannot tell.
    double edge = 0.0;
};

// A change of an output pin, for what listens to pins much faster than the
// step (an LCD takes a command in a microsecond).
struct PinEvent {
    int pin;   // index in the list given to watchPins()
    bool high;
    double at = 0.0; // seconds into the last step (0 when the simulator cannot tell)
};

// Pins with which the program reads a device faster than the step (indexes in
// the list given to watchPins()): with both high the device answers.
struct PinRead {
    int rw, enable;
};

// A device on an I2C bus of the circuit: it answers to `address` (7 bits)
// when the program uses these two pins, and a read gets `readValue`.
struct I2cDevice {
    std::string sda, scl;
    int address = 0;
    std::uint8_t readValue = 0;
    bool operator==(const I2cDevice& o) const {
        return sda == o.sda && scl == o.scl && address == o.address && readValue == o.readValue;
    }
};

// What the program wrote to a device. A message longer than the step comes in
// pieces: only the first has `start`.
struct I2cMessage {
    int device = -1; // index in the list given to setI2cDevices()
    bool start = false;
    std::vector<std::uint8_t> bytes;
};

// An address the program called and nobody answered.
struct I2cMiss {
    std::string sda, scl;
    int address = 0;
    bool operator<(const I2cMiss& o) const {
        return std::tie(sda, scl, address) < std::tie(o.sda, o.scl, o.address);
    }
};

class McuBackend {
public:
    virtual ~McuBackend() = default;

    virtual bool load(const std::string& path, std::string& error) = 0;
    virtual void reset() = 0;
    // Advances simulated time. Returns false if the CPU stopped or crashed.
    virtual bool runFor(double seconds) = 0;
    virtual double time() const = 0;

    // Port pins by chip name ("PB5"), outputs and inputs.
    virtual std::vector<PinState> pins() const = 0;

    // Level the circuit puts on an input pin.
    virtual void setInput(const std::string& pin, bool high) = 0;
    // The same, for the first level known after the program turned on the
    // internal pull resistor: where the pin already was, not a movement, so
    // it asks for no pin interrupt.
    virtual void settleInput(const std::string& pin, bool high) { setInput(pin, high); }
    // Voltage on an analog input, in volts. `channel` is the number the
    // chip table gives the pin (ADC channel on AVR, GPIO on the ESP32).
    virtual void setAnalog(int channel, double volts) = 0;
    // Supply and ADC reference voltages, in volts.
    virtual void setSupply(double vcc, double aref) = 0;

    virtual void serialWrite(const std::string& data) = 0;  // PC -> MCU
    virtual std::string serialRead() = 0;                   // MCU -> PC

    // Colour (0xRRGGBB) last sent to an addressable RGB LED (WS2812) on
    // `pin`; -1 when none was sent or the simulator of the chip cannot tell.
    virtual int ledColour(const std::string&) const { return -1; }
    // The program turned on the Wi-Fi or Bluetooth of a chip that is
    // simulated without a radio: it stops there.
    virtual bool needsRadio() const { return false; }

    // Fast signals. The lists stay through reset(). pinEvents() and
    // i2cMessages() are what happened in the last runFor(), in order.
    virtual void watchPins(const std::vector<std::string>&) {}
    virtual const std::vector<PinEvent>& pinEvents() const { return pinEvents_; }
    // `ask` is called inside runFor(), as soon as a read begins and when it
    // ends: pinEvents() has everything up to there, and holdInput() then gives
    // the levels that the very next instructions read.
    virtual void setReads(const std::vector<PinRead>& reads, std::function<void()> ask) {
        reads_ = reads;
        active_.assign(reads.size(), false);
        ask_ = std::move(ask);
    }
    // A level put on an input pin by a device being read; none: let go.
    virtual void holdInput(const std::string&, std::optional<bool>) {}
    // False when the simulator of the chip is an old one that cannot ask.
    virtual bool canAsk() const { return true; }
    virtual void setI2cDevices(const std::vector<I2cDevice>&) {}
    virtual const std::vector<I2cMessage>& i2cMessages() const { return i2cMessages_; }
    // Since the program started.
    const std::set<I2cMiss>& i2cMisses() const { return i2cMisses_; }
    // False when the simulator of the chip is an old one without them.
    virtual bool hasFastSignals() const { return true; }

protected:
    std::vector<PinRead> reads_;
    std::vector<bool> active_; // per read: it is going on
    std::function<void()> ask_;
    std::vector<PinEvent> pinEvents_;
    std::vector<I2cMessage> i2cMessages_;
    std::set<I2cMiss> i2cMisses_;
    // Adds bytes to the message of the device.
    void i2cBytes(int device, bool start, const std::uint8_t* bytes, std::size_t count) {
        if (start || i2cMessages_.empty() || i2cMessages_.back().device != device) i2cMessages_.push_back({device, start, {}});
        auto& to = i2cMessages_.back().bytes;
        to.insert(to.end(), bytes, bytes + count);
    }
};

} // namespace simc::mcu

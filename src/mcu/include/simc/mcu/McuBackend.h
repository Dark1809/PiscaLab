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
// this interface, never the simulator underneath.
#pragma once
#include "simc/core/ChipMemory.h"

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
    int burst = -1;  // not a pin: this one of spiBursts() came now
};

// Bits that an SPI controller of the chip sent in one go, instead of every
// change of its two pins: the first one in the top bit of the first byte.
struct SpiBurst {
    int clock = -1, data = -1; // as PinEvent::pin; -1: a pin that is not watched
    int count = 0;
    std::vector<std::uint8_t> bytes;
};

// Pins with which the program reads a device faster than the step (indexes in
// the list given to watchPins()): with both high the device answers.
struct PinRead {
    int rw, enable;
};

// A device that answers what the program asks, byte by byte (a sensor, a
// memory), inside the run of the chip.
class I2cResponder {
public:
    virtual ~I2cResponder() = default;
    virtual bool called(bool /*read*/) { return true; } // false: busy, no acknowledge
    virtual bool write(std::uint8_t byte) = 0;              // true: acknowledged
    virtual std::uint8_t read() = 0;
    virtual void stopped() {} // a stop, or another start
};

// A device on an I2C bus of the circuit: it answers to `address` (7 bits)
// when the program uses these two pins. A read gets what `responder` says or,
// without one, always `readValue`.
struct I2cDevice {
    std::string sda, scl;
    int address = 0;
    std::uint8_t readValue = 0;
    I2cResponder* responder = nullptr;
    bool operator==(const I2cDevice& o) const {
        return sda == o.sda && scl == o.scl && address == o.address && readValue == o.readValue && responder == o.responder;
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

// A device on the SPI wires that answers (an SD card). Bytes in the order of
// the wire: the first bit is the top one.
class SpiResponder {
public:
    virtual ~SpiResponder() = default;
    virtual bool selected() const = 0;     // by the voltage of its CS
    virtual std::uint8_t offer() = 0;      // what it sends while the next byte comes
    virtual void take(std::uint8_t byte) = 0;
    virtual void released() {}             // a byte passed with its CS high
};

class McuBackend;

// Who is on the wires of the SPI hardware of a chip: a device or another chip.
struct SpiPartner {
    SpiResponder* device = nullptr;
    McuBackend* chip = nullptr;
    std::string select;         // pin of the master on its select wire, or empty
    std::string mosi, miso, sck; // and on the others (some chips choose their pins)
    bool hears = true;          // MOSI goes to it
    bool answers = true;        // and its MISO comes back
};

// Another chip on the I2C wires, and the pins of this one there.
struct I2cPeer {
    McuBackend* chip = nullptr;
    std::string sda, scl;
};

class McuBackend {
public:
    // Before another chip hears or answers something, it gets to that instant
    // (seconds into the step) with this.
    using Meet = std::function<void(McuBackend&, double at)>;

    virtual ~McuBackend() = default;

    virtual bool load(const std::string& path, std::string& error) = 0;
    virtual void reset() = 0;
    // What an earlier run left in the memory that lasts without power: given
    // before load(). memory() is what this one leaves, with nothing in it
    // when the program wrote nothing.
    void setMemory(ChipMemory kept) { kept_ = std::move(kept); }
    virtual ChipMemory memory() const { return {}; }
    // Whether the program can read back what it writes there.
    virtual bool keepsMemory() const { return true; }
    // Advances simulated time. Returns false if the CPU stopped or crashed.
    virtual bool runFor(double seconds) = 0;
    virtual double time() const = 0;
    // The same in pieces, so that chips that talk to each other go side by side:
    // beginStep(), then runMore() as often as wanted. The instants of pinEvents()
    // and pins() are then those of the whole. False: only runFor().
    virtual bool beginStep() { return false; }
    virtual bool runMore(double) { return false; }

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
    // The same for any pin, by name: the analog comparator uses some that are
    // not ADC channels.
    virtual void setPinVoltage(const std::string&, double) {}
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
    const std::vector<SpiBurst>& spiBursts() const { return spiBursts_; }
    // False when the simulator of the chip is an old one whose SPI does not
    // reach the pins.
    virtual bool hasSpi() const { return true; }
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
    // Chips on the same I2C wires, which may call each other. Only the I2C
    // hardware takes part: i2cPins() tells its SDA and SCL, or two empty names.
    virtual std::pair<std::string, std::string> i2cPins() const { return {}; }
    virtual void setI2cPeers(const std::vector<I2cPeer>&, Meet) {}
    // The same hardware as a slave, byte by byte, for a master of another kind.
    virtual bool i2cHolds(bool /*toStart*/) const { return false; } // its program still has to answer, or it leads
    virtual bool i2cCalled(int /*address*/, bool /*read*/) { return false; } // true: it is this one
    virtual bool i2cReceive(std::uint8_t) { return false; }
    virtual std::uint8_t i2cSend(bool /*acknowledged*/) { return 0xFF; }
    virtual void i2cStopped() {}
    // The SPI hardware of the chip, byte by byte.
    struct SpiPins {
        std::string mosi, miso, sck, ss; // empty without this hardware
    };
    virtual SpiPins spiPins() const { return {}; }
    virtual bool anySpiPins() const { return false; } // the program chooses them
    virtual void setSpiPartners(const std::vector<SpiPartner>&, Meet) {}
    virtual bool leadsSpi() const { return false; } // it is the master now
    // As a slave, for a master of another kind.
    virtual bool spiListens() const { return false; }
    virtual bool spiSelected() const { return false; } // by its own select pin
    virtual std::optional<std::uint8_t> spiBegin(bool /*sampleFalling*/, double /*bitTime*/) { return std::nullopt; }
    virtual void spiEnd(std::uint8_t) {}
    // It runs a whole step at once: what it exchanges with other chips gets
    // there one step later, at the right distances.
    virtual bool wholeSteps() const { return false; }
    // For those: a level that an input takes inside the next run.
    virtual void inputAt(const std::string&, bool /*high*/, double /*at*/) {}
    // False when the simulator of the chip is an old one that neither shows its
    // serial port on the pins nor lets a device answer.
    virtual bool talksOnWires() const { return true; }
    // Since the program started.
    const std::set<I2cMiss>& i2cMisses() const { return i2cMisses_; }
    // Pins on a keypad, and the pairs that its keys join now. Programs move one
    // of them and read another in the next instructions, so these pins follow
    // the outputs and the pull resistors of the chip at once; setInput() only
    // counts where nothing drives or pulls them.
    using Contacts = std::vector<std::pair<std::string, std::string>>;
    virtual void setContacts(const std::vector<std::string>& /*pins*/, const Contacts& /*closed*/) {}
    // False when the simulator of the chip is an old one without contacts.
    virtual bool canScan() const { return true; }
    // False when the simulator of the chip is an old one without them.
    virtual bool hasFastSignals() const { return true; }

protected:
    std::vector<PinRead> reads_;
    std::vector<bool> active_; // per read: it is going on
    std::function<void()> ask_;
    ChipMemory kept_;
    std::vector<PinEvent> pinEvents_;
    std::vector<SpiBurst> spiBursts_;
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

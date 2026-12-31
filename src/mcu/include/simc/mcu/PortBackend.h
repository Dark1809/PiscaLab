// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// What the simulators that run inside the app (AVR, STM32) have in common:
// the pins, their levels during a step, the serial monitor and the I2C bus
// followed on plain pins. A chip gives its ports and its clock.
#pragma once

#include "simc/mcu/McuBackend.h"

#include <array>
#include <deque>
#include <map>

namespace simc::mcu {

class PortBackend : public McuBackend {
public:
    bool runFor(double seconds) final;
    bool beginStep() final;
    bool runMore(double seconds) final { return ready() && advance(seconds); }
    std::vector<PinState> pins() const final;
    void setInput(const std::string& pin, bool high) final;
    void settleInput(const std::string& pin, bool high) final;
    void setPinVoltage(const std::string& pin, double volts) final;
    void serialWrite(const std::string& data) final;
    std::string serialRead() final;
    void watchPins(const std::vector<std::string>& names) final;
    void setI2cDevices(const std::vector<I2cDevice>& devices) final;
    void holdInput(const std::string& pin, std::optional<bool> high) final;
    void setContacts(const std::vector<std::string>& pins, const Contacts& closed) final;

protected:
    static constexpr int kPorts = 16; // the most a chip may have
    static constexpr int kBits = 16;

    struct Pin { // of a port; none when `port` is negative
        int port = -1, bit = 0;
        explicit operator bool() const { return port >= 0; }
        std::uint16_t mask() const { return std::uint16_t(1u << bit); }
        bool operator==(const Pin& o) const { return port == o.port && bit == o.bit; }
    };
    struct Port { // one bit for each pin
        std::uint16_t exists = 0;
        std::uint16_t out = 0;   // driven by the chip
        std::uint16_t drive = 0; // the level it gives those
        std::uint16_t pullup = 0, pulldown = 0;
        std::uint16_t in = 0; // what the program reads
    };

    // --- the chip ---
    virtual bool ready() const = 0; // there is a program
    virtual Port port(int index) const = 0;
    virtual void drivePin(Pin pin, bool high, bool quiet) = 0;
    virtual void pinVolts(Pin pin, double volts) = 0;
    // The instant of what is happening, in seconds since the start.
    virtual double now() const = 0;
    virtual bool advance(double seconds) = 0;
    virtual void serialArrived() = 0;

    // --- what the chip calls ---
    void restart(); // a new chip was made
    void moved(int port, std::uint16_t pins); // now driven in another way
    void followWires(); // just before the program reads the new levels
    void serialOut(std::uint8_t byte) { tx_ += char(byte); }
    bool serialIn(int port, std::uint8_t& byte);
    bool serialWaiting(int port) const { return !rx_[std::size_t(port)].empty(); }
    // The I2C hardware of the chip; `bus` tells one from the other.
    bool busStart(int bus, const std::string& sda, const std::string& scl, int address, bool read);
    bool busWrite(int bus, std::uint8_t byte); // true: acknowledged
    std::uint8_t busRead(int bus);
    void busStop(int bus);
    void i2cAnswered(const std::string& sda, const std::string& scl, int address) { i2cMisses_.erase({sda, scl, address}); }
    bool i2cPulledUp(const std::string& sda, const std::string& scl) const; // both wires rest at 1

    Pin pinCalled(const std::string& name) const; // "PB5"; none when the chip lacks it
    static std::string nameOf(Pin pin);
    double intoStep() const { return std::max(now(), stepStart_) - stepStart_; }

private:
    // How each pin moved in the last step. The times are in seconds.
    struct PinTrace {
        bool high = false;   // driven to 1
        double since = 0;    // the last change
        double highTime = 0; // time at 1 in this step, up to `since`
        int edges = 0;       // changes in this step
        int watch = -1;      // index in watchPins()
    };
    std::array<std::array<PinTrace, kBits>, kPorts> trace_{};

    // Pins on a keypad, in groups that its keys join.
    struct Joined {
        std::vector<Pin> pins;
        std::vector<bool> circuit; // level of each by the circuit
    };
    std::vector<Joined> joined_;
    bool joined(Pin pin, bool high, bool quiet);
    void driveJoined(bool quiet);
    double stepStart_ = 0;
    void pinEvent(int watch, bool high);
    bool drivenHigh(Pin pin) const;

    // What the person typed waits in one queue for each serial port of the chip.
    std::array<std::deque<std::uint8_t>, 4> rx_;
    std::string tx_;

    // --- I2C ---
    std::vector<std::string> watched_;
    std::map<std::string, bool> held_; // inputs that a device being read drives
    std::vector<I2cDevice> devices_;
    std::array<int, 4> busDevice_{-1, -1, -1, -1};
    int deviceAt(const std::string& sda, const std::string& scl, int address);
    I2cResponder* responder(int device) const {
        return device >= 0 && device < int(devices_.size()) ? devices_[std::size_t(device)].responder : nullptr;
    }
    bool give(int device, std::uint8_t byte); // to a device; true: acknowledged
    std::uint8_t take(int device);            // from it
    void letGo(int device);

    // Many libraries move the two wires with plain pin writes (the ATtiny has
    // no I2C hardware at all). One of these follows each pair of wires.
    struct Wires {
        std::string sda, scl;
        Pin sdaPin, sclPin;
        bool crossed = false; // only listens, to notice that the two wires are swapped
        bool sdaLevel = true, sclLevel = true; // as the chip leaves them
        bool answering = false;                // the device holds SDA at 0
        enum class State { Idle, Address, Write, Read } state = State::Idle;
        int bit = 0;
        std::uint8_t shift = 0;
        std::uint8_t sending = 0xFF; // byte of the device on its way
        int device = -1;
        bool last = false; // the master did not acknowledge: stop sending
    };
    std::vector<Wires> wires_;
    bool line(Pin pin) const; // level the chip gives an I2C wire
    void follow(Wires& w, bool sda, bool scl);
    void driveWires(); // what the chip reads on the wires
    void setUpFast();  // applies watched_ and devices_ to the chip
};

} // namespace simc::mcu

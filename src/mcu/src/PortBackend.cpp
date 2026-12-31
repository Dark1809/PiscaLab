// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/mcu/PortBackend.h"

#include <algorithm>

namespace simc::mcu {

void PortBackend::restart() {
    stepStart_ = 0;
    trace_ = {};
    for (auto& queue : rx_) queue.clear();
    tx_.clear();
    busDevice_.fill(-1);
    pinEvents_.clear();
    i2cMessages_.clear();
    i2cMisses_.clear();
    wires_.clear();
    held_.clear();
    std::fill(active_.begin(), active_.end(), false);
    setUpFast();
}

bool PortBackend::runFor(double seconds) { return beginStep() && advance(seconds); }

bool PortBackend::beginStep() {
    if (!ready()) return false;
    stepStart_ = time();
    pinEvents_.clear();
    i2cMessages_.clear();
    for (auto& port : trace_)
        for (auto& t : port) {
            t.highTime = 0;
            t.edges = 0;
        }
    return true;
}

// --- pins -------------------------------------------------------------------

PortBackend::Pin PortBackend::pinCalled(const std::string& name) const {
    if (!ready() || name.size() < 3 || name.size() > 4 || name[0] != 'P' || name[1] < 'A' || name[1] >= 'A' + kPorts) return {};
    int bit = 0;
    for (size_t i = 2; i < name.size(); ++i) {
        if (name[i] < '0' || name[i] > '9') return {};
        bit = bit * 10 + name[i] - '0';
    }
    const Pin p{name[1] - 'A', bit};
    return bit < kBits && (port(p.port).exists & p.mask()) ? p : Pin{};
}

std::string PortBackend::nameOf(Pin pin) { return std::string("P") + char('A' + pin.port) + std::to_string(pin.bit); }

std::vector<PinState> PortBackend::pins() const {
    std::vector<PinState> result;
    if (!ready()) return result;
    const double end = time();
    for (int index = 0; index < kPorts; ++index) {
        const Port s = port(index);
        for (int bit = 0; bit < kBits; ++bit) {
            const Pin pin{index, bit};
            if (!(s.exists & pin.mask())) continue;
            const bool out = s.out & pin.mask();
            const PinTrace& t = trace_[size_t(index)][size_t(bit)];
            PinState p{nameOf(pin), out, out && t.high, bool(s.pullup & pin.mask()), bool(s.pulldown & pin.mask())};
            if (out && t.edges == 1 && t.since > stepStart_) p.edge = t.since - stepStart_;
            if (out && t.edges > 1 && end > stepStart_) {
                // PWM faster than the step: the circuit gets the average.
                const double high = t.highTime + (t.high ? end - std::max(t.since, stepStart_) : 0);
                p.level = std::clamp(high / (end - stepStart_), 0.0, 1.0);
            }
            result.push_back(std::move(p));
        }
    }
    return result;
}

// Pins that the chip now drives in another way, or let go.
void PortBackend::moved(int index, std::uint16_t pins) {
    const Port s = port(index);
    // An edge in the middle of the last instruction of a step belongs to the next.
    const double at = std::max(now(), stepStart_);
    for (int bit = 0; bit < kBits; ++bit) {
        if (!(pins >> bit & 1)) continue;
        PinTrace& t = trace_[size_t(index)][size_t(bit)];
        const bool out = s.out >> bit & 1, high = out && (s.drive >> bit & 1);
        if (high != t.high) {
            if (t.high) t.highTime += at - std::max(t.since, stepStart_);
            t.high = high;
            t.since = at;
            ++t.edges;
        }
        if (out && t.watch >= 0) pinEvent(t.watch, high);
    }
}

bool PortBackend::drivenHigh(Pin p) const {
    if (!p) return false;
    const Port s = port(p.port);
    return s.out & s.drive & p.mask();
}

void PortBackend::pinEvent(int watch, bool high) {
    pinEvents_.push_back({watch, high, std::max(now(), stepStart_) - stepStart_});
    for (size_t i = 0; i < reads_.size(); ++i) {
        if (watch != reads_[i].rw && watch != reads_[i].enable) continue;
        const std::string& other = watched_[size_t(watch == reads_[i].rw ? reads_[i].enable : reads_[i].rw)];
        const bool on = high && drivenHigh(pinCalled(other));
        if (on == active_[i]) continue;
        active_[i] = on;
        if (ask_) ask_();
    }
}

void PortBackend::setInput(const std::string& pin, bool high) {
    const Pin p = pinCalled(pin);
    // The level of an I2C wire comes from the bus itself.
    if (std::any_of(wires_.begin(), wires_.end(), [&](const Wires& w) { return w.sdaPin == p || w.sclPin == p; })) return;
    if (p && !joined(p, high, false)) drivePin(p, high, false);
}

void PortBackend::settleInput(const std::string& pin, bool high) {
    if (const Pin p = pinCalled(pin); p && !joined(p, high, true)) drivePin(p, high, true);
}

bool PortBackend::joined(Pin pin, bool high, bool quiet) {
    for (auto& group : joined_)
        for (size_t i = 0; i < group.pins.size(); ++i)
            if (group.pins[i] == pin) {
                group.circuit[i] = high;
                driveJoined(quiet);
                return true;
            }
    return false;
}

void PortBackend::setContacts(const std::vector<std::string>& names, const Contacts& closed) {
    std::vector<Joined> groups;
    for (const auto& name : names)
        if (const Pin p = pinCalled(name)) {
            bool level = port(p.port).pullup & p.mask();
            for (const auto& g : joined_)
                for (size_t i = 0; i < g.pins.size(); ++i)
                    if (g.pins[i] == p) level = g.circuit[i];
            groups.push_back({{p}, {level}});
        }
    const auto groupOf = [&](const std::string& name) {
        const Pin p = pinCalled(name);
        return std::find_if(groups.begin(), groups.end(), [&](const Joined& g) { return std::find(g.pins.begin(), g.pins.end(), p) != g.pins.end(); });
    };
    for (const auto& [one, other] : closed) {
        const auto a = groupOf(one), b = groupOf(other);
        if (a == groups.end() || b == groups.end() || a == b) continue;
        a->pins.insert(a->pins.end(), b->pins.begin(), b->pins.end());
        a->circuit.insert(a->circuit.end(), b->circuit.begin(), b->circuit.end());
        groups.erase(b);
    }
    joined_ = std::move(groups);
    driveJoined(false);
}

void PortBackend::driveJoined(bool quiet) {
    for (const auto& group : joined_) {
        bool low = false, high = false, up = false, down = false;
        for (const Pin p : group.pins) {
            const Port s = port(p.port);
            if (s.out & p.mask()) (s.drive & p.mask() ? high : low) = true;
            else if (s.pullup & p.mask()) up = true;
            else if (s.pulldown & p.mask()) down = true;
        }
        for (size_t i = 0; i < group.pins.size(); ++i)
            drivePin(group.pins[i], low ? false : high || up ? true : down ? false : bool(group.circuit[i]), quiet);
    }
}

void PortBackend::holdInput(const std::string& pin, std::optional<bool> high) {
    if (!pinCalled(pin)) return;
    if (high) held_[pin] = *high;
    else if (!held_.erase(pin)) return;
    driveWires();
}

void PortBackend::setPinVoltage(const std::string& pin, double volts) {
    if (const Pin p = pinCalled(pin)) pinVolts(p, std::max(0.0, volts));
}

// --- serial port --------------------------------------------------------------

void PortBackend::serialWrite(const std::string& data) {
    for (auto& queue : rx_) queue.insert(queue.end(), data.begin(), data.end());
    if (ready()) serialArrived();
}

bool PortBackend::serialIn(int index, std::uint8_t& byte) {
    auto& queue = rx_[size_t(index)];
    if (queue.empty()) return false;
    byte = queue.front();
    queue.pop_front();
    return true;
}

std::string PortBackend::serialRead() {
    std::string s;
    s.swap(tx_);
    return s;
}

// --- I2C ----------------------------------------------------------------------

void PortBackend::watchPins(const std::vector<std::string>& names) {
    watched_ = names;
    setUpFast();
}

void PortBackend::setI2cDevices(const std::vector<I2cDevice>& devices) {
    devices_ = devices;
    busDevice_.fill(-1);
    setUpFast();
}

void PortBackend::setUpFast() {
    if (!ready()) return;
    for (auto& port : trace_)
        for (auto& t : port) t.watch = -1;
    for (size_t i = 0; i < watched_.size(); ++i)
        if (const Pin p = pinCalled(watched_[i])) trace_[size_t(p.port)][size_t(p.bit)].watch = int(i);
    std::vector<Wires> now;
    for (const auto& d : devices_) {
        const auto same = [&](const Wires& w) { return !w.crossed && w.sda == d.sda && w.scl == d.scl; };
        Wires w;
        w.sda = d.sda;
        w.scl = d.scl;
        w.sdaPin = pinCalled(w.sda);
        w.sclPin = pinCalled(w.scl);
        if (!w.sdaPin || !w.sclPin || std::any_of(now.begin(), now.end(), same)) continue;
        w.sdaLevel = line(w.sdaPin);
        w.sclLevel = line(w.sclPin);
        now.push_back(w);
        std::swap(w.sda, w.scl);
        std::swap(w.sdaPin, w.sclPin);
        std::swap(w.sdaLevel, w.sclLevel);
        w.crossed = true;
        now.push_back(w);
    }
    wires_ = std::move(now);
    driveWires();
}

int PortBackend::deviceAt(const std::string& sda, const std::string& scl, int address) {
    for (size_t i = 0; i < devices_.size(); ++i)
        if (devices_[i].sda == sda && devices_[i].scl == scl && devices_[i].address == address) {
            i2cAnswered(sda, scl, address); // it was only not ready before
            return int(i);
        }
    if (i2cMisses_.size() < 128) i2cMisses_.insert({sda, scl, address});
    return -1;
}

bool PortBackend::busStart(int bus, const std::string& sda, const std::string& scl, int address, bool read) {
    int& device = busDevice_[size_t(bus)];
    letGo(device); // a start without a stop
    device = deviceAt(sda, scl, address);
    if (I2cResponder* r = responder(device)) {
        if (!r->called(read)) device = -1;
        return device >= 0;
    }
    if (device >= 0 && !read) i2cBytes(device, true, nullptr, 0);
    return device >= 0;
}

bool PortBackend::busWrite(int bus, std::uint8_t byte) { return give(busDevice_[size_t(bus)], byte); }
std::uint8_t PortBackend::busRead(int bus) { return take(busDevice_[size_t(bus)]); }
void PortBackend::busStop(int bus) {
    letGo(busDevice_[size_t(bus)]);
    busDevice_[size_t(bus)] = -1;
}

bool PortBackend::give(int device, std::uint8_t byte) {
    if (device < 0) return false;
    if (I2cResponder* r = responder(device)) return r->write(byte);
    i2cBytes(device, false, &byte, 1);
    return true;
}

std::uint8_t PortBackend::take(int device) {
    if (I2cResponder* r = responder(device)) return r->read();
    return device >= 0 && device < int(devices_.size()) ? devices_[size_t(device)].readValue : 0xFF;
}

void PortBackend::letGo(int device) {
    if (I2cResponder* r = responder(device)) r->stopped();
}

bool PortBackend::i2cPulledUp(const std::string& sda, const std::string& scl) const {
    for (const auto& name : {sda, scl}) {
        const Pin p = pinCalled(name);
        if (!p) return false;
        const Port s = port(p.port);
        if (!((s.pullup | s.in) & p.mask())) return false;
    }
    return true;
}

bool PortBackend::line(Pin pin) const {
    // An input is released: the pull-up of the bus takes it to 1.
    const Port s = port(pin.port);
    return !(s.out & pin.mask()) || (s.drive & pin.mask());
}

// Just before the chip reads the new levels, so what the devices answer is
// already what the program reads next.
void PortBackend::followWires() {
    if (wires_.empty() && held_.empty() && joined_.empty()) return;
    for (auto& w : wires_) follow(w, line(w.sdaPin), line(w.sclPin));
    driveWires();
}

void PortBackend::follow(Wires& w, bool sda, bool scl) {
    using State = Wires::State;
    if (sda == w.sdaLevel && scl == w.sclLevel) return;
    if (scl && w.sclLevel && sda != w.sdaLevel) {
        // SDA moved while SCL is high: start (down) or stop (up).
        if (w.state != State::Idle) letGo(w.device);
        w.device = -1;
        w.state = sda ? State::Idle : State::Address;
        w.bit = 0;
        w.shift = 0;
        w.answering = false;
    } else if (scl && !w.sclLevel && w.state != State::Idle) {
        if (w.bit < 8 && w.state != State::Read) w.shift = std::uint8_t(w.shift << 1 | (sda ? 1 : 0));
        if (w.bit == 8 && w.state == State::Read) w.last = sda;
        ++w.bit;
    } else if (!scl && w.sclLevel && w.state != State::Idle) {
        if (w.bit == 8) {
            if (w.state == State::Address) {
                w.device = deviceAt(w.sda, w.scl, w.shift >> 1);
                if (I2cResponder* r = responder(w.device); r && !w.crossed && !r->called(w.shift & 1)) w.device = -1;
                w.answering = w.device >= 0;
                if (w.device < 0) w.state = State::Idle;
            } else if (w.state == State::Write) {
                w.answering = give(w.device, w.shift);
            } else {
                w.answering = false; // the master acknowledges
            }
        } else if (w.bit >= 9) {
            w.bit = 0;
            w.answering = false;
            if (w.state == State::Address) {
                w.state = w.shift & 1 ? State::Read : State::Write;
                w.last = false;
                if (w.state == State::Write && !responder(w.device)) i2cBytes(w.device, true, nullptr, 0);
            }
            if (w.state == State::Read) {
                if (w.last) w.state = State::Idle;
                else w.answering = !((w.sending = take(w.device)) >> 7 & 1);
            }
            w.shift = 0;
        } else if (w.state == State::Read) {
            w.answering = !(w.sending >> (7 - w.bit) & 1);
        }
    }
    w.sdaLevel = sda;
    w.sclLevel = scl;
}

void PortBackend::driveWires() {
    for (const auto& w : wires_) {
        if (w.crossed) continue;
        drivePin(w.sdaPin, w.sdaLevel && !w.answering, false);
        drivePin(w.sclPin, w.sclLevel, false);
    }
    driveJoined(false);
    for (const auto& [pin, high] : held_) drivePin(pinCalled(pin), high, false);
}

} // namespace simc::mcu

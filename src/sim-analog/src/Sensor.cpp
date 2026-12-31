// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/sim/Sensor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace simc {
namespace {

// Ultrasonic sensor. Datasheet of the HC-SR04: a pulse of at least 10 us on
// TRIG, 8 cycles of 40 kHz, then ECHO stays high for the time of flight there
// and back, 58 us for each cm.
class Ultrasonic final : public Sensor {
public:
    Ultrasonic() {
        supply_ = 0;
        input_ = 1;
        output_ = 2;
        ground_ = 3;
        minSupply_ = 4.5;
        usualSupply_ = 5.0;
    }

private:
    static constexpr double kTrigger = 9.5e-6;  // 10 us, less what an edge may lose
    static constexpr double kBurst = 450e-6;    // from the end of TRIG to ECHO, as measured on real ones
    static constexpr double kNothing = 38e-3;   // ECHO without an obstacle
    static constexpr double kPerCm = 58e-6;

    void changed(double time, bool high) override {
        if (high) {
            rose_ = time;
            return;
        }
        // While it listens for an echo it does not start again.
        if (rose_ < 0 || time - rose_ < kTrigger || time < busyUntil_) return;
        const double cm = value_("distance");
        const double start = time + kBurst, width = cm > kUltrasonicReach ? kNothing : std::max(cm, 2.0) * kPerCm;
        edge(start, true);
        edge(start + width, false);
    }
    double rose_ = -1.0;
};

// Temperature and humidity on one wire. Typical times of the datasheet of the
// DHT11 (2018): the program pulls the wire down for 18 ms (the sensor takes 10)
// and lets it go; after 13 us the sensor answers with 83 us low and 87 us
// high, and sends 40 bits, each 54 us low and then high for 24 us (0) or 71 us (1).
class Dht11 final : public Sensor {
public:
    Dht11() {
        supply_ = 0;
        input_ = output_ = 1;
        ground_ = 2;
        minSupply_ = 3.0;
        usualSupply_ = 3.3;
    }

    bool alert(double time) const override {
        return powered() && !level_ && fell_ >= 0 && time - fell_ >= kStart - 1e-3 && time >= busyUntil_;
    }

private:
    static constexpr double kStart = 10e-3;
    static constexpr double kWakeUp = 1.0;  // after the supply arrives
    static constexpr double kSampling = 1.0; // it measures no more often than this

    void changed(double time, bool high) override {
        if (time < busyUntil_) return; // its own voice
        if (!high) {
            fell_ = time;
            return;
        }
        const bool called = fell_ >= 0 && time - fell_ >= kStart;
        fell_ = -1.0;
        // A wire that never rests high has no sensor on it, or a short circuit.
        if (!called || !idle_ || time - poweredAt_ < kWakeUp) return;
        idle_ = false;
        if (measuredAt_ < 0 || time - measuredAt_ >= kSampling) {
            measuredAt_ = time;
            // Whole numbers: the bytes of the decimals are always 0.
            data_[0] = std::uint8_t(std::lround(std::clamp(value_("humidity"), 20.0, 90.0)));
            data_[2] = std::uint8_t(std::lround(std::clamp(value_("celsius"), 0.0, 50.0)));
            data_[4] = std::uint8_t(data_[0] + data_[2]);
        }
        double t = time + 13e-6;
        const auto low = [&](double seconds) {
            edge(t, true);
            t += seconds;
            edge(t, false);
        };
        low(83e-6);
        t += 87e-6;
        for (const std::uint8_t byte : data_)
            for (int bit = 7; bit >= 0; --bit) {
                low(54e-6);
                t += byte >> bit & 1 ? 71e-6 : 24e-6;
            }
        low(54e-6);
    }
    double fell_ = -1.0, measuredAt_ = -1.0;
    std::array<std::uint8_t, 5> data_{};
};

} // namespace

std::unique_ptr<Sensor> Sensor::create(const Component& part, ValueFn value) {
    std::unique_ptr<Sensor> s;
    if (part.kindId() == "hcsr04") s = std::make_unique<Ultrasonic>();
    else if (part.kindId() == "dht11") s = std::make_unique<Dht11>();
    if (s) s->value_ = std::move(value);
    return s;
}

void Sensor::supply(double time, double volts) {
    const bool on = volts >= (powered_ ? minSupply_ - 0.2 : minSupply_);
    if (on == powered_) return;
    powered_ = on;
    poweredAt_ = time;
    if (!on) {
        edges_.clear();
        before_ = false;
        busyUntil_ = 0.0;
        idle_ = false;
    }
}

void Sensor::input(double time, bool high) {
    if (high == level_) return;
    level_ = high;
    if (powered_) changed(time, high);
}

void Sensor::edge(double time, bool on) {
    edges_.push_back({time, on});
    busyUntil_ = time;
}

double Sensor::output(double time) const {
    double value = before_ ? 1.0 : 0.0;
    for (const auto& e : edges_) {
        if (time <= e.time) break;
        const double to = e.on ? 1.0 : 0.0;
        value += (to - value) * std::min(1.0, (time - e.time) / kRamp);
    }
    return value;
}

double Sensor::nextCorner(double time) const {
    for (const auto& e : edges_) {
        if (e.time > time) return e.time;
        if (e.time + kRamp > time) return e.time + kRamp;
    }
    return std::numeric_limits<double>::max();
}

double Sensor::nextEdge(double time) const {
    for (const auto& e : edges_)
        if (e.time > time) return e.time;
    return std::numeric_limits<double>::max();
}

void Sensor::forget(double time) {
    while (!edges_.empty() && edges_.front().time + kRamp < time) {
        before_ = edges_.front().on;
        edges_.pop_front();
    }
}

} // namespace simc

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/displays/Display.h"

#include "simc/displays/CharLcd.h"
#include "simc/displays/OledPanel.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace simc::displays {

namespace {

// ---- 7 segments: LEDs, nothing inside ----
class Segments final : public Display {
public:
    explicit Segments(const Component& part) : light_(part), average_(size_t(light_.count()), 0.0) {}

    void circuit(double dt, const std::vector<double>& volts, const std::vector<bool>&) override {
        // The eye joins what changes in less than about 40 ms: that is how
        // four digits that take turns look lit together.
        const auto now = light_.currents([&](int pin) { return volts[size_t(pin)]; });
        const double k = first_ ? 1.0 : 1.0 - std::exp(-dt / kEye);
        for (size_t i = 0; i < now.size(); ++i) average_[i] += (now[i] - average_[i]) * k;
        first_ = false;
    }
    DisplayFrame frame(double) const override {
        DisplayFrame f;
        f.on = true;
        for (double amps : average_) f.segments.push_back(SegmentLight::brightness(amps));
        return f;
    }

private:
    static constexpr double kEye = 0.04; // s
    SegmentLight light_;
    std::vector<double> average_;
    bool first_ = true;
};

// ---- text LCD, straight on the pins ----
class PinLcd final : public Display {
public:
    explicit PinLcd(std::pair<int, int> size) : lcd_(size.first, size.second) {
        minSupply_ = 2.7;
        usualSupply_ = 5.0;
    }

    std::vector<int> lines() const override { return {RS, RW, E, D0, D0 + 1, D0 + 2, D0 + 3, D0 + 4, D0 + 5, D0 + 6, D0 + 7}; }
    std::optional<Answer> answer() const override {
        Answer a{RW, E, {}};
        for (int i = 0; i < 8; ++i) a.data.push_back(D0 + i);
        return a;
    }
    std::optional<bool> drives(int pin) const override {
        const auto out = powered() ? lcd_.output() : std::nullopt;
        if (!out || pin < (lcd_.eightWires() ? D0 : D0 + 4) || pin > D0 + 7) return std::nullopt;
        return (*out >> (pin - D0) & 1) != 0;
    }
    bool onlyReads() const override { return onlyReads_; }
    void line(int pin, bool high, double time) override {
        levels_[size_t(pin)] = high;
        if (powered()) bus(time);
    }
    void circuit(double dt, const std::vector<double>& v, const std::vector<bool>& driven) override {
        const double vdd = v[VDD] - v[VSS];
        time_ += dt;
        if (supply(vdd)) lcd_.reset();
        bool changed = false;
        for (int pin : lines()) {
            if (driven[size_t(pin)]) continue;
            const double level = v[size_t(pin)] - v[VSS];
            bool& now = levels_[size_t(pin)];
            const bool next = level > 0.45 * vdd ? true : level < 0.2 * vdd ? false : now;
            // E after the others, so it takes what they show now.
            if (pin == E) {
                enable_ = next;
                continue;
            }
            changed |= next != now;
            now = next;
        }
        if (!driven[E] && levels_[E] != enable_) {
            levels_[E] = enable_;
            changed = true;
        }
        if (powered() && changed) bus(time_);
        onlyReads_ = powered() && !driven[RW] && levels_[RW];
        // Dots need about 4 V between the supply and V0 to get dark; with
        // more, the ones that are off start to show.
        const double drive = v[VDD] - v[V0];
        contrast_ = std::clamp((drive - 2.4) / 1.6, 0.0, 1.0);
        ghost_ = std::clamp((drive - 4.6) / 1.5, 0.0, 1.0);
        backlight_ = std::clamp((v[A] - v[K] - 2.7) / 2.0, 0.0, 1.0);
    }
    DisplayFrame frame(double time) const override {
        DisplayFrame f;
        f.on = powered();
        lcd_.draw(f, time);
        f.contrast = f.on ? contrast_ : 0.0;
        f.ghost = f.on ? ghost_ : 0.0;
        f.backlight = std::sqrt(backlight_);
        return f;
    }
    bool ready() const override { return lcd_.ready(); }
    bool noContrast() const override { return contrast_ < 0.15; }

private:
    enum Pin { VSS, VDD, V0, RS, RW, E, D0, A = 14, K = 15 };
    void bus(double time) {
        std::uint8_t data = 0;
        for (int i = 0; i < 8; ++i) data |= std::uint8_t(levels_[size_t(D0 + i)] ? 1 << i : 0);
        lcd_.bus(levels_[RS], levels_[RW], levels_[E], data, time);
    }
    CharLcd lcd_;
    std::array<bool, 16> levels_{};
    bool enable_ = false, onlyReads_ = false;
    double time_ = 0.0;
    double contrast_ = 0.0, ghost_ = 0.0, backlight_ = 0.0;
};

// ---- text LCD with the I2C adapter ----
// The adapter is an 8-bit port expander wired to the LCD: bit 0 RS, 1 RW,
// 2 E, 3 backlight, 4 to 7 the data wires D4 to D7. Its contrast trimmer is
// taken as already set.
class BusLcd final : public Display {
public:
    BusLcd(std::pair<int, int> size, int address) : lcd_(size.first, size.second), address_(address) {
        minSupply_ = 2.7;
        usualSupply_ = 5.0;
    }
    std::optional<Bus> bus() const override { return Bus{2, 3, address_, 0x0F}; }
    void busByte(std::uint8_t v) override { port(v); }
    void circuit(double, const std::vector<double>& v, const std::vector<bool>&) override {
        volts_ = v[1] - v[0];
        if (supply(volts_)) {
            lcd_.reset();
            port(0xFF); // how the expander starts
        }
    }
    DisplayFrame frame(double time) const override {
        DisplayFrame f;
        f.on = powered();
        lcd_.draw(f, time);
        f.contrast = f.on ? std::clamp((volts_ - 2.2) / 1.6, 0.0, 1.0) : 0.0;
        f.backlight = f.on && (port_ & 8) ? std::sqrt(std::clamp((volts_ - 2.7) / 2.0, 0.0, 1.0)) : 0.0;
        return f;
    }
    bool ready() const override { return lcd_.ready(); }

private:
    void port(std::uint8_t v) {
        port_ = v;
        lcd_.bus(v & 1, v & 2, v & 4, (v & 0xF0) | 0x0F);
    }
    CharLcd lcd_;
    int address_;
    std::uint8_t port_ = 0xFF;
};

// ---- OLED ----
class BusOled final : public Display {
public:
    explicit BusOled(int address) : address_(address) {
        minSupply_ = 2.7;
        usualSupply_ = 3.3;
    }
    std::optional<Bus> bus() const override { return Bus{3, 2, address_, 0x00}; }
    void busStart() override { panel_.start(); }
    void busByte(std::uint8_t v) override { panel_.byte(v); }
    void circuit(double, const std::vector<double>& v, const std::vector<bool>&) override {
        if (supply(v[1] - v[0])) panel_.reset();
    }
    DisplayFrame frame(double) const override {
        DisplayFrame f;
        f.on = powered();
        panel_.draw(f);
        if (!f.on) std::fill(f.dots.begin(), f.dots.end(), std::uint8_t(0));
        return f;
    }
    bool ready() const override { return panel_.ready(); }

private:
    OledPanel panel_;
    int address_;
};

} // namespace

bool Display::supply(double volts) {
    volts_ = volts;
    const bool was = powered_;
    // A little hysteresis, so a supply at the limit does not flicker.
    powered_ = volts >= minSupply_ - (was ? 0.2 : 0.0);
    everPowered_ |= powered_;
    return powered_ && !was;
}

std::unique_ptr<Display> Display::create(const Component& part) {
    const std::string kind = part.kindId();
    if (isSegmentKind(kind)) return std::make_unique<Segments>(part);
    if (kind == "oled12864") return std::make_unique<BusOled>(displayAddress(part));
    if (const auto size = lcdSize(kind); size.first > 0) {
        if (const int address = displayAddress(part); address >= 0) return std::make_unique<BusLcd>(size, address);
        return std::make_unique<PinLcd>(size);
    }
    return nullptr;
}

} // namespace simc::displays

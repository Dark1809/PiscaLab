// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Passives.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <cmath>

namespace simc {

TwoTerminal::TwoTerminal(std::string reference, double value)
    : Component(std::move(reference)), value_(value) {
    addPin("1", "1");
    addPin("2", "2");
}

void TwoTerminal::validate(Diagnostics& d) const {
    if (!std::isfinite(value_) || value_ <= 0.0)
        d.warn(DiagCode::InvalidValue, reference(), "value");
}

std::optional<double> TwoTerminal::parameter(const std::string& key) const {
    if (key == "value") return value_;
    return std::nullopt;
}

bool TwoTerminal::setParameter(const std::string& key, double v) {
    if (key != "value" || !std::isfinite(v) || v <= 0) return false;
    value_ = v;
    return true;
}

Resistor::Resistor(std::string reference, double ohms) : TwoTerminal(std::move(reference), ohms) {}

std::string Resistor::spiceLine(const std::vector<std::string>& n) const {
    return spiceName() + " " + n[0] + " " + n[1] + " " + toSpiceNumber(value_);
}

Potentiometer::Potentiometer(std::string reference, double ohms, double positionPercent)
    : Component(std::move(reference)), value_(ohms), position_(positionPercent) {
    addPin("1", "1");
    addPin("W", "2");
    addPin("3", "3");
}

std::unique_ptr<Component> Potentiometer::clone() const {
    auto c = std::make_unique<Potentiometer>(reference(), value_, position_);
    copyBaseInto(*c);
    return c;
}

std::vector<ParamInfo> Potentiometer::parameters() const { return {{"value", "\xCE\xA9"}, {"position", "%"}}; }

std::optional<double> Potentiometer::parameter(const std::string& key) const {
    if (key == "value") return value_;
    if (key == "position") return position_;
    return std::nullopt;
}

bool Potentiometer::setParameter(const std::string& key, double v) {
    if (!std::isfinite(v)) return false;
    if (key == "value" && v > 0) {
        value_ = v;
        return true;
    }
    if (key == "position" && v >= 0 && v <= 100) {
        position_ = v;
        return true;
    }
    return false;
}

std::string Potentiometer::spiceLine(const std::vector<std::string>& n) const {
    // A tiny minimum keeps the matrix regular at the ends of the track.
    const double minimum = 1e-3;
    if (!liveSource().empty()) {
        // The wiper position (0..1) comes from the external source.
        const std::string c = liveSource().substr(1), R = toSpiceNumber(value_), m = toSpiceNumber(minimum);
        return liveSource() + " " + c + " 0 external\n" + "B" + spiceName() + "a " +
               n[0] + " " + n[1] + " I=(V(" + n[0] + ")-V(" + n[1] + "))/max(" + m + "," + R + "*V(" + c + "))\n" + "B" +
               spiceName() + "b " + n[1] + " " + n[2] + " I=(V(" + n[1] + ")-V(" + n[2] + "))/max(" + m + "," + R + "*(1-V(" +
               c + ")))";
    }
    const double a = std::max(minimum, value_ * position_ / 100.0);
    const double b = std::max(minimum, value_ * (100.0 - position_) / 100.0);
    return spiceName() + "a " + n[0] + " " + n[1] + " " + toSpiceNumber(a) + "\n" +
           spiceName() + "b " + n[1] + " " + n[2] + " " + toSpiceNumber(b);
}

void Potentiometer::validate(Diagnostics& d) const {
    if (!std::isfinite(value_) || value_ <= 0.0) d.warn(DiagCode::InvalidValue, reference(), "value");
}

Joystick::Joystick(std::string reference) : Component(std::move(reference)) {
    const char* names[] = {"GND", "+5V", "VRx", "VRy", "SW"};
    for (int i = 0; i < 5; ++i) addPin(names[i], std::to_string(i + 1));
}

std::unique_ptr<Component> Joystick::clone() const {
    auto c = std::make_unique<Joystick>(reference());
    copyBaseInto(*c);
    c->value_ = value_;
    c->x_ = x_;
    c->y_ = y_;
    c->pressed_ = pressed_;
    c->release_ = release_;
    return c;
}

std::vector<ParamInfo> Joystick::parameters() const {
    return {{"value", "\xCE\xA9"}, {"x", "%"}, {"y", "%"}, {"release", ""}, {"state", ""}};
}

std::optional<double> Joystick::parameter(const std::string& key) const {
    if (key == "value") return value_;
    if (key == "x") return x_;
    if (key == "y") return y_;
    if (key == "release") return release_;
    if (key == "state") return pressed_ ? 1.0 : 0.0;
    return std::nullopt;
}

bool Joystick::setParameter(const std::string& key, double v) {
    if (!std::isfinite(v)) return false;
    if (key == "value" && v > 0) {
        value_ = v;
        return true;
    }
    if ((key == "x" || key == "y") && v >= 0 && v <= 100) {
        (key == "x" ? x_ : y_) = v;
        return true;
    }
    if (key == "release" && (v == 0.0 || v == 1.0)) {
        release_ = v;
        return true;
    }
    if (key == "state" && (v == 0.0 || v == 1.0)) {
        pressed_ = v == 1.0;
        return true;
    }
    return false;
}

std::vector<std::string> Joystick::choices(const std::string& key) const {
    if (key == "release") return {"center", "stay"};
    return {};
}

std::string Joystick::spiceLine(const std::vector<std::string>& n) const {
    const double minimum = 1e-3, off = 1e9, on = 1e-3;
    const std::string &gnd = n[0], &vcc = n[1], &sw = n[4];
    const std::string axis[] = {n[2], n[3]};
    const char* tag[] = {"x", "y"};
    const std::vector<double> values = liveValues();
    std::string out;
    if (!liveSource().empty()) {
        // Positions (0..1) and the button (0/1) come from external sources.
        const std::string R = toSpiceNumber(value_), m = toSpiceNumber(minimum);
        std::vector<std::string> c;
        for (std::size_t i = 0; i < values.size(); ++i) {
            const std::string source = liveSourceName(liveSource(), i);
            c.push_back(source.substr(1));
            out += source + " " + c.back() + " 0 external\n";
        }
        for (int i = 0; i < 2; ++i) {
            const std::string &w = axis[i], b = "B" + spiceName() + tag[i];
            out += b + "a " + gnd + " " + w + " I=(V(" + gnd + ")-V(" + w + "))/max(" + m + "," + R + "*V(" + c[i] + "))\n";
            out += b + "b " + w + " " + vcc + " I=(V(" + w + ")-V(" + vcc + "))/max(" + m + "," + R + "*(1-V(" + c[i] + ")))\n";
        }
        return out + "B" + spiceName() + "s " + sw + " " + gnd + " I=(V(" + sw + ")-V(" + gnd + "))*(" + toSpiceNumber(1.0 / off) +
               "+V(" + c[2] + ")*" + toSpiceNumber(1.0 / on - 1.0 / off) + ")";
    }
    for (int i = 0; i < 2; ++i) {
        const std::string r = spiceName() + tag[i];
        out += r + "a " + gnd + " " + axis[i] + " " + toSpiceNumber(std::max(minimum, value_ * values[i])) + "\n";
        out += r + "b " + axis[i] + " " + vcc + " " + toSpiceNumber(std::max(minimum, value_ * (1.0 - values[i]))) + "\n";
    }
    return out + spiceName() + "s " + sw + " " + gnd + " " + toSpiceNumber(pressed_ ? on : off);
}

void Joystick::validate(Diagnostics& d) const {
    if (!std::isfinite(value_) || value_ <= 0.0) d.warn(DiagCode::InvalidValue, reference(), "value");
}

Capacitor::Capacitor(std::string reference, double farads) : TwoTerminal(std::move(reference), farads) {}

std::string Capacitor::spiceLine(const std::vector<std::string>& n) const {
    std::string s = spiceName() + " " + n[0] + " " + n[1] + " " + toSpiceNumber(value_);
    if (ic_) s += " IC=" + toSpiceNumber(*ic_);
    return s;
}

Inductor::Inductor(std::string reference, double henries) : TwoTerminal(std::move(reference), henries) {}

std::string Inductor::spiceLine(const std::vector<std::string>& n) const {
    std::string s = spiceName() + " " + n[0] + " " + n[1] + " " + toSpiceNumber(value_);
    if (ic_) s += " IC=" + toSpiceNumber(*ic_);
    return s;
}

Ground::Ground(std::string reference) : Component(std::move(reference)) {
    addPin("GND", "1");
}

std::unique_ptr<Component> Resistor::clone() const {
    auto c = std::make_unique<Resistor>(reference(), value_);
    copyBaseInto(*c);
    c->tolerance_ = tolerance_;
    return c;
}

std::vector<ParamInfo> Resistor::parameters() const {
    return {{"value", "\xCE\xA9"}, {"tolerance", "%"}};
}

std::optional<double> Resistor::parameter(const std::string& key) const {
    if (key == "tolerance") return tolerance_;
    return TwoTerminal::parameter(key);
}

bool Resistor::setParameter(const std::string& key, double v) {
    if (key == "tolerance") {
        if (!std::isfinite(v) || v < 0 || v > 100) return false;
        tolerance_ = v;
        return true;
    }
    return TwoTerminal::setParameter(key, v);
}

std::unique_ptr<Component> Capacitor::clone() const {
    auto c = std::make_unique<Capacitor>(reference(), value_);
    copyBaseInto(*c);
    c->ic_ = ic_;
    c->tolerance_ = tolerance_;
    return c;
}

std::vector<ParamInfo> Capacitor::parameters() const { return {{"value", "F"}, {"tolerance", "%"}}; }

std::optional<double> Capacitor::parameter(const std::string& key) const {
    if (key == "tolerance") return tolerance_;
    return TwoTerminal::parameter(key);
}

bool Capacitor::setParameter(const std::string& key, double v) {
    if (key == "tolerance") {
        if (!std::isfinite(v) || v < 0 || v > 100) return false;
        tolerance_ = v;
        return true;
    }
    return TwoTerminal::setParameter(key, v);
}

std::unique_ptr<Component> Inductor::clone() const {
    auto c = std::make_unique<Inductor>(reference(), value_);
    copyBaseInto(*c);
    c->ic_ = ic_;
    c->tolerance_ = tolerance_;
    return c;
}

std::vector<ParamInfo> Inductor::parameters() const { return {{"value", "H"}, {"tolerance", "%"}}; }

std::optional<double> Inductor::parameter(const std::string& key) const {
    if (key == "tolerance") return tolerance_;
    return TwoTerminal::parameter(key);
}

bool Inductor::setParameter(const std::string& key, double v) {
    if (key == "tolerance") {
        if (!std::isfinite(v) || v < 0 || v > 100) return false;
        tolerance_ = v;
        return true;
    }
    return TwoTerminal::setParameter(key, v);
}

std::unique_ptr<Component> Ground::clone() const {
    auto c = std::make_unique<Ground>(reference());
    copyBaseInto(*c);
    return c;
}

} // namespace simc

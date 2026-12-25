// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#pragma once

#include "simc/core/Component.h"

#include <optional>

namespace simc {

// Two-terminal element with a single value (resistance, capacitance...).
class TwoTerminal : public Component {
public:
    TwoTerminal(std::string reference, double value);
    double value() const { return value_; }
    void setValue(double v) { value_ = v; }
    void validate(Diagnostics& d) const override;
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;

protected:
    double value_;
};

class Resistor final : public TwoTerminal {
public:
    explicit Resistor(std::string reference, double ohms = 1e3);
    std::string typeId() const override { return "resistor"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<ParamInfo> parameters() const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;

    // Tolerance in percent; used later by Monte Carlo (advanced level).
    double tolerancePercent() const { return tolerance_; }
    void setTolerancePercent(double t) { tolerance_ = t; }
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;

protected:
    char spicePrefix() const override { return 'R'; }

private:
    double tolerance_ = 5.0;
};

// Potentiometer: total resistance between pins 1 and 3, the wiper (pin 2,
// "W") at `position` percent from pin 1. In SPICE it is two resistors.
// It is an input the user turns while the simulation runs.
class Potentiometer final : public Component {
public:
    explicit Potentiometer(std::string reference, double ohms = 10e3, double positionPercent = 50.0);
    std::string typeId() const override { return "potentiometer"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<ParamInfo> parameters() const override;
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    void validate(Diagnostics& d) const override;

    double value() const { return value_; }
    double positionPercent() const { return position_; }
    bool supportsLiveControl() const override { return true; }
    double liveValue() const override { return position_ / 100.0; }

protected:
    char spicePrefix() const override { return 'R'; }

private:
    double value_;
    double position_;
};

// Two-axis analog joystick with a push button, wired like the usual module:
// GND, +5V, VRx, VRy, SW. Each axis is a potentiometer between +5V and GND
// whose wiper is VRx or VRy; SW connects to GND while pressed (open
// otherwise, so the program needs a pull-up). It is an input the user moves
// with the mouse while the simulation runs.
class Joystick final : public Component {
public:
    explicit Joystick(std::string reference);
    std::string typeId() const override { return "joystick"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<ParamInfo> parameters() const override;
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;
    std::vector<std::string> choices(const std::string& key) const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    void validate(Diagnostics& d) const override;

    // 0..100 %: the wiper voltage as a fraction of the supply.
    double x() const { return x_; }
    double y() const { return y_; }
    bool pressed() const { return pressed_; }
    // True: the stick springs back to the centre when released.
    bool springs() const { return release_ == 0.0; }

    bool supportsLiveControl() const override { return true; }
    double liveValue() const override { return x_ / 100.0; }
    std::vector<double> liveValues() const override { return {x_ / 100.0, y_ / 100.0, pressed_ ? 1.0 : 0.0}; }

protected:
    char spicePrefix() const override { return 'R'; }

private:
    double value_ = 10e3;
    double x_ = 50.0;
    double y_ = 50.0;
    bool pressed_ = false;
    double release_ = 0.0; // 0 = back to the centre, 1 = stays
};

class Capacitor final : public TwoTerminal {
public:
    explicit Capacitor(std::string reference, double farads = 1e-6);
    std::string typeId() const override { return "capacitor"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<ParamInfo> parameters() const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;

    // Initial voltage across the capacitor (pin 1 minus pin 2), used when a
    // transient analysis starts with "use initial conditions".
    const std::optional<double>& initialVoltage() const { return ic_; }
    void setInitialVoltage(std::optional<double> v) { ic_ = v; }
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;

protected:
    char spicePrefix() const override { return 'C'; }

private:
    std::optional<double> ic_;
    double tolerance_ = 10.0; // percent, for Monte Carlo
};

class Inductor final : public TwoTerminal {
public:
    explicit Inductor(std::string reference, double henries = 1e-3);
    std::string typeId() const override { return "inductor"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<ParamInfo> parameters() const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;

    const std::optional<double>& initialCurrent() const { return ic_; }
    void setInitialCurrent(std::optional<double> i) { ic_ = i; }
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;

protected:
    char spicePrefix() const override { return 'L'; }

private:
    std::optional<double> ic_;
    double tolerance_ = 10.0; // percent, for Monte Carlo
};

// Ground symbol: one pin, always SPICE node 0.
class Ground final : public Component {
public:
    explicit Ground(std::string reference = "GND");
    std::string typeId() const override { return "ground"; }
    std::unique_ptr<Component> clone() const override;
    bool isGround() const override { return true; }
    std::string spiceLine(const std::vector<std::string>&) const override { return {}; }

protected:
    char spicePrefix() const override { return 'G'; }
};

} // namespace simc

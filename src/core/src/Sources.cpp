// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Sources.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <cmath>

namespace simc {

namespace {
template <class... Ts> struct Overloaded : Ts... { using Ts::operator()...; };
template <class... Ts> Overloaded(Ts...) -> Overloaded<Ts...>;

std::string n(double v) { return toSpiceNumber(v); }
} // namespace

IndependentSource::IndependentSource(std::string reference, Waveform w)
    : Component(std::move(reference)), waveform_(std::move(w)) {
    addPin("+", "1");
    addPin("-", "2");
}

double IndependentSource::dcValue() const {
    return std::visit(Overloaded{
        [](const DcWave& d) { return d.value; },
        [](const PulseWave& p) { return p.v1; },
        [](const SineWave& s) { return s.offset; },
    }, waveform_);
}

std::string IndependentSource::spiceLine(const std::vector<std::string>& nodes) const {
    std::string s = spiceName() + " " + nodes[0] + " " + nodes[1] + " DC " + n(dcValue());
    s += std::visit(Overloaded{
        [](const DcWave&) { return std::string(); },
        [](const PulseWave& p) {
            return " PULSE(" + n(p.v1) + " " + n(p.v2) + " " + n(p.delay) + " " + n(p.rise) + " " +
                   n(p.fall) + " " + n(p.width) + " " + n(p.period) + ")";
        },
        [](const SineWave& w) {
            return " SIN(" + n(w.offset) + " " + n(w.amplitude) + " " + n(w.frequency) + " " +
                   n(w.delay) + " " + n(w.damping) + " " + n(w.phaseDeg) + ")";
        },
    }, waveform_);
    if (acMag_ != 0.0) s += " AC " + n(acMag_) + " " + n(acPhase_);
    return s;
}

void IndependentSource::validate(Diagnostics& d) const {
    std::visit(Overloaded{
        [](const DcWave&) {},
        [&](const PulseWave& p) {
            if (p.rise <= 0 || p.fall <= 0 || p.width < 0 || p.period <= 0 ||
                p.period < p.rise + p.width + p.fall)
                d.warn(DiagCode::InvalidValue, reference(), "pulse");
        },
        [&](const SineWave& w) {
            if (w.frequency <= 0 || !std::isfinite(w.frequency))
                d.warn(DiagCode::InvalidValue, reference(), "frequency");
        },
    }, waveform_);
}

// Parameters are the ones a beginner thinks in. A pulse is described by
// its low/high levels, frequency and duty cycle; rise and fall times are
// kept at 0.1 % of the period.
std::vector<ParamInfo> IndependentSource::parameters() const {
    const std::string u = unit();
    return std::visit(Overloaded{
        [&](const DcWave&) { return std::vector<ParamInfo>{{"dc", u}}; },
        [&](const PulseWave&) {
            return std::vector<ParamInfo>{
                {"low", u}, {"high", u}, {"frequency", "Hz"}, {"duty", "%"}, {"delay", "s"}};
        },
        [&](const SineWave&) {
            return std::vector<ParamInfo>{{"amplitude", u}, {"frequency", "Hz"}, {"offset", u}};
        },
    }, waveform_);
}

std::optional<double> IndependentSource::parameter(const std::string& key) const {
    return std::visit(Overloaded{
        [&](const DcWave& d) -> std::optional<double> {
            if (key == "dc") return d.value;
            return std::nullopt;
        },
        [&](const PulseWave& p) -> std::optional<double> {
            if (key == "low") return p.v1;
            if (key == "high") return p.v2;
            if (key == "frequency") return 1.0 / p.period;
            if (key == "duty") return 100.0 * p.width / p.period;
            if (key == "delay") return p.delay;
            return std::nullopt;
        },
        [&](const SineWave& w) -> std::optional<double> {
            if (key == "amplitude") return w.amplitude;
            if (key == "frequency") return w.frequency;
            if (key == "offset") return w.offset;
            return std::nullopt;
        },
    }, waveform_);
}

bool IndependentSource::setParameter(const std::string& key, double v) {
    if (!std::isfinite(v)) return false;
    return std::visit(Overloaded{
        [&](DcWave& d) {
            if (key != "dc") return false;
            d.value = v;
            return true;
        },
        [&](PulseWave& p) {
            const double duty = p.width / p.period;
            if (key == "low") p.v1 = v;
            else if (key == "high") p.v2 = v;
            else if (key == "delay" && v >= 0) p.delay = v;
            else if (key == "frequency" && v > 0) {
                p.period = 1.0 / v;
                p.rise = p.fall = p.period * 1e-3;
                p.width = duty * p.period;
            } else if (key == "duty" && v > 0 && v < 100) {
                p.width = p.period * v / 100.0;
            } else return false;
            // Keep the pulse inside its period.
            p.width = std::min(p.width, p.period - p.rise - p.fall);
            return true;
        },
        [&](SineWave& w) {
            if (key == "amplitude") w.amplitude = v;
            else if (key == "offset") w.offset = v;
            else if (key == "frequency" && v > 0) w.frequency = v;
            else return false;
            return true;
        },
    }, waveform_);
}

void IndependentSource::copySourceInto(IndependentSource& target) const {
    copyBaseInto(target);
    target.waveform_ = waveform_;
    target.acMag_ = acMag_;
    target.acPhase_ = acPhase_;
}

namespace {
std::string kindFor(char prefix, const Waveform& w) {
    const char* suffix = std::holds_alternative<DcWave>(w)      ? "dc"
                         : std::holds_alternative<PulseWave>(w) ? "pulse"
                                                                : "ac";
    return std::string(1, prefix) + suffix;
}
} // namespace

std::string VoltageSource::kindId() const { return kindFor('v', waveform()); }
std::string CurrentSource::kindId() const { return kindFor('i', waveform()); }

std::unique_ptr<Component> VoltageSource::clone() const {
    auto c = std::make_unique<VoltageSource>(reference(), waveform());
    copySourceInto(*c);
    return c;
}

std::unique_ptr<Component> CurrentSource::clone() const {
    auto c = std::make_unique<CurrentSource>(reference(), waveform());
    copySourceInto(*c);
    return c;
}

} // namespace simc

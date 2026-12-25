// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/SignalWave.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace simc {

namespace {

std::string n(double v) { return toSpiceNumber(v); }

const std::map<std::string, std::set<std::string>>& used() {
    static const std::map<std::string, std::set<std::string>> all{
        {"dc", {"voltage"}},
        {"sine", {"amplitude", "frequency", "offset", "phase"}},
        {"cosine", {"amplitude", "frequency", "offset", "phase"}},
        {"square", {"amplitude", "frequency", "offset", "duty"}},
        {"pwm", {"low", "high", "frequency", "duty"}},
        {"triangle", {"amplitude", "frequency", "offset"}},
        {"sawtooth", {"amplitude", "frequency", "offset"}},
        {"sawdown", {"amplitude", "frequency", "offset"}},
        {"pulse", {"low", "high", "frequency", "delay", "width", "rise", "fall"}},
        {"step", {"low", "high", "delay", "rise"}},
        {"exp", {"low", "high", "delay", "width", "tau1", "tau2"}},
        {"am", {"amplitude", "frequency", "fmod", "depth"}},
        {"fm", {"amplitude", "frequency", "offset", "fmod", "modindex"}},
        {"noise", {"amplitude", "offset", "frequency"}},
    };
    return all;
}

// One period of a two level wave, all in seconds.
struct Edges {
    double rise, top, fall;
};

// Rectangular wave with a share `duty` of the period on the high level,
// counted at half height. The edges never take the whole of a narrow pulse.
Edges rectangle(double period, double duty) {
    const double on = period * duty, edge = std::min({period / 1000.0, on / 4, (period - on) / 4});
    return {edge, on - edge, edge};
}

Edges pulse(const SignalWave::Get& get, double period) {
    // SPICE has no vertical edge: a zero becomes a millionth of the period.
    Edges e{std::max(get("rise"), period * 1e-6), get("width"), std::max(get("fall"), period * 1e-6)};
    // What does not fit in the period is cut, the edges first.
    const double most = period * 0.499;
    e.rise = std::min(e.rise, most);
    e.fall = std::min(e.fall, most);
    e.top = std::clamp(e.top, period * 1e-6, period - e.rise - e.fall);
    return e;
}

std::string pulseText(double low, double high, double delay, const Edges& e, double period) {
    return "PULSE(" + n(low) + " " + n(high) + " " + n(delay) + " " + n(e.rise) + " " + n(e.fall) + " " + n(e.top) + " " + n(period) + ")";
}

double pulseValue(double low, double high, const Edges& e, double period, double t) {
    if (t < 0) return low;
    t = std::fmod(t, period);
    if (t < e.rise) return low + (high - low) * t / e.rise;
    t -= e.rise;
    if (t < e.top) return high;
    t -= e.top;
    if (t < e.fall) return high + (low - high) * t / e.fall;
    return low;
}

// The waves that are a pulse with chosen edges; false for the others.
bool asPulse(const std::string& wave, const SignalWave::Get& get, double& low, double& high, double& delay, Edges& e) {
    const double period = 1.0 / get("frequency");
    const double tiny = period * 1e-6;
    low = get("offset") - get("amplitude");
    high = get("offset") + get("amplitude");
    delay = 0;
    if (wave == "square") e = rectangle(period, get("duty") / 100.0);
    else if (wave == "triangle") e = {period * 0.5 * (1 - 1e-6), tiny, period * 0.5 * (1 - 1e-6)};
    else if (wave == "sawtooth") e = {period - 2 * tiny, tiny, tiny};
    else if (wave == "sawdown") {
        e = {period - 2 * tiny, tiny, tiny};
        std::swap(low, high);
    } else if (wave == "pwm" || wave == "pulse") {
        low = get("low");
        high = get("high");
        if (wave == "pwm") {
            e = rectangle(period, get("duty") / 100.0);
        } else {
            delay = get("delay");
            e = pulse(get, period);
        }
    } else {
        return false;
    }
    return true;
}

// 0 % and 100 % have no edges at all.
bool constant(const std::string& wave, const SignalWave::Get& get, double& level) {
    if (wave == "dc") {
        level = get("voltage");
        return true;
    }
    if (wave != "square" && wave != "pwm") return false;
    const double duty = get("duty");
    if (duty > 0 && duty < 100) return false;
    const double low = wave == "pwm" ? get("low") : get("offset") - get("amplitude");
    const double high = wave == "pwm" ? get("high") : get("offset") + get("amplitude");
    level = duty <= 0 ? low : high;
    return true;
}

constexpr double kShortest = 1e-12; // s

} // namespace

const std::vector<GenericPart::Param>& SignalWave::params() {
    static const std::vector<GenericPart::Param> all{
        {"amplitude", "V", 5.0, 0.0, 1e4},   {"low", "V", 0.0, -1e4, 1e4},      {"high", "V", 5.0, -1e4, 1e4},
        {"frequency", "Hz", 1e3, 1e-3, 1e10}, {"duty", "%", 50.0, 0.0, 100.0},  {"offset", "V", 0.0, -1e4, 1e4},
        {"phase", "°", 0.0, -360.0, 360.0},  {"delay", "s", 0.0, 0.0, 1e6},     {"width", "s", 200e-6, 0.0, 1e6},
        {"rise", "s", 1e-6, 0.0, 1e6},       {"fall", "s", 1e-6, 0.0, 1e6},     {"tau1", "s", 50e-6, 1e-12, 1e6},
        {"tau2", "s", 50e-6, 1e-12, 1e6},    {"fmod", "Hz", 100.0, 1e-3, 1e10}, {"depth", "%", 50.0, 1.0, 100.0},
        {"modindex", "", 5.0, 0.0, 1e4}};
    return all;
}

bool SignalWave::uses(const std::string& wave, const std::string& key) {
    const auto it = used().find(wave);
    if (it == used().end()) return true;
    if (key != "voltage" && std::none_of(params().begin(), params().end(), [&](const auto& p) { return key == p.key; })) return true;
    return it->second.count(key) > 0;
}

bool SignalWave::periodic(const std::string& wave) {
    return wave != "dc" && wave != "step" && wave != "exp" && wave != "noise";
}

bool SignalWave::twoLevels(const std::string& wave) {
    return wave == "pwm" || wave == "pulse" || wave == "step" || wave == "exp";
}

std::string SignalWave::spice(const std::string& wave, const Get& get) {
    double low = 0, high = 0, delay = 0, level = 0;
    // The bias of the AC analysis: the middle of the wave, or the level
    // from which a pulse starts.
    const double bias = wave == "dc" ? get("voltage") : twoLevels(wave) ? get("low") : wave == "am" ? 0.0 : get("offset");
    const double ac = wave == "dc" ? 0.0 : twoLevels(wave) ? std::abs(get("high") - get("low")) / 2 : get("amplitude");
    const auto source = [&](double dc, const std::string& text) {
        return "DC " + n(dc) + (ac != 0 ? " AC " + n(ac) : std::string()) + (text.empty() ? "" : " " + text);
    };
    if (constant(wave, get, level)) return source(level, {});
    Edges e{};
    if (asPulse(wave, get, low, high, delay, e)) return source(bias, pulseText(low, high, delay, e, 1.0 / get("frequency")));
    const double off = get("offset"), amp = get("amplitude"), f = get("frequency");
    if (wave == "step") {
        const double begin = get("delay"), rise = std::max(get("rise"), 1e-9);
        const std::string ramp = n(begin) + " " + n(get("low")) + " " + n(begin + rise) + " " + n(get("high"));
        return source(bias, "PWL(" + (begin > 0 ? "0 " + n(get("low")) + " " : std::string()) + ramp + ")");
    }
    if (wave == "exp") {
        const double begin = get("delay");
        return source(bias, "EXP(" + n(get("low")) + " " + n(get("high")) + " " + n(begin) + " " + n(get("tau1")) + " " +
                                n(begin + std::max(get("width"), kShortest)) + " " + n(get("tau2")) + ")");
    }
    if (wave == "am") {
        // ngspice: AM(VA VO MF FC TD) = VA*(VO+sin(MF))*sin(FC)
        const double m = get("depth") / 100.0;
        return source(bias, "AM(" + n(amp * m) + " " + n(1.0 / m) + " " + n(get("fmod")) + " " + n(f) + " 0)");
    }
    if (wave == "fm")
        return source(bias, "SFFM(" + n(off) + " " + n(amp) + " " + n(f) + " " + n(get("modindex")) + " " + n(get("fmod")) + ")");
    if (wave == "noise") return source(off, "TRNOISE(" + n(amp) + " " + n(0.5 / f) + " 0 0)");
    const double phase = get("phase") + (wave == "cosine" ? 90.0 : 0.0);
    return source(bias, "SIN(" + n(off) + " " + n(amp) + " " + n(f) + (phase != 0 ? " 0 0 " + n(phase) : std::string()) + ")");
}

double SignalWave::valueAt(const std::string& wave, const Get& get, double t) {
    double low = 0, high = 0, delay = 0, level = 0;
    if (constant(wave, get, level)) return level;
    Edges e{};
    if (asPulse(wave, get, low, high, delay, e)) return pulseValue(low, high, e, 1.0 / get("frequency"), t - delay);
    const double turn = 2 * M_PI, f = get("frequency"), amp = get("amplitude"), off = get("offset");
    if (wave == "step" || wave == "exp") {
        low = get("low");
        high = get("high");
        t -= get("delay");
        if (t <= 0) return low;
        if (wave == "step") return low + (high - low) * std::min(1.0, t / std::max(get("rise"), 1e-9));
        const double back = t - std::max(get("width"), kShortest);
        double v = low + (high - low) * (1 - std::exp(-t / get("tau1")));
        if (back > 0) v -= (high - low) * (1 - std::exp(-back / get("tau2")));
        return v;
    }
    if (wave == "am") return amp * (1 + get("depth") / 100.0 * std::sin(turn * get("fmod") * t)) * std::sin(turn * f * t);
    if (wave == "fm") return off + amp * std::sin(turn * f * t + get("modindex") * std::sin(turn * get("fmod") * t));
    if (wave == "noise") {
        // Straight lines between fixed "random" values, as SPICE does.
        const auto dice = [](double i) {
            const double x = std::sin(i * 12.9898 + 4.1) * 43758.5453;
            return 3.0 * (x - std::floor(x)) - 1.5;
        };
        const double at = t * 2 * f, i = std::floor(at);
        return off + amp * (dice(i) + (dice(i + 1) - dice(i)) * (at - i));
    }
    const double phase = get("phase") + (wave == "cosine" ? 90.0 : 0.0);
    return off + amp * std::sin(turn * f * t + phase * M_PI / 180.0);
}

double SignalWave::timeToShow(const std::string& wave, const Get& get) {
    if (wave == "dc") return 1e-3;
    if (wave == "step") return get("delay") + std::max(get("rise"), 1e-9) + std::max(get("delay"), 4 * std::max(get("rise"), 1e-9));
    if (wave == "exp") return get("delay") + get("width") + 6 * get("tau2");
    if (wave == "noise") return 20.0 / get("frequency");
    // Two turns of the modulation, but never so many of the carrier that they blur.
    if (wave == "am" || wave == "fm") return std::clamp(2.0 / get("fmod"), 2.0 / get("frequency"), 60.0 / get("frequency"));
    return (wave == "pulse" ? get("delay") : 0.0) + 2.0 / get("frequency");
}

} // namespace simc

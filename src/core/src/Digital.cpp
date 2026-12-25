// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Digital.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace simc {

namespace {
std::string n(double v) { return toSpiceNumber(v); }

Logic logicNot(Logic a) {
    if (a == Logic::Low) return Logic::High;
    if (a == Logic::High) return Logic::Low;
    return Logic::Unknown;
}
// Floating inputs read as unknown inside a gate.
Logic clean(Logic a) { return a == Logic::HighZ ? Logic::Unknown : a; }

std::string delays(double tpd) { return "rise_delay=" + n(tpd) + " fall_delay=" + n(tpd); }
std::string ffDelays(double tpd) {
    return "clk_delay=" + n(tpd) + " set_delay=" + n(tpd) + " reset_delay=" + n(tpd) + " ic=0";
}
} // namespace

// --- DigitalComponent ---------------------------------------------------

std::vector<int> DigitalComponent::inputPins() const {
    std::vector<int> v;
    for (int i = 0; i < pinCount(); ++i)
        if (pins()[i].role == PinRole::Input) v.push_back(i);
    return v;
}

std::vector<int> DigitalComponent::outputPins() const {
    std::vector<int> v;
    for (int i = 0; i < pinCount(); ++i)
        if (pins()[i].role == PinRole::Output) v.push_back(i);
    return v;
}

std::vector<std::pair<double, std::vector<Logic>>> DigitalComponent::scheduleBetween(double from, double to) const {
    std::vector<std::pair<double, std::vector<Logic>>> ev;
    for (auto& e : schedule(to))
        if (e.first > from) ev.push_back(std::move(e));
    return ev;
}

std::optional<double> DigitalComponent::parameter(const std::string& key) const {
    if (key == "tpd") return tpd_;
    return std::nullopt;
}

bool DigitalComponent::setParameter(const std::string& key, double v) {
    if (key != "tpd" || !std::isfinite(v) || v <= 0 || v > 1) return false;
    tpd_ = v;
    return true;
}

std::string DigitalComponent::tag() const {
    std::string t;
    for (unsigned char c : reference())
        t += std::isalnum(c) ? static_cast<char>(std::tolower(c)) : '_';
    return "d_" + t;
}

void DigitalComponent::copyDigitalInto(DigitalComponent& target) const {
    copyBaseInto(target);
    target.tpd_ = tpd_;
}

// --- LogicGate ------------------------------------------------------------

LogicGate::LogicGate(std::string reference, Function f, int inputs)
    : DigitalComponent(std::move(reference)), fn_(f),
      inputs_(f == Function::Not || f == Function::Buffer ? 1 : std::clamp(inputs, 2, 4)) {
    static const char* names[] = {"A", "B", "C", "D"};
    for (int i = 0; i < inputs_; ++i) addPin(names[i], std::to_string(i + 1), PinRole::Input);
    addPin("Y", std::to_string(std::max(3, inputs_ + 1)), PinRole::Output);
}

std::string LogicGate::kindId() const {
    const std::string n = std::to_string(inputs_);
    switch (fn_) {
    case Function::And: return "and" + n;
    case Function::Or: return "or" + n;
    case Function::Nand: return "nand" + n;
    case Function::Nor: return "nor" + n;
    case Function::Xor: return "xor" + n;
    case Function::Xnor: return "xnor" + n;
    case Function::Not: return "not";
    case Function::Buffer: return "buffer";
    }
    return "and2";
}

std::unique_ptr<Component> LogicGate::clone() const {
    auto c = std::make_unique<LogicGate>(reference(), fn_, inputs_);
    copyDigitalInto(*c);
    return c;
}

std::vector<Logic> LogicGate::evaluate(const std::vector<Logic>& in) {
    const Logic a = clean(in.at(0));
    if (fn_ == Function::Not) return {logicNot(a)};
    if (fn_ == Function::Buffer) return {a};
    int high = 0, low = 0;
    for (int i = 0; i < inputs_; ++i) {
        const Logic v = clean(in.at(size_t(i)));
        high += v == Logic::High;
        low += v == Logic::Low;
    }
    Logic y = Logic::Unknown;
    switch (fn_) {
    case Function::And:
    case Function::Nand:
        if (low > 0) y = Logic::Low;
        else if (high == inputs_) y = Logic::High;
        break;
    case Function::Or:
    case Function::Nor:
        if (high > 0) y = Logic::High;
        else if (low == inputs_) y = Logic::Low;
        break;
    case Function::Xor:
    case Function::Xnor:
        if (high + low == inputs_) y = high % 2 ? Logic::High : Logic::Low;
        break;
    default: break;
    }
    if (fn_ == Function::Nand || fn_ == Function::Nor || fn_ == Function::Xnor) y = logicNot(y);
    return {y};
}

std::string LogicGate::spiceLine(const std::vector<std::string>& nodes) const {
    const std::string model = "m_" + tag();
    if (fn_ == Function::Not || fn_ == Function::Buffer)
        return spiceName() + " " + nodes[0] + " " + nodes[1] + " " + model;
    std::string text = spiceName() + " [";
    for (int i = 0; i < inputs_; ++i) text += (i ? " " : "") + nodes[size_t(i)];
    return text + "] " + nodes[size_t(inputs_)] + " " + model;
}

std::vector<std::string> LogicGate::spiceModelLines() const {
    static const char* names[] = {"d_and", "d_or", "d_nand", "d_nor", "d_xor", "d_xnor", "d_inverter", "d_buffer"};
    return {".model m_" + tag() + " " + names[static_cast<int>(fn_)] + "(" + delays(tpd_) + ")"};
}

// --- FlipFlop -------------------------------------------------------------

FlipFlop::FlipFlop(std::string reference, Type t) : DigitalComponent(std::move(reference)), type_(t) {
    switch (t) {
    case Type::D:
        addPin("D", "1", PinRole::Input);
        addPin("CLK", "2", PinRole::Input);
        break;
    case Type::JK:
        addPin("J", "1", PinRole::Input);
        addPin("CLK", "2", PinRole::Input);
        addPin("K", "3", PinRole::Input);
        break;
    case Type::T:
        addPin("T", "1", PinRole::Input);
        addPin("CLK", "2", PinRole::Input);
        break;
    case Type::SR:
        addPin("S", "1", PinRole::Input);
        addPin("R", "2", PinRole::Input);
        break;
    }
    addPin("Q", "5", PinRole::Output);
    addPin("Q\xCC\x85", "6", PinRole::Output); // Q with overline
    for (int i : outputPins()) setPinOptional(i, true); // using only one of them is normal
}

std::string FlipFlop::kindId() const {
    switch (type_) {
    case Type::D: return "dff";
    case Type::JK: return "jkff";
    case Type::T: return "tff";
    case Type::SR: return "srlatch";
    }
    return "dff";
}

std::unique_ptr<Component> FlipFlop::clone() const {
    auto c = std::make_unique<FlipFlop>(reference(), type_);
    copyDigitalInto(*c);
    return c;
}

void FlipFlop::reset() {
    q_ = Logic::Low;
    lastClock_ = Logic::Unknown;
}

std::vector<int> FlipFlop::controlPins() const {
    if (type_ == Type::SR) return inputPins();
    return {inputPins().at(1)}; // the clock
}

std::vector<Logic> FlipFlop::evaluate(const std::vector<Logic>& in) {
    if (type_ == Type::SR) {
        const Logic s = clean(in.at(0)), r = clean(in.at(1));
        if (s == Logic::High && r == Logic::Low) q_ = Logic::High;
        else if (s == Logic::Low && r == Logic::High) q_ = Logic::Low;
        else if (s == Logic::High && r == Logic::High) q_ = Logic::Unknown;
        else if (s == Logic::Unknown || r == Logic::Unknown) q_ = Logic::Unknown;
    } else {
        const Logic clk = in.at(1);
        const bool rising = lastClock_ == Logic::Low && clk == Logic::High;
        lastClock_ = clk;
        if (rising) {
            const Logic a = clean(in.at(0));
            switch (type_) {
            case Type::D: q_ = a; break;
            case Type::T:
                if (a == Logic::High) q_ = logicNot(q_);
                else if (a == Logic::Unknown) q_ = Logic::Unknown;
                break;
            case Type::JK: {
                const Logic k = clean(in.at(2));
                if (a == Logic::Unknown || k == Logic::Unknown) q_ = Logic::Unknown;
                else if (a == Logic::High && k == Logic::High) q_ = logicNot(q_);
                else if (a == Logic::High) q_ = Logic::High;
                else if (k == Logic::High) q_ = Logic::Low;
                break;
            }
            case Type::SR: break;
            }
        }
    }
    return {q_, logicNot(q_)};
}

std::string FlipFlop::spiceLine(const std::vector<std::string>& nd) const {
    const std::string model = " m_" + tag();
    switch (type_) {
    case Type::D: return spiceName() + " " + nd[0] + " " + nd[1] + " null null " + nd[2] + " " + nd[3] + model;
    case Type::T: return spiceName() + " " + nd[0] + " " + nd[1] + " null null " + nd[2] + " " + nd[3] + model;
    case Type::JK:
        return spiceName() + " " + nd[0] + " " + nd[2] + " " + nd[1] + " null null " + nd[3] + " " + nd[4] + model;
    case Type::SR:
        // The latch is always enabled: its enable input is tied to 1.
        return spiceName() + "_en " + tag() + "_en m_" + tag() + "_pu\n" + spiceName() + " " + nd[0] + " " +
               nd[1] + " " + tag() + "_en null null " + nd[2] + " " + nd[3] + model;
    }
    return {};
}

std::vector<std::string> FlipFlop::spiceModelLines() const {
    const std::string m = ".model m_" + tag();
    switch (type_) {
    case Type::D: return {m + " d_dff(" + ffDelays(tpd_) + ")"};
    case Type::T: return {m + " d_tff(" + ffDelays(tpd_) + ")"};
    case Type::JK: return {m + " d_jkff(" + ffDelays(tpd_) + ")"};
    case Type::SR:
        return {m + " d_srlatch(sr_delay=" + n(tpd_) + " enable_delay=" + n(tpd_) + " set_delay=" + n(tpd_) +
                    " reset_delay=" + n(tpd_) + " ic=0)",
                ".model m_" + tag() + "_pu d_pullup"};
    }
    return {};
}

// --- Counter4 --------------------------------------------------------------

Counter4::Counter4(std::string reference) : DigitalComponent(std::move(reference)) {
    addPin("CLK", "1", PinRole::Input);
    addPin("CLR", "2", PinRole::Input);
    addPin("Q0", "3", PinRole::Output);
    addPin("Q1", "4", PinRole::Output);
    addPin("Q2", "5", PinRole::Output);
    addPin("Q3", "6", PinRole::Output);
    for (int i : outputPins()) setPinOptional(i, true);
}

std::unique_ptr<Component> Counter4::clone() const {
    auto c = std::make_unique<Counter4>(reference());
    copyDigitalInto(*c);
    return c;
}

void Counter4::reset() {
    count_ = 0;
    lastClock_ = Logic::Unknown;
}

std::vector<int> Counter4::controlPins() const { return inputPins(); }

std::vector<Logic> Counter4::evaluate(const std::vector<Logic>& in) {
    const Logic clk = in.at(0);
    const Logic clr = in.at(1);
    const bool rising = lastClock_ == Logic::Low && clk == Logic::High;
    lastClock_ = clk;
    if (clr == Logic::High) {
        count_ = 0;
    } else if (rising) {
        count_ = (count_ + 1) & 0xF;
    }
    std::vector<Logic> out;
    for (int b = 0; b < 4; ++b)
        out.push_back(((count_ >> b) & 1) ? Logic::High : Logic::Low);
    return out;
}

std::string Counter4::spiceLine(const std::vector<std::string>& nd) const {
    // Synchronous counter from T flip-flops: T0 = 1, T1 = Q0, T2 = Q0·Q1,
    // T3 = Q0·Q1·Q2. CLR drives the asynchronous reset of every stage.
    const std::string t = tag(), a = spiceName();
    const std::string& clk = nd[0];
    const std::string& clr = nd[1];
    const std::string q[4] = {nd[2], nd[3], nd[4], nd[5]};
    std::string s;
    s += a + "_one " + t + "_one m_" + t + "_pu\n";
    s += a + "_a2 [" + q[0] + " " + q[1] + "] " + t + "_t2 m_" + t + "_and\n";
    s += a + "_a3 [" + t + "_t2 " + q[2] + "] " + t + "_t3 m_" + t + "_and\n";
    const std::string toggles[4] = {t + "_one", q[0], t + "_t2", t + "_t3"};
    for (int i = 0; i < 4; ++i) {
        s += a + "_f" + std::to_string(i) + " " + toggles[i] + " " + clk + " null " + clr + " " + q[i] + " " + t +
             "_n" + std::to_string(i) + " m_" + t + "_tff";
        if (i < 3) s += "\n";
    }
    return s;
}

std::vector<std::string> Counter4::spiceModelLines() const {
    const std::string t = tag();
    return {".model m_" + t + "_pu d_pullup", ".model m_" + t + "_and d_and(" + delays(tpd_) + ")",
            ".model m_" + t + "_tff d_tff(" + ffDelays(tpd_) + ")"};
}

// --- Mux2 ------------------------------------------------------------------

Mux2::Mux2(std::string reference) : DigitalComponent(std::move(reference)) {
    addPin("A", "1", PinRole::Input);
    addPin("B", "2", PinRole::Input);
    addPin("S", "3", PinRole::Input);
    addPin("Y", "4", PinRole::Output);
}

std::unique_ptr<Component> Mux2::clone() const {
    auto c = std::make_unique<Mux2>(reference());
    copyDigitalInto(*c);
    return c;
}

std::vector<Logic> Mux2::evaluate(const std::vector<Logic>& in) {
    const Logic a = clean(in.at(0)), b = clean(in.at(1)), s = clean(in.at(2));
    if (s == Logic::Low) return {a};
    if (s == Logic::High) return {b};
    return {a == Logic::Low && b == Logic::Low ? Logic::Low : Logic::Unknown};
}

std::string Mux2::spiceLine(const std::vector<std::string>& nd) const {
    const std::string t = tag(), a = spiceName();
    return a + "_inv " + nd[2] + " " + t + "_sn m_" + t + "_inv\n" +
           a + "_a " + "[" + nd[0] + " " + t + "_sn] " + t + "_x m_" + t + "_and\n" +
           a + "_b " + "[" + nd[1] + " " + nd[2] + "] " + t + "_y m_" + t + "_and\n" +
           a + "_o " + "[" + t + "_x " + t + "_y] " + nd[3] + " m_" + t + "_or";
}

std::vector<std::string> Mux2::spiceModelLines() const {
    const std::string t = tag(), d = "(" + delays(tpd_ / 2) + ")";
    return {".model m_" + t + "_inv d_inverter" + d, ".model m_" + t + "_and d_and" + d,
            ".model m_" + t + "_or d_or" + d};
}

// --- ClockSource -------------------------------------------------------------

ClockSource::ClockSource(std::string reference, double frequency)
    : DigitalComponent(std::move(reference)), frequency_(frequency) {
    addPin("CLK", "1", PinRole::Output);
}

std::unique_ptr<Component> ClockSource::clone() const {
    auto c = std::make_unique<ClockSource>(reference(), frequency_);
    copyDigitalInto(*c);
    return c;
}

std::optional<double> ClockSource::parameter(const std::string& key) const {
    if (key == "frequency") return frequency_;
    return std::nullopt;
}

bool ClockSource::setParameter(const std::string& key, double v) {
    if (key != "frequency" || !std::isfinite(v) || v <= 0) return false;
    frequency_ = v;
    return true;
}

// Low during the first half period, then rising edges at T/2 + k·T.
std::vector<std::pair<double, std::vector<Logic>>> ClockSource::schedule(double stop) const {
    std::vector<std::pair<double, std::vector<Logic>>> ev;
    const double half = 0.5 / frequency_;
    ev.push_back({0.0, {Logic::Low}});
    for (long k = 1; k * half <= stop && k < 50'000'000; ++k)
        ev.push_back({k * half, {k % 2 ? Logic::High : Logic::Low}});
    return ev;
}

std::vector<std::pair<double, std::vector<Logic>>> ClockSource::scheduleBetween(double from, double to) const {
    std::vector<std::pair<double, std::vector<Logic>>> ev;
    const double half = 0.5 / frequency_;
    for (long long k = std::max(1LL, static_cast<long long>(from / half)); k * half <= to; ++k)
        if (k * half > from) ev.push_back({k * half, {k % 2 ? Logic::High : Logic::Low}});
    return ev;
}

std::string ClockSource::spiceLine(const std::vector<std::string>& nd) const {
    const double period = 1.0 / frequency_;
    const double edge = std::min(1e-9, period / 1000);
    const std::string t = tag();
    return "V" + reference() + "_clk " + t + "_a 0 PULSE(0 1 " + n(period / 2) + " " + n(edge) + " " + n(edge) +
           " " + n(period / 2 - edge) + " " + n(period) + ")\n" + spiceName() + " [" + t + "_a] [" + nd[0] +
           "] m_" + t;
}

std::vector<std::string> ClockSource::spiceModelLines() const {
    return {".model m_" + tag() + " adc_bridge(in_low=0.5 in_high=0.5)"};
}

// --- LogicSwitch ---------------------------------------------------------------

LogicSwitch::LogicSwitch(std::string reference, bool high) : DigitalComponent(std::move(reference)), high_(high) {
    addPin("Y", "1", PinRole::Output);
}

std::unique_ptr<Component> LogicSwitch::clone() const {
    auto c = std::make_unique<LogicSwitch>(reference(), high_);
    copyDigitalInto(*c);
    return c;
}

std::optional<double> LogicSwitch::parameter(const std::string& key) const {
    if (key == "state") return high_ ? 1.0 : 0.0;
    return std::nullopt;
}

bool LogicSwitch::setParameter(const std::string& key, double v) {
    if (key != "state" || (v != 0.0 && v != 1.0)) return false;
    high_ = v == 1.0;
    return true;
}

std::vector<std::pair<double, std::vector<Logic>>> LogicSwitch::schedule(double) const {
    return {{0.0, {high_ ? Logic::High : Logic::Low}}};
}

std::string LogicSwitch::spiceLine(const std::vector<std::string>& nd) const {
    if (!liveSource().empty()) {
        // The level (0 or 1) comes from the external source.
        const std::string c = liveSource().substr(1);
        return liveSource() + " " + c + " 0 external\n" + spiceName() + " [" + c + "] [" + nd[0] + "] m_" + tag();
    }
    return spiceName() + " " + nd[0] + " m_" + tag();
}

std::vector<std::string> LogicSwitch::spiceModelLines() const {
    if (!liveSource().empty()) return {".model m_" + tag() + " adc_bridge(in_low=0.5 in_high=0.5)"};
    return {".model m_" + tag() + (high_ ? " d_pullup" : " d_pulldown")};
}

// --- LogicLed ------------------------------------------------------------------

LogicLed::LogicLed(std::string reference) : DigitalComponent(std::move(reference)) {
    addPin("A", "1", PinRole::Input);
}

std::unique_ptr<Component> LogicLed::clone() const {
    auto c = std::make_unique<LogicLed>(reference());
    copyDigitalInto(*c);
    return c;
}

// --- HexDisplay ----------------------------------------------------------------

HexDisplay::HexDisplay(std::string reference) : DigitalComponent(std::move(reference)) {
    for (int i = 0; i < 4; ++i) addPin("Q" + std::to_string(i), std::to_string(i + 1), PinRole::Input);
}

std::unique_ptr<Component> HexDisplay::clone() const {
    auto c = std::make_unique<HexDisplay>(reference());
    copyDigitalInto(*c);
    return c;
}

unsigned sevenSegmentPattern(int digit) {
    //                                 0     1     2     3     4     5     6     7
    static const unsigned pattern[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07,
                                       0x7F, 0x6F, 0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71};
    return digit >= 0 && digit < 16 ? pattern[digit] : 0;
}

} // namespace simc

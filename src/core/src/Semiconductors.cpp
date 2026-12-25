// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "simc/core/Semiconductors.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace simc {

bool Semiconductor::usesExternalModel() const {
    return ext_ && !ext_->text.empty() && effectivePrecision() == PrecisionLevel::Advanced;
}

std::string Semiconductor::subcktLine(const std::vector<std::string>& nodes) const {
    std::string s = spiceName();
    for (const auto& n : nodes) s += " " + n;
    return s + " " + ext_->name;
}

std::string Semiconductor::modelName() const {
    if (usesExternalModel() && !ext_->subckt) return ext_->name;
    std::string r = reference();
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return "m_" + r;
}

Semiconductor::Semiconductor(std::string reference, std::vector<ModelParam> params)
    : Component(std::move(reference)), params_(std::move(params)) {
    for (const auto& p : params_) values_.push_back(p.spiceDefault);
    // Semiconductors start at the intermediate level: every parameter the
    // user sets is used. Basic falls back to the SPICE defaults.
    setPrecision(PrecisionLevel::Intermediate);
}

std::optional<PrecisionLevel> Semiconductor::parameterLevel(const std::string& key) const {
    for (const auto& p : params_)
        if (key == p.key) return p.level;
    return std::nullopt;
}

std::optional<double> Semiconductor::defaultValue(const std::string& key) const {
    for (const auto& p : params_)
        if (key == p.key) return p.spiceDefault;
    return std::nullopt;
}

double Semiconductor::temperature() const {
    if (effectivePrecision() != PrecisionLevel::Advanced) return 27.0;
    return parameter("temp").value_or(27.0);
}

std::string Semiconductor::instanceTemperature() const {
    if (usesExternalSubckt()) return {};
    const double t = temperature();
    if (!parameter("temp") || std::fabs(t - 27.0) < 1e-9) return {};
    return " temp=" + toSpiceNumber(t);
}

std::vector<ParamInfo> Semiconductor::parameters() const {
    std::vector<ParamInfo> out;
    for (const auto& p : params_) out.push_back({p.key, p.unit});
    return out;
}

std::optional<double> Semiconductor::parameter(const std::string& key) const {
    for (size_t i = 0; i < params_.size(); ++i)
        if (key == params_[i].key) return values_[i];
    return std::nullopt;
}

void Semiconductor::setRaw(const std::string& key, double value) {
    for (size_t i = 0; i < params_.size(); ++i)
        if (key == params_[i].key) values_[i] = value;
}

bool Semiconductor::setParameter(const std::string& key, double value) {
    if (!std::isfinite(value)) return false;
    for (size_t i = 0; i < params_.size(); ++i) {
        if (key != params_[i].key) continue;
        // Only the threshold voltages and the temperature may be negative.
        if (value < 0.0 && key != "vto" && key != "temp") return false;
        if (key == "temp" && (value < -273.0 || value > 1000.0)) return false;
        if ((key == "n" || key == "bf" || key == "is" || key == "beta") && value <= 0.0) return false;
        values_[i] = value;
        return true;
    }
    return false;
}

std::vector<std::string> Semiconductor::spiceModelLines() const {
    // The whole block as one entry, so the netlist keeps it together and
    // writes it once even when several parts use it.
    if (usesExternalModel()) return {ext_->text};
    std::string line = ".model " + modelName() + " " + spiceModelType() + " (";
    bool first = true;
    const PrecisionLevel level = effectivePrecision();
    for (size_t i = 0; i < params_.size(); ++i) {
        if (!params_[i].inModel || (values_[i] == 0.0 && (omitWhenZero(params_[i].key) || params_[i].omitZero))) continue;
        // Parameters above the chosen level keep the SPICE default.
        if (int(params_[i].level) > int(level)) continue;
        line += std::string(first ? "" : " ") + params_[i].key + "=" + toSpiceNumber(values_[i]);
        first = false;
    }
    return {line + ")"};
}

namespace {

constexpr auto B = PrecisionLevel::Basic;
constexpr auto I = PrecisionLevel::Intermediate;
constexpr auto A = PrecisionLevel::Advanced;

// Temperature parameters (advanced level): saturation current exponent,
// energy gap, and the part's own temperature (on the element line).
void addThermal(std::vector<Semiconductor::ModelParam>& v, double xti, double eg) {
    v.push_back({"xti", "", xti, true, A});
    v.push_back({"eg", "eV", eg, true, A});
    v.push_back({"temp", "°C", 27.0, false, A});
}

std::vector<Semiconductor::ModelParam> diodeParams(Diode::Style s) {
    using S = Diode::Style;
    std::vector<Semiconductor::ModelParam> v;
    switch (s) {
    case S::Zener:
        v = {{"bv", "V", 5.1, true, B}, {"ibv", "A", 1e-3, true, B}, {"is", "A", 1e-14, true, B},
             {"n", "", 1.0, true, B},   {"rs", "Ω", 1.0, true, I},   {"cjo", "F", 0.0, true, I}};
        addThermal(v, 3.0, 1.11);
        return v;
    case S::Schottky:
        v = {{"is", "A", 1.6e-7, true, B}, {"n", "", 1.05, true, B},  {"rs", "Ω", 0.1, true, I},
             {"cjo", "F", 0.0, true, I},   {"m", "", 0.5, true, I},   {"bv", "V", 0.0, true, I, true},
             {"ibv", "A", 0.0, true, I, true}};
        addThermal(v, 2.0, 0.69);
        return v;
    case S::Led:
        v = {{"color", "", 0.0, false, B}, {"is", "A", 1e-18, true, B}, {"n", "", 2.0, true, B},
             {"rs", "Ω", 5.0, true, B}};
        addThermal(v, 3.0, 1.11);
        return v;
    case S::Standard: break;
    }
    v = {{"is", "A", 1e-14, true, B}, {"n", "", 1.0, true, B},   {"rs", "Ω", 0.0, true, I},
         {"cjo", "F", 0.0, true, I},  {"m", "", 0.5, true, I},   {"tt", "s", 0.0, true, I},
         {"bv", "V", 0.0, true, I, true}, {"ibv", "A", 0.0, true, I, true}};
    addThermal(v, 3.0, 1.11);
    return v;
}

std::vector<Semiconductor::ModelParam> bjtParams() {
    std::vector<Semiconductor::ModelParam> v = {
        {"bf", "", 100.0, true, B},  {"is", "A", 1e-16, true, B}, {"br", "", 1.0, true, I},
        {"vaf", "V", 0.0, true, I, true}, {"ikf", "A", 0.0, true, I, true}, {"rb", "Ω", 0.0, true, I},
        {"rc", "Ω", 0.0, true, I},   {"re", "Ω", 0.0, true, I},   {"cje", "F", 0.0, true, I},
        {"cjc", "F", 0.0, true, I},  {"tf", "s", 0.0, true, I}};
    addThermal(v, 3.0, 1.11);
    return v;
}

std::vector<Semiconductor::ModelParam> mosParams() {
    return {{"vto", "V", 0.0, true, B},   {"kp", "A/V²", 2e-5, true, B}, {"lambda", "1/V", 0.0, true, I},
            {"rd", "Ω", 0.0, true, I},    {"rs", "Ω", 0.0, true, I},     {"cgso", "F/m", 0.0, true, I},
            {"cgdo", "F/m", 0.0, true, I}, {"temp", "°C", 27.0, false, A}};
}

std::vector<Semiconductor::ModelParam> jfetParams() {
    return {{"vto", "V", -2.0, true, B}, {"beta", "A/V²", 1e-4, true, B}, {"lambda", "1/V", 0.0, true, I},
            {"rd", "Ω", 0.0, true, I},   {"rs", "Ω", 0.0, true, I},       {"cgs", "F", 0.0, true, I},
            {"cgd", "F", 0.0, true, I},  {"temp", "°C", 27.0, false, A}};
}

constexpr double kVt = 0.025865; // thermal voltage at 27 °C
constexpr double kLedN = 2.0, kLedRs = 5.0;

} // namespace

Diode::Diode(std::string reference, Style style)
    : Semiconductor(std::move(reference), diodeParams(style)), style_(style) {
    addPin("A", "1");
    addPin("K", "2");
    if (style == Style::Led) setParameter("color", Red);
}

std::string Diode::kindId() const {
    switch (style_) {
    case Style::Zener: return "zener";
    case Style::Schottky: return "schottky";
    case Style::Led: return "led";
    case Style::Standard: break;
    }
    return "diode";
}

std::unique_ptr<Component> Diode::clone() const {
    auto c = std::make_unique<Diode>(reference(), style_);
    copyBaseInto(*c);
    copyModelInto(*c);
    return c;
}

std::string Diode::spiceLine(const std::vector<std::string>& n) const {
    if (usesExternalSubckt()) return subcktLine(n);
    return spiceName() + " " + n[0] + " " + n[1] + " " + modelName() + instanceTemperature();
}

std::vector<std::string> Diode::choices(const std::string& key) const {
    if (style_ == Style::Led && key == "color") return {"red", "green", "blue", "yellow", "white"};
    return {};
}

double Diode::ledForwardVoltage(int color) {
    static const double vf[LedColorCount] = {1.95, 2.15, 3.05, 2.05, 3.10};
    return vf[std::clamp(color, 0, int(LedColorCount) - 1)];
}

bool Diode::setParameter(const std::string& key, double value) {
    if (key == "color") {
        if (style_ != Style::Led || value != std::floor(value) || value < 0 || value >= LedColorCount) return false;
        setRaw("color", value);
        // The colour sets a generic forward voltage at 10 mA:
        // Vf = n·Vt·ln(I/Is) + I·Rs.
        const double i = 10e-3;
        const double vj = ledForwardVoltage(int(value)) - i * kLedRs;
        setRaw("n", kLedN);
        setRaw("rs", kLedRs);
        setRaw("is", i * std::exp(-vj / (kLedN * kVt)));
        return true;
    }
    return Semiconductor::setParameter(key, value);
}

double Diode::currentAt(double v) const {
    const double is = parameter("is").value_or(1e-14);
    const double n = parameter("n").value_or(1.0);
    const double rs = parameter("rs").value_or(0.0);
    const double nvt = n * kVt;
    if (rs <= 0.0) return is * (std::exp(std::min(v / nvt, 80.0)) - 1.0);
    // Solve I = Is·(exp((V − I·Rs)/nVt) − 1) by bisection on the junction voltage.
    double lo = std::min(v, 0.0) - 1.0, hi = std::max(v, 0.0);
    for (int k = 0; k < 100; ++k) {
        const double vj = 0.5 * (lo + hi);
        const double ij = is * (std::exp(std::min(vj / nvt, 80.0)) - 1.0);
        if (vj + ij * rs > v) hi = vj;
        else lo = vj;
    }
    return (v - lo) / rs;
}

Bjt::Bjt(std::string reference, bool pnp)
    : Semiconductor(std::move(reference), bjtParams()), pnp_(pnp) {
    addPin("B", "1");
    addPin("C", "2");
    addPin("E", "3");
    setModelPinOrder({1, 0, 2}); // C B E
}

std::unique_ptr<Component> Bjt::clone() const {
    auto c = std::make_unique<Bjt>(reference(), pnp_);
    copyBaseInto(*c);
    copyModelInto(*c);
    return c;
}

std::string Bjt::spiceLine(const std::vector<std::string>& n) const {
    if (usesExternalSubckt()) return subcktLine(n);
    return spiceName() + " " + n[0] + " " + n[1] + " " + n[2] + " " + modelName() + instanceTemperature();
}

Mosfet::Mosfet(std::string reference, bool pChannel)
    : Semiconductor(std::move(reference), mosParams()), p_(pChannel) {
    addPin("G", "1");
    addPin("D", "2");
    addPin("S", "3");
    setModelPinOrder({1, 0, 2}); // D G S
}

std::unique_ptr<Component> Mosfet::clone() const {
    auto c = std::make_unique<Mosfet>(reference(), p_);
    copyBaseInto(*c);
    copyModelInto(*c);
    return c;
}

std::string Mosfet::spiceLine(const std::vector<std::string>& n) const {
    if (usesExternalSubckt()) return subcktLine(n);
    return spiceName() + " " + n[0] + " " + n[1] + " " + n[2] + " " + n[2] + " " + modelName() + instanceTemperature();
}

Jfet::Jfet(std::string reference, bool pChannel)
    : Semiconductor(std::move(reference), jfetParams()), p_(pChannel) {
    addPin("G", "1");
    addPin("D", "2");
    addPin("S", "3");
    setModelPinOrder({1, 0, 2}); // D G S
}

std::unique_ptr<Component> Jfet::clone() const {
    auto c = std::make_unique<Jfet>(reference(), p_);
    copyBaseInto(*c);
    copyModelInto(*c);
    return c;
}

std::string Jfet::spiceLine(const std::vector<std::string>& n) const {
    if (usesExternalSubckt()) return subcktLine(n);
    return spiceName() + " " + n[0] + " " + n[1] + " " + n[2] + " " + modelName() + instanceTemperature();
}

AnalogSwitch::AnalogSwitch(std::string reference, bool momentary)
    : Component(std::move(reference)), momentary_(momentary) {
    addPin("1", "1");
    addPin("2", "2");
}

std::unique_ptr<Component> AnalogSwitch::clone() const {
    auto c = std::make_unique<AnalogSwitch>(reference(), momentary_);
    copyBaseInto(*c);
    c->closed_ = closed_;
    return c;
}

std::optional<double> AnalogSwitch::parameter(const std::string& key) const {
    if (key == "state") return closed_ ? 1.0 : 0.0;
    return std::nullopt;
}

bool AnalogSwitch::setParameter(const std::string& key, double v) {
    if (key != "state" || (v != 0.0 && v != 1.0)) return false;
    closed_ = v == 1.0;
    return true;
}

std::string AnalogSwitch::spiceLine(const std::vector<std::string>& n) const {
    if (!liveSource().empty()) {
        // Conductance set by the external source (0 = open, 1 = closed).
        const std::string c = liveSource().substr(1);
        return liveSource() + " " + c + " 0 external\n" + "B" + spiceName() + " " +
               n[0] + " " + n[1] + " I=(V(" + n[0] + ")-V(" + n[1] + "))*(" + toSpiceNumber(1.0 / kOffOhms) + "+V(" + c +
               ")*" + toSpiceNumber(1.0 / kOnOhms - 1.0 / kOffOhms) + ")";
    }
    return spiceName() + " " + n[0] + " " + n[1] + " " + toSpiceNumber(closed_ ? kOnOhms : kOffOhms);
}

} // namespace simc

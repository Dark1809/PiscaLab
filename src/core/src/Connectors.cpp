// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Connectors.h"

#include "simc/core/Units.h"

#include <cmath>

namespace simc {

namespace {
const char* const kUsb = "conn-usbc";
}

const std::vector<ConnectorSpec>& Connector::specs() {
    static const std::vector<ConnectorSpec> all{
        {"conn-header", {}, 1, 1, 40, 6},
        {"conn-header2", {}, 2, 2, 20, 5},
        {"conn-socket", {}, 1, 1, 40, 6},
        {"conn-socket2", {}, 2, 2, 20, 5},
        {"conn-screw", {}, 1, 2, 12, 2},
        {"conn-jst", {}, 1, 2, 12, 2},
        // The 6-pin programming header of the AVR: odd pins on the left.
        {"conn-icsp", {"MISO", "VCC", "SCK", "MOSI", "RST", "GND"}, 2},
        // SW touches the "-" while nothing is plugged in.
        {"conn-dc", {"+", "-", "SW"}, 1, 0, 0, 0, true},
        {"conn-usbc", {"VBUS", "GND", "CC1", "CC2"}, 1, 0, 0, 0, true},
        // Tip, ring and sleeve.
        {"conn-audio", {"T", "R", "S"}},
    };
    return all;
}

const ConnectorSpec* Connector::spec(const std::string& kind) {
    for (const auto& s : specs())
        if (s.kind == kind) return &s;
    return nullptr;
}

Connector::Connector(const ConnectorSpec& spec, std::string reference) : Component(std::move(reference)), spec_(&spec) {
    if (spec.supply) voltage_ = spec.kind == kUsb ? 5.0 : 9.0;
    if (spec.most > 0) {
        makePins(spec.usual);
        return;
    }
    for (std::size_t i = 0; i < spec.pins.size(); ++i) {
        addPin(spec.pins[i], std::to_string(i + 1));
        // Only the supply itself is expected to be wired.
        setPinOptional(int(i), !spec.supply || i > 1);
    }
}

void Connector::makePins(int perRow) {
    perRow_ = perRow;
    clearPins();
    for (int i = 0; i < perRow * spec_->rows; ++i) {
        addPin(std::to_string(i + 1), std::to_string(i + 1));
        setPinOptional(i, true);
    }
}

std::unique_ptr<Component> Connector::clone() const {
    auto c = std::make_unique<Connector>(*spec_, reference());
    if (perRow_ > 0) c->makePins(perRow_);
    copyBaseInto(*c);
    c->voltage_ = voltage_;
    c->plug_ = plug_;
    return c;
}

std::vector<ParamInfo> Connector::parameters() const {
    if (perRow_ > 0) return {{spec_->rows == 2 ? "pinsPerRow" : "pins", ""}};
    if (!spec_->supply) return {};
    if (spec_->kind == kUsb) return {{"plug", ""}}; // always 5 V
    return {{"plug", ""}, {"voltage", "V"}};
}

std::optional<double> Connector::parameter(const std::string& key) const {
    if (perRow_ > 0 && key == (spec_->rows == 2 ? "pinsPerRow" : "pins")) return perRow_;
    if (spec_->supply && key == "plug") return plug_;
    if (spec_->supply && key == "voltage") return voltage_;
    return std::nullopt;
}

bool Connector::setParameter(const std::string& key, double value) {
    if (!std::isfinite(value) || !parameter(key)) return false;
    if (key == "voltage") {
        if (spec_->kind == kUsb || std::fabs(value) > 1e3) return false;
        voltage_ = value;
        return true;
    }
    if (value != std::floor(value)) return false;
    if (key == "plug") {
        if (value != 0.0 && value != 1.0) return false;
        plug_ = value;
        return true;
    }
    if (value < spec_->least || value > spec_->most) return false;
    if (int(value) != perRow_) makePins(int(value));
    return true;
}

std::vector<std::string> Connector::choices(const std::string& key) const {
    if (key == "plug" && spec_->supply) return {"plugged", "unplugged"};
    return {};
}

bool Connector::usesParameter(const std::string& key) const { return key != "voltage" || supplies(); }

bool Connector::turnOffSources() {
    voltage_ = 0.0;
    return spec_->supply;
}

std::string Connector::spiceLine(const std::vector<std::string>& nodes) const {
    const std::string name = spiceName();
    std::string out;
    if (!spec_->supply) {
        // Nothing but a path to ground, too weak to matter: a wire that goes
        // only to the connector still has a voltage to show. No node: the net
        // is purely digital.
        for (std::size_t i = 0; i < nodes.size(); ++i)
            if (!nodes[i].empty() && nodes[i] != "0") out += "R" + name + "_" + std::to_string(i + 1) + " " + nodes[i] + " 0 1e12\n";
        return out;
    }
    const auto resistor = [&](const char* suffix, const std::string& a, const std::string& b, double ohms) {
        out += "R" + name + suffix + " " + a + " " + b + " " + toSpiceNumber(ohms) + "\n";
    };
    const std::string &plus = nodes[0], &minus = nodes[1], inside = name + "_in";
    if (supplies()) {
        // A tiny resistance lets it share a net with a +5V terminal.
        out += name + " " + inside + " " + minus + " DC " + toSpiceNumber(voltage_) + "\n";
        resistor("", inside, plus, 1e-3);
    } else {
        resistor("", plus, minus, 1e9);
    }
    if (spec_->kind == kUsb) {
        // The source says it is there through a resistor on each CC (56 kΩ:
        // the default USB current).
        for (int i : {2, 3}) resistor(i == 2 ? "_cc1" : "_cc2", supplies() ? inside : minus, nodes[std::size_t(i)], supplies() ? 56e3 : 1e9);
    } else {
        resistor("_sw", nodes[2], minus, supplies() ? 1e9 : 1e-3);
    }
    return out;
}

} // namespace simc

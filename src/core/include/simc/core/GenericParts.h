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

#include <functional>
#include <map>

namespace simc {

// Parts of the basic library that are made of several SPICE elements or a
// behavioural source: thyristors, op-amp, regulator, transformer, function
// generator, controlled sources... Each kind is described by a Spec (pins,
// parameters, SPICE text), so adding one is a table entry, not a class.
//
// Parts with a subcircuit get one `.subckt` per instance, named after the
// reference ("s_u1"), so each instance keeps its own parameters.
class GenericPart final : public Component {
public:
    struct Param {
        const char* key;
        const char* unit;
        double def;
        double min; // inclusive
        double max; // inclusive
        std::vector<std::string> choices = {}; // option ids; value = index
    };
    using Values = std::vector<double>; // same order as Spec::params
    struct Spec {
        std::string kind;
        std::string refPrefix; // "U", "T", "V"...
        std::vector<std::string> pins;
        std::vector<Param> params;
        // Element line(s) for the nodes in pin order. For subcircuit parts
        // leave `element` empty and fill `subckt` with the body, written
        // with the pin names in lower case as node names.
        std::function<std::string(const std::string& name, const std::vector<std::string>& nodes, const Values&)> element;
        std::function<std::string(const Values&)> subckt;
        char prefix = 'X';
        // Parameters set to 0 to turn the part off when it is a source
        // (see Component::turnOffSources). Empty for other parts.
        std::vector<std::string> offParams = {};
        // Pins that may stay open without a warning, by name.
        std::vector<std::string> optionalPins = {};
        // Pins joined inside the part: pin name -> name of the joint
        // (see Component::tiedPins).
        std::map<std::string, std::string> ties = {};
        // Parameters the user changes while the simulation runs.
        std::vector<std::string> live = {};
    };

    static const Spec* spec(const std::string& kind);
    static const std::vector<Spec>& specs();

    GenericPart(const Spec& spec, std::string reference);
    std::string typeId() const override { return spec_->kind; }
    std::unique_ptr<Component> clone() const override;
    std::vector<ParamInfo> parameters() const override;
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double value) override;
    std::vector<std::string> choices(const std::string& key) const override;
    bool usesParameter(const std::string& key) const override;
    // The picked option of a list ("sine"), or empty.
    std::string option(const std::string& key) const;
    bool turnOffSources() override;
    std::string tiedPins(int pin) const override;
    bool supportsLiveControl() const override { return !spec_->live.empty(); }
    double liveValue() const override { return supportsLiveControl() ? liveValues().front() : 0.0; }
    // One value for each live parameter; a keypad has one for each key.
    std::vector<double> liveValues() const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> spiceModelLines() const override;

protected:
    char spicePrefix() const override { return spec_->prefix; }

private:
    std::string subcktName() const;
    const Spec* spec_;
    Values values_;
};

} // namespace simc

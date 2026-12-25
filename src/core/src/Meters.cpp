// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "simc/core/Meters.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <cctype>

namespace simc {

Meter::Meter(std::string reference) : Component(std::move(reference)) {
    addPin("+", "1");
    addPin("-", "2");
}

std::unique_ptr<Component> Voltmeter::clone() const {
    auto c = std::make_unique<Voltmeter>(reference());
    copyBaseInto(*c);
    return c;
}

std::string Voltmeter::spiceLine(const std::vector<std::string>& n) const {
    return spiceName() + " " + n[0] + " " + n[1] + " " + toSpiceNumber(kInputOhms);
}

std::unique_ptr<Component> Ammeter::clone() const {
    auto c = std::make_unique<Ammeter>(reference());
    copyBaseInto(*c);
    c->fuseBlown_ = fuseBlown_;
    return c;
}

std::string Ammeter::spiceLine(const std::vector<std::string>& n) const {
    std::string internal = reference();
    std::transform(internal.begin(), internal.end(), internal.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    internal += "_shunt";
    if (fuseBlown_) // open fuse: keep the source (for its current) on a dangling 1 TOhm path
        return spiceName() + " " + n[0] + " " + internal + " 0\nR" + reference() + "_fuse " + internal + " " +
               n[1] + " 1e12";
    return spiceName() + " " + n[0] + " " + internal + " 0\nR" + reference() + "_shunt " + internal + " " + n[1] +
           " " + toSpiceNumber(kShuntOhms);
}

} // namespace simc

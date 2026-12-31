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

#include "simc/pcb/Footprint.h"

#include "simc/core/Component.h"

#include <map>
#include <string>
#include <vector>

namespace simc::pcb {

// Pin of the symbol (by name) -> pad of the footprint. A pin may reach
// several pads ("1,39": two ground pads).
using PinMap = std::map<std::string, std::string>;

// A way of mounting a part on the board: the footprint and which pin goes
// where. The same package comes with different pin orders (a TO-92 can be
// E-B-C or C-B-E), so each order is a choice of its own.
struct FootprintChoice {
    std::string footprint;
    PinMap pins;
    std::string order;    // pins in pad order, when parts differ: "E-B-C"
    std::string examples; // part numbers made that way: "2N3904, PN2222A"
    bool operator==(const FootprintChoice& o) const { return footprint == o.footprint && pins == o.pins; }
};

// What a part of the drawing means for the board.
enum class BoardRole {
    Mounted,  // has at least one footprint
    Power,    // power terminal or generator: only names a net; the board needs a connector for it
    Nothing,  // ground symbol, voltmeter: nothing to solder
    Ideal     // ideal logic block: no real chip with these pins is known
};
BoardRole boardRole(const Component& c);

// Choices for a part, the usual one first. Empty unless it is Mounted.
std::vector<FootprintChoice> footprintChoices(const Component& c);

// Pads of `f` for each pin in order (pin i -> pad i + 1), as far as they go.
PinMap pinsInOrder(const Component& c, const Footprint& f);

} // namespace simc::pcb

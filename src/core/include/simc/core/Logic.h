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

#include <cstdint>
#include <string>
#include <vector>

namespace simc {

// Four-level logic: 0, 1, Z (high impedance, nobody drives) and X
// (unknown or conflict).
enum class Logic : std::uint8_t { Low, High, HighZ, Unknown };

char toChar(Logic l); // '0', '1', 'Z', 'X'

// Value of a net driven by several outputs. Z drivers are ignored; two
// different strong values give X (conflict).
Logic resolve(const std::vector<Logic>& drivers);

// A logic waveform: the value from `time` until the next event.
struct LogicEvent {
    double time = 0.0;
    Logic value = Logic::Unknown;
};
using LogicTrace = std::vector<LogicEvent>;

// Value of a trace at time t (Z before the first event).
Logic valueAt(const LogicTrace& trace, double t);

} // namespace simc

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Logic.h"

namespace simc {

char toChar(Logic l) {
    switch (l) {
    case Logic::Low: return '0';
    case Logic::High: return '1';
    case Logic::HighZ: return 'Z';
    case Logic::Unknown: return 'X';
    }
    return 'X';
}

Logic resolve(const std::vector<Logic>& drivers) {
    Logic out = Logic::HighZ;
    for (Logic d : drivers) {
        if (d == Logic::HighZ) continue;
        if (out == Logic::HighZ) out = d;
        else if (out != d) return Logic::Unknown;
    }
    return out;
}

Logic valueAt(const LogicTrace& trace, double t) {
    Logic v = Logic::HighZ;
    for (const auto& e : trace) {
        if (e.time > t) break;
        v = e.value;
    }
    return v;
}

} // namespace simc

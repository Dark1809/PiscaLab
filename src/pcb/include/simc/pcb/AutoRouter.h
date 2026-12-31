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

#include "simc/pcb/Board.h"

#include <functional>
#include <set>
#include <string>

namespace simc::pcb {

struct RouteOptions {
    // Only these nets; empty = all. The others are left as they are.
    std::set<std::string> nets;
    // First removes what is routed (but not the locked tracks and vias).
    bool restart = false;
};

struct RouteProgress {
    double fraction = 0; // 0..1, an estimate
    int round = 0;       // each round moves tracks out of the way of others
    int pending = 0;     // connections still crossing others, or not made
};

struct RouteReport {
    int made = 0;    // connections made now
    int missing = 0; // still to be made (of the nets asked for)
    int vias = 0;    // new ones
    double lengthMm = 0;
    bool stopped = false; // by the user: what was good so far stays
};

// Automatic routing. Tracks may cross at first, and the crossing places get
// dearer in each round until every connection finds a way of its own
// ("negotiated congestion", from the PathFinder algorithm for FPGAs). What
// was routed by hand is kept and gone around.
RouteReport autoRoute(Board& b, const RouteOptions& options, const std::function<bool(const RouteProgress&)>& progress = {});

} // namespace simc::pcb

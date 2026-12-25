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

#include <optional>
#include <vector>

namespace simc::instruments {

// Oscilloscope helpers (telas/Imagem 1). The screen has 10 horizontal and 8
// vertical divisions; every channel has its own volts per division and
// position, all share the time per division and the trigger.
constexpr int kScopeDivsX = 10;
constexpr int kScopeDivsY = 8;
// The trigger point sits one division from the left edge.
constexpr double kScopePretriggerDivs = 1.0;

// Smallest 1-2-5 step (…, 0.1, 0.2, 0.5, 1, 2, 5, 10, …) at or above x.
double niceStep(double x);
// All 1-2-5 steps from "from" to "to".
std::vector<double> stepsBetween(double from, double to);

struct ChannelScale {
    double perDiv = 1.0;   // units per division
    double position = 0.0; // where 0 sits, in divisions from the centre (+ = up)
};
// "Auto" button: the trace fills about six divisions, centred. With AC
// coupling the average is removed first.
ChannelScale autoScale(const std::vector<double>& values, bool acCoupled);
// Time per division so that the run, or about three periods of a periodic
// signal, fills the screen.
double autoTimePerDiv(const std::vector<double>& time, std::optional<double> period);

enum class TriggerMode { Auto, Single };
// Start of the screen for a trigger on "values" crossing "level".
//  * Single: the first crossing (a one-shot capture). nullopt if the signal
//    never crosses: the screen waits for the trigger.
//  * Auto: the last crossing that still fills the screen, like a running
//    scope showing the latest sweep. Without any crossing, the last
//    screen-width of the run.
std::optional<double> triggerStart(const std::vector<double>& time, const std::vector<double>& values, double level,
                                   bool rising, TriggerMode mode, double span);

} // namespace simc::instruments

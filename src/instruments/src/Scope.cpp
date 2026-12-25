// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "simc/instruments/Scope.h"

#include <algorithm>
#include <cmath>

namespace simc::instruments {

double niceStep(double x) {
    if (!(x > 0) || !std::isfinite(x)) return 1.0;
    const double p = std::pow(10.0, std::floor(std::log10(x)));
    for (double m : {1.0, 2.0, 5.0, 10.0})
        if (m * p >= x * (1 - 1e-9)) return m * p;
    return 10.0 * p;
}

std::vector<double> stepsBetween(double from, double to) {
    std::vector<double> out;
    for (double s = niceStep(from); s <= to * (1 + 1e-9); s = niceStep(s * 1.0001)) out.push_back(s);
    return out;
}

ChannelScale autoScale(const std::vector<double>& values, bool acCoupled) {
    ChannelScale cs;
    if (values.empty()) return cs;
    double mean = 0.0;
    if (acCoupled) {
        for (double v : values) mean += v;
        mean /= double(values.size());
    }
    const auto [lo, hi] = std::minmax_element(values.begin(), values.end());
    const double min = *lo - mean, max = *hi - mean;
    const double span = max - min;
    const double ref = std::max(std::fabs(max), std::fabs(min));
    cs.perDiv = niceStep(span > 1e-12 ? span / 6.0 : (ref > 1e-12 ? ref / 3.0 : 1.0));
    // Centre the trace; round the zero position to half divisions.
    const double mid = 0.5 * (max + min);
    cs.position = std::clamp(std::round(-mid / cs.perDiv * 2.0) / 2.0, -double(kScopeDivsY) / 2, double(kScopeDivsY) / 2);
    return cs;
}

double autoTimePerDiv(const std::vector<double>& time, std::optional<double> period) {
    if (time.size() < 2) return 1e-3;
    const double run = time.back() - time.front();
    double span = run;
    if (period && *period > 0 && 3.0 * *period < run) span = 3.0 * *period;
    return niceStep(span / kScopeDivsX);
}

std::optional<double> triggerStart(const std::vector<double>& time, const std::vector<double>& values, double level,
                                   bool rising, TriggerMode mode, double span) {
    if (time.size() != values.size() || time.size() < 2) return std::nullopt;
    const double pre = span * kScopePretriggerDivs / kScopeDivsX;
    std::vector<double> crossings;
    for (std::size_t k = 1; k < time.size(); ++k) {
        const double a = values[k - 1], b = values[k];
        const bool hit = rising ? (a < level && b >= level) : (a > level && b <= level);
        if (!hit) continue;
        const double f = b != a ? (level - a) / (b - a) : 0.0;
        crossings.push_back(time[k - 1] + f * (time[k] - time[k - 1]));
    }
    if (mode == TriggerMode::Single) {
        if (crossings.empty()) return std::nullopt;
        return crossings.front() - pre;
    }
    for (auto it = crossings.rbegin(); it != crossings.rend(); ++it)
        if (*it - pre + span <= time.back()) return *it - pre;
    if (!crossings.empty()) return crossings.front() - pre;
    return std::max(time.front(), time.back() - span);
}

} // namespace simc::instruments

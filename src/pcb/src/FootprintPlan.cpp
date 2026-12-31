// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/FootprintPlan.h"

#include <algorithm>
#include <cmath>

namespace simc::pcb {

namespace {
double upTo(double v, double step) { return std::ceil(v / step - 1e-6) * step; }
} // namespace

// Room for the leg to go in and for the tin to climb.
double FootprintPlan::drill() const { return surfaceMount ? 0 : upTo(lead + 0.3, 0.05); }

double FootprintPlan::padLength() const {
    // SMD: 0.35 mm to spare at the tip and at the heel of the leg.
    return surfaceMount ? upTo(foot + 0.7, 0.05) : upTo(std::max(drill() + 0.8, drill() * 1.6), 0.05);
}

double FootprintPlan::padWidth() const {
    const double wish = surfaceMount ? upTo(lead + 0.2, 0.05) : padLength();
    const double least = surfaceMount ? lead : drill() + 0.4;
    // Neighbours stay 0.2 mm apart whenever there is room.
    return pins > (kind == Kind::OneRow ? 1 : kind == Kind::TwoRows ? 2 : 4) ? std::max(least, std::min(wish, pitch - 0.2)) : wish;
}

Footprint drawFootprint(const FootprintPlan& plan, const std::string& name) {
    Footprint f;
    f.name = name;
    const double l = plan.padLength(), w = plan.padWidth(), d = plan.drill();
    // From the middle to the middle of the pads.
    const double out = plan.surfaceMount ? (plan.span - plan.foot) / 2 : plan.span / 2;
    auto pad = [&](double x, double y, bool sideways) {
        const int n = int(f.pads.size()) + 1;
        const bool square = plan.surfaceMount || n == 1;
        f.pads.push_back({std::to_string(n), {mm(x), mm(y)}, mm(sideways ? w : l), mm(sideways ? l : w),
                          square ? Pad::Form::Rect : Pad::Form::Oval, mm(d), true, {}});
    };
    if (plan.kind == FootprintPlan::Kind::OneRow) {
        for (int i = 0; i < plan.pins; ++i) pad((i - (plan.pins - 1) / 2.0) * plan.pitch, 0, true);
    } else {
        // Counterclockwise from the top left, as chips are numbered.
        const int sides = plan.kind == FootprintPlan::Kind::TwoRows ? 2 : 4;
        const int each = std::max(1, plan.pins / sides);
        const double first = -(each - 1) / 2.0 * plan.pitch;
        for (int s = 0; s < sides; ++s)
            for (int i = 0; i < each; ++i) {
                const double along = first + i * plan.pitch;
                if (sides == 2) pad(s ? out : -out, s ? -along : along, false);
                else if (s == 0) pad(-out, along, false);
                else if (s == 1) pad(along, out, true);
                else if (s == 2) pad(out, -along, false);
                else pad(-along, -out, true);
            }
    }
    if (plan.thermalWidth > 0 && plan.thermalHeight > 0)
        f.pads.push_back({std::to_string(f.pads.size() + 1), {0, 0}, mm(plan.thermalWidth), mm(plan.thermalHeight), Pad::Form::Rect, 0, true, {}});
    f.body = {mm(-plan.bodyWidth / 2), mm(-plan.bodyHeight / 2), mm(plan.bodyWidth / 2), mm(plan.bodyHeight / 2)};
    outlineFootprint(f);
    return f;
}

void outlineFootprint(Footprint& f) {
    f.silk.clear();
    Box all = f.body;
    for (const Pad& p : f.pads) all = all.united(p.shape().bounds());
    f.courtyard = all.grown(250);
    // Ink does not go over what is soldered.
    auto free = [&](Pt q) {
        return std::all_of(f.pads.begin(), f.pads.end(), [&](const Pad& p) { return gap(p.shape(), q) >= 200; });
    };
    const Box& b = f.body;
    const Pt corners[] = {{b.x0, b.y0}, {b.x1, b.y0}, {b.x1, b.y1}, {b.x0, b.y1}, {b.x0, b.y0}};
    if (b.width() > 0 && b.height() > 0)
        for (int side = 0; side < 4; ++side) {
            const Pt from = corners[side], to = corners[side + 1];
            const int steps = std::max(1, int(distance(from, to) / 50));
            std::optional<Pt> begin;
            Pt last;
            for (int i = 0; i <= steps; ++i) {
                const Pt q{Coord(from.x + (long long)(to.x - from.x) * i / steps), Coord(from.y + (long long)(to.y - from.y) * i / steps)};
                const bool ok = free(q);
                if (ok && !begin) begin = q;
                if (begin && (!ok || i == steps)) {
                    const Pt end = ok ? q : last;
                    if (distance(*begin, end) >= 200) f.silk.push_back({*begin, end});
                    begin.reset();
                }
                last = q;
            }
        }
    // A dot beside pad 1, on the first side with room.
    for (const Pad& p : f.pads) {
        if (p.number != "1") continue;
        const Box k = p.shape().bounds();
        for (Pt q : {Pt{k.x0 - 500, p.pos.y}, Pt{p.pos.x, k.y0 - 500}, Pt{p.pos.x, k.y1 + 500}, Pt{k.x1 + 500, p.pos.y}}) {
            const bool inside = b.width() > 0 && b.grown(100).contains(q);
            if (inside || !std::all_of(f.pads.begin(), f.pads.end(), [&](const Pad& o) { return gap(o.shape(), q) >= 350; })) continue;
            std::vector<Pt> dot;
            for (int i = 0; i <= 8; ++i) dot.push_back({q.x + Coord(std::lround(120 * std::cos(i * M_PI / 4))), q.y + Coord(std::lround(120 * std::sin(i * M_PI / 4)))});
            f.silk.push_back(std::move(dot));
            f.courtyard = f.courtyard.united({q.x - 250, q.y - 250, q.x + 250, q.y + 250});
            break;
        }
        break;
    }
}

std::vector<FootprintWarning> checkFootprint(const Footprint& f, int pins) {
    using P = FootprintProblem;
    std::vector<FootprintWarning> out;
    for (std::size_t i = 0; i < f.pads.size(); ++i) {
        const Pad& p = f.pads[i];
        if (p.plated && p.number.empty()) out.push_back({P::NoNumber, {}, {}, 0});
        if (p.drill && p.plated && (p.w <= p.drill + 2 * std::abs(p.slot.x) + 200 || p.h <= p.drill + 2 * std::abs(p.slot.y) + 200))
            out.push_back({P::NoCopper, p.number, {}, 0});
        if (p.drill && p.drill < 300) out.push_back({P::SmallHole, p.number, {}, 0});
        for (std::size_t j = i + 1; j < f.pads.size(); ++j)
            if (const Pad& q = f.pads[j]; p.number != q.number && gap(p.shape(), q.shape()) < 100) out.push_back({P::PadsTouch, p.number, q.number, 0});
    }
    if (const int n = int(f.padNumbers().size()); n < pins) out.push_back({P::FewPads, {}, {}, pins - n});
    return out;
}

} // namespace simc::pcb

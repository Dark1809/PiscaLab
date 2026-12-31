// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/BoardCheck.h"

#include "simc/pcb/BoardShape.h"
#include "simc/pcb/BoardSync.h"

#include <algorithm>

namespace simc::pcb {

std::vector<BoardIssue> checkBoard(const Board& b, const std::vector<Copper>& copper, const BoardLinks& links) {
    using C = BoardIssueCode;
    constexpr double kTolerance = 5; // rounding of the drawing, not a mistake
    constexpr double kHoleGap = 250; // between two drills, in any factory
    std::vector<BoardIssue> out;
    auto name = [&](const Copper& c) {
        if (c.kind != Copper::Kind::Pad) return b.netName(c.net);
        const BoardPart* p = b.part(c.id);
        const std::string& n = footprintOf(*p).pads[c.pad].number;
        return n.empty() ? p->reference : p->reference + "." + n;
    };

    std::vector<Box> bounds;
    for (const auto& c : copper) bounds.push_back(c.shape.bounds());
    std::set<std::pair<std::string, std::string>> told; // once per pair is enough
    for (std::size_t i = 0; i < copper.size(); ++i)
        for (std::size_t j = i + 1; j < copper.size(); ++j) {
            const Copper &p = copper[i], &q = copper[j];
            const Coord most = std::max(b.rules.clearance, Coord(kHoleGap));
            if (!bounds[i].grown(most).overlaps(bounds[j])) continue;
            const bool samePart = p.kind == Copper::Kind::Pad && q.kind == Copper::Kind::Pad && p.id == q.id;
            if (samePart) continue; // the package is what it is
            const Pt at = p.kind == Copper::Kind::Track ? q.at : p.at;
            const double holes = gap(p.hole(), q.hole());
            if (p.drill && q.drill && p.at != q.at && holes < kHoleGap - kTolerance)
                out.push_back({C::HolesTooClose, name(p), name(q), at, holes, 0, true});
            if (!(p.sides & q.sides) || (p.net == q.net && !p.net.empty())) continue;
            const double d = gap(p.shape, q.shape);
            if (d >= b.rules.clearance - kTolerance) continue;
            if (!told.insert({name(p) + (d > 0 ? "" : "!"), name(q)}).second) continue;
            // Where a track is the problem, point at it.
            Pt where = at;
            if (p.kind == Copper::Kind::Track && q.kind == Copper::Kind::Track) {
                double best = 1e18;
                for (int s = 0; s <= 50; ++s) {
                    const Pt m{Coord(p.shape.a.x + (double(p.shape.b.x) - p.shape.a.x) * s / 50), Coord(p.shape.a.y + (double(p.shape.b.y) - p.shape.a.y) * s / 50)};
                    if (const double g = gap(q.shape, m); g < best) best = g, where = m;
                }
            }
            out.push_back({d > 0 ? C::TooClose : C::Short, name(p), name(q), where, d, 0, d <= 0});
        }
    std::stable_sort(out.begin(), out.end(), [](const BoardIssue& x, const BoardIssue& y) { return x.serious && !y.serious; });

    std::map<std::string, BoardIssue> missing;
    for (const auto& m : links.missing) {
        auto& i = missing.try_emplace(m.net, BoardIssue{C::NotRouted, b.netName(m.net), {}, m.a, 0, 0, true}).first->second;
        ++i.count;
    }
    for (auto& [net, i] : missing) out.push_back(i);

    const Box& o = b.outline;
    // Thinnest long track of each net, where its current asks for more. A
    // short neck beside a pad is cooled by the wide copper around it.
    std::map<std::string, const Copper*> thin;
    for (const auto& c : copper) {
        if (c.kind != Copper::Kind::Track || c.net.empty() || distance(c.shape.a, c.shape.b) <= 3000) continue;
        if (c.shape.r * 2 >= b.currentWidth(c.net) - kTolerance) continue;
        auto& t = thin.try_emplace(c.net, &c).first->second;
        if (c.shape.r < t->shape.r) t = &c;
    }
    for (const auto& [net, c] : thin) out.push_back({C::ThinForCurrent, net, {}, c->at, double(c->shape.r) * 2, 0, false});

    const BoardEdge border(b);
    if (const auto at = crossedEdge(b)) out.push_back({C::CrossedOutline, {}, {}, *at, 0, 0, true});
    if (b.bare) out.push_back({C::NoOutline, {}, {}, o.center(), 0, 0, true});
    if (!b.bare && !b.figures.empty()) out.push_back({C::LooseFigures, {}, {}, b.figures[0].corners[0].at, 0, int(b.figures.size()), false});
    if (b.tooLarge() && !b.bare) out.push_back({C::TooLarge, {}, {}, o.center(), 0, 0, false});
    std::set<std::string> edge;
    for (std::size_t i = 0; i < copper.size(); ++i) {
        const Copper& c = copper[i];
        const double room = border.room(c.shape);
        if (!b.bare && room < b.rules.edge - kTolerance && c.plated) {
            const std::string who = c.kind == Copper::Kind::Pad ? b.part(c.id)->reference : b.netName(c.net);
            if (edge.insert(who).second) out.push_back({C::NearEdge, who, {}, c.at, 0, 0, room < 0});
        }
        if (c.kind == Copper::Kind::Track && c.shape.r * 2 < std::min(150, b.rules.track))
            out.push_back({C::ThinTrack, b.netName(c.net), {}, c.at, double(c.shape.r) * 2, 0, false});
    }
    for (const auto& p : b.parts) {
        const Footprint& f = footprintOf(p);
        if (f.pads.empty()) {
            out.push_back({C::NoFootprint, p.reference, {}, p.pos, 0, 0, true});
            continue;
        }
        const Box me = p.toBoard(f.courtyard);
        const Box body = p.toBoard(f.body);
        if (!b.bare && (!o.overlaps(me) || (!b.corners.empty() && !border.contains(body.center()) && border.room(body) < 0))) out.push_back({C::PartOutside, p.reference, {}, p.pos, 0, 0, true});
        for (const auto& q : b.parts)
            if (q.id > p.id && q.side == p.side && !q.footprint.empty() && me.overlaps(q.toBoard(footprintOf(q).courtyard)))
                out.push_back({C::PartsOverlap, p.reference, q.reference, me.center(), 0, 0, false});
        if (f.hasAntenna()) {
            const Box a = p.toBoard(f.antenna);
            const Shape s{Shape::Kind::Rect, {a.x0, a.y0}, {a.x1, a.y1}, 0};
            if (std::any_of(copper.begin(), copper.end(), [&](const Copper& c) {
                    return (c.kind != Copper::Kind::Pad || c.id != p.id) && gap(c.shape, s) <= 0;
                }))
                out.push_back({C::UnderAntenna, p.reference, {}, a.center(), 0, 0, false});
        }
        if (!b.rules.hasCopper(p.side) && f.surfaceMount())
            out.push_back({C::OtherSideOnly, p.reference, {}, p.pos, 0, 0, true});
    }
    if (const auto t = std::find_if(b.tracks.begin(), b.tracks.end(), [&](const Track& x) { return !b.rules.hasCopper(x.side); });
        t != b.tracks.end() && !b.rules.jumpers)
        out.push_back({C::OtherSideOnly, {}, {}, t->a, 0, 0, false});
    for (const auto& n : netsWithoutConnector(b)) out.push_back({C::NoConnector, b.netName(n), {}, o.center(), 0, 0, false});
    return out;
}

} // namespace simc::pcb

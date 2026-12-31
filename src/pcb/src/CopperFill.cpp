// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/CopperFill.h"

#include "simc/pcb/BoardShape.h"

#include <polyclipping/clipper.hpp>

#include <algorithm>

namespace simc::pcb {

namespace cl = ClipperLib;

namespace {

constexpr Coord kThinnest = 250; // narrower slivers of copper are left out
constexpr Coord kBridge = 500;   // the four bridges to a pad

cl::Path toPath(const std::vector<Pt>& pts) {
    cl::Path p;
    for (Pt q : pts) p.push_back({q.x, q.y});
    if (!cl::Orientation(p)) cl::ReversePath(p);
    return p;
}

std::vector<Pt> toPoints(const cl::Path& p) {
    std::vector<Pt> out;
    for (const auto& q : p) out.push_back({Coord(q.X), Coord(q.Y)});
    return out;
}

cl::Paths boolean(cl::ClipType op, const cl::Paths& a, const cl::Paths& b) {
    cl::Clipper c;
    c.AddPaths(a, cl::ptSubject, true);
    c.AddPaths(b, cl::ptClip, true);
    cl::Paths out;
    c.Execute(op, out, cl::pftNonZero, cl::pftNonZero);
    return out;
}

cl::Paths grow(const cl::Paths& p, double d) {
    cl::ClipperOffset o(2.0, 5.0);
    o.AddPaths(p, cl::jtRound, cl::etClosedPolygon);
    cl::Paths out;
    o.Execute(out, d);
    return out;
}

// Is p in the area (outline minus holes)?
bool inside(const cl::PolyNode& n, Pt p) {
    const cl::IntPoint q(p.x, p.y);
    if (cl::PointInPolygon(q, n.Contour) == 0) return false;
    for (const auto* hole : n.Childs)
        if (cl::PointInPolygon(q, hole->Contour) == 1) return false;
    return true;
}

} // namespace

std::vector<FillArea> computeFill(const Board& b, const std::vector<Copper>& items) {
    std::vector<FillArea> out;
    for (Side side : {Side::Top, Side::Bottom}) {
        if (!b.rules.hasCopper(side)) continue;
        const std::string& net = b.fill[int(side)];
        if (net.empty()) continue;
        FillArea area{side, net, {}};
        cl::Paths board;
        if (b.corners.empty()) {
            const Box o = b.outline.grown(-b.rules.edge);
            if (o.width() <= 0 || o.height() <= 0) continue;
            board.push_back(toPath({{o.x0, o.y0}, {o.x1, o.y0}, {o.x1, o.y1}, {o.x0, o.y1}}));
        } else {
            for (const auto& piece : boardInset(b, b.rules.edge)) {
                cl::Path path; // the way it turns says whether it is a hole
                for (Pt q : piece) path.push_back({q.x, q.y});
                board.push_back(std::move(path));
            }
        }
        const Coord clear = std::max(b.rules.clearance, 200);

        cl::Paths blocked, moats, bridges, own;
        std::vector<int> mine;
        for (int i = 0; i < int(items.size()); ++i) {
            const Copper& c = items[i];
            if (!(c.sides & maskOf(side))) continue;
            if (c.net != net) {
                blocked.push_back(toPath(c.shape.polygon(clear)));
                continue;
            }
            mine.push_back(i);
            own.push_back(toPath(c.shape.polygon()));
            if (c.kind != Copper::Kind::Pad) continue;
            // Joined all around, a pad takes the heat of the iron away.
            moats.push_back(toPath(c.shape.polygon(clear)));
            const Box pad = c.shape.bounds();
            const Pt m = pad.center();
            const Coord w = std::min({kBridge, pad.width(), pad.height()});
            const Box reach = pad.grown(clear + 50);
            bridges.push_back(toPath(Shape::rect(m, reach.width(), w).polygon()));
            bridges.push_back(toPath(Shape::rect(m, w, reach.height()).polygon()));
        }
        for (const auto& p : b.parts)
            if (const auto& f = footprintOf(p); f.hasAntenna()) {
                const Box k = p.toBoard(f.antenna);
                blocked.push_back(toPath({{k.x0, k.y0}, {k.x1, k.y0}, {k.x1, k.y1}, {k.x0, k.y1}}));
            }

        cl::Paths free = boolean(cl::ctDifference, board, blocked);
        cl::Paths sheet = boolean(cl::ctDifference, free, moats);
        sheet = grow(grow(sheet, -kThinnest / 2.0), kThinnest / 2.0);
        sheet = boolean(cl::ctIntersection, sheet, free);
        sheet = boolean(cl::ctUnion, sheet, boolean(cl::ctIntersection, bridges, free));
        // With its own pads and tracks, to see what hangs together.
        cl::Clipper c;
        c.AddPaths(sheet, cl::ptSubject, true);
        c.AddPaths(own, cl::ptClip, true);
        cl::PolyTree tree;
        c.Execute(cl::ctUnion, tree, cl::pftNonZero, cl::pftNonZero);
        for (const cl::PolyNode* n = tree.GetFirst(); n; n = n->GetNext()) {
            if (n->IsHole()) continue;
            FillArea::Island island;
            bool pad = false;
            for (int i : mine)
                if (inside(*n, items[i].at)) {
                    island.joined.push_back(i);
                    pad |= items[i].kind == Copper::Kind::Pad;
                }
            if (!pad) continue; // an island that nothing feeds
            island.outer = toPoints(n->Contour);
            for (const auto* h : n->Childs) island.holes.push_back(toPoints(h->Contour));
            area.islands.push_back(std::move(island));
        }
        out.push_back(std::move(area));
    }
    return out;
}

} // namespace simc::pcb

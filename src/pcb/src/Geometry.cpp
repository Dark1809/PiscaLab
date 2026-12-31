// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/Geometry.h"

#include <algorithm>
#include <cmath>

namespace simc::pcb {

double distance(Pt a, Pt b) { return std::hypot(double(a.x) - b.x, double(a.y) - b.y); }

Box Box::united(const Box& b) const {
    return {std::min(x0, b.x0), std::min(y0, b.y0), std::max(x1, b.x1), std::max(y1, b.y1)};
}

Shape Shape::rect(Pt c, Coord w, Coord h) {
    return {Kind::Rect, {c.x - w / 2, c.y - h / 2}, {c.x + w / 2, c.y + h / 2}, 0};
}

Shape Shape::oval(Pt c, Coord w, Coord h) {
    const Coord half = std::abs(w - h) / 2;
    if (w >= h) return {Kind::Capsule, {c.x - half, c.y}, {c.x + half, c.y}, h / 2};
    return {Kind::Capsule, {c.x, c.y - half}, {c.x, c.y + half}, w / 2};
}

Box Shape::bounds() const {
    return Box{std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)}.grown(kind == Kind::Rect ? 0 : r);
}

std::vector<Pt> Shape::polygon(Coord margin) const {
    std::vector<Pt> out;
    const Coord radius = margin + (kind == Kind::Rect ? 0 : r);
    // Arc of `radius` around c, from angle `from` (in quarter turns).
    auto arc = [&](Pt c, double from, double turns) {
        const int steps = radius == 0 ? 0 : std::max(4, int(8 * turns));
        for (int i = 0; i <= steps; ++i) {
            const double ang = (from + (steps ? turns * i / steps : 0)) * M_PI / 2;
            out.push_back({Coord(std::lround(c.x + radius * std::cos(ang))), Coord(std::lround(c.y + radius * std::sin(ang)))});
        }
    };
    if (kind == Kind::Rect) {
        arc({b.x, b.y}, 0, 1);
        arc({a.x, b.y}, 1, 1);
        arc({a.x, a.y}, 2, 1);
        arc({b.x, a.y}, 3, 1);
    } else {
        const double dir = a == b ? 0 : std::atan2(double(b.y) - a.y, double(b.x) - a.x) / (M_PI / 2);
        arc(b, dir - 1, 2);
        arc(a, dir + 1, 2);
    }
    out.erase(std::unique(out.begin(), out.end()), out.end());
    if (out.size() > 1 && out.front() == out.back()) out.pop_back();
    return out;
}

namespace {

double pointSegment(Pt p, Pt a, Pt b) {
    const double dx = double(b.x) - a.x, dy = double(b.y) - a.y;
    const double len = dx * dx + dy * dy;
    double t = len > 0 ? ((double(p.x) - a.x) * dx + (double(p.y) - a.y) * dy) / len : 0;
    t = std::clamp(t, 0.0, 1.0);
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

double cross(Pt o, Pt a, Pt b) {
    return (double(a.x) - o.x) * (double(b.y) - o.y) - (double(a.y) - o.y) * (double(b.x) - o.x);
}

double segmentSegment(Pt a, Pt b, Pt c, Pt d) {
    const double d1 = cross(c, d, a), d2 = cross(c, d, b), d3 = cross(a, b, c), d4 = cross(a, b, d);
    if (((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0)) && d1 != 0 && d2 != 0 && d3 != 0 && d4 != 0) return 0;
    return std::min({pointSegment(a, c, d), pointSegment(b, c, d), pointSegment(c, a, b), pointSegment(d, a, b)});
}

bool inside(const Shape& rect, Pt p) { return Box{rect.a.x, rect.a.y, rect.b.x, rect.b.y}.contains(p); }

double segmentRect(Pt a, Pt b, const Shape& rect) {
    if (inside(rect, a) || inside(rect, b)) return 0;
    const Pt c[4] = {rect.a, {rect.b.x, rect.a.y}, rect.b, {rect.a.x, rect.b.y}};
    double best = 1e18;
    for (int i = 0; i < 4; ++i) best = std::min(best, segmentSegment(a, b, c[i], c[(i + 1) % 4]));
    return best;
}

} // namespace

double gap(const Shape& s, const Shape& t) {
    double d = 0;
    if (s.kind == Shape::Kind::Rect && t.kind == Shape::Kind::Rect) {
        const double dx = std::max({0, s.a.x - t.b.x, t.a.x - s.b.x}), dy = std::max({0, s.a.y - t.b.y, t.a.y - s.b.y});
        d = std::hypot(dx, dy);
    } else if (s.kind == Shape::Kind::Rect) {
        d = segmentRect(t.a, t.b, s) - t.r;
    } else if (t.kind == Shape::Kind::Rect) {
        d = segmentRect(s.a, s.b, t) - s.r;
    } else {
        d = segmentSegment(s.a, s.b, t.a, t.b) - s.r - t.r;
    }
    return std::max(0.0, d);
}

double gap(const Shape& s, Pt p) { return gap(s, Shape::dot(p, 0)); }

std::vector<Pt> path45(Pt a, Pt b, bool diagonalFirst) {
    const int dx = b.x - a.x, dy = b.y - a.y;
    const int diagonal = std::min(std::abs(dx), std::abs(dy));
    const Pt step{dx < 0 ? -diagonal : diagonal, dy < 0 ? -diagonal : diagonal};
    const Pt corner = diagonalFirst ? a + step : b - step;
    std::vector<Pt> out{a};
    if (corner != a && corner != b) out.push_back(corner);
    if (b != a) out.push_back(b);
    return out;
}

} // namespace simc::pcb

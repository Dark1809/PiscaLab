// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/BoardShape.h"

#include <polyclipping/clipper.hpp>

#include <algorithm>
#include <cmath>

namespace simc::pcb {

namespace cl = ClipperLib;

namespace {

constexpr Coord kFull = mm(10000);     // "as round as it can be"
constexpr double kArcError = 10;       // micrometres between an arc and its pieces

Box boxAround(const std::vector<Pt>& line) {
    Box k{line.front().x, line.front().y, line.front().x, line.front().y};
    for (Pt p : line) k = {std::min(k.x0, p.x), std::min(k.y0, p.y), std::max(k.x1, p.x), std::max(k.y1, p.y)};
    return k;
}

double cross(Pt o, Pt a, Pt b) { return (double(a.x) - o.x) * (double(b.y) - o.y) - (double(a.y) - o.y) * (double(b.x) - o.x); }

int arcSteps(double r, double turn) {
    return std::max(1, int(std::ceil(std::fabs(turn) / (2 * std::acos(std::max(0.0, 1 - kArcError / std::max(r, kArcError)))))));
}

} // namespace

double SideArc::atX(double part) const { return x + r * std::cos(from + turn * part); }
double SideArc::atY(double part) const { return y + r * std::sin(from + turn * part); }

std::optional<SideArc> sideArc(Pt a, Pt b, Coord bend) {
    const double c = distance(a, b);
    if (!bend || c < 1) return {};
    const double nx = (double(b.y) - a.y) / c, ny = (double(a.x) - b.x) / c; // outwards
    const double s = bend, r = (c * c / 4 + s * s) / (2 * std::fabs(s)), off = s > 0 ? s - r : s + r;
    SideArc out{(double(a.x) + b.x) / 2 + nx * off, (double(a.y) + b.y) / 2 + ny * off, r, 0, 4 * std::atan(2 * s / c)};
    out.from = std::atan2(a.y - out.y, a.x - out.x);
    return out;
}

namespace {

// The same curve on a side that now has another length.
Coord bendFor(Coord bend, double was, double now) { return was < 1 ? 0 : Coord(std::lround(bend * now / was)); }

} // namespace

std::vector<Pt> boardSide(const std::vector<BoardCorner>& corners, int after) {
    const Pt a = corners[after].at, b = corners[(after + 1) % corners.size()].at;
    std::vector<Pt> out{a};
    if (const auto arc = sideArc(a, b, corners[after].bend)) {
        const int steps = (arcSteps(arc->r, arc->turn) + 1) / 2 * 2; // even: the middle is one of them
        for (int k = 1; k < steps; ++k) {
            const double t = arc->from + arc->turn * k / steps;
            out.push_back({Coord(std::lround(arc->x + arc->r * std::cos(t))), Coord(std::lround(arc->y + arc->r * std::sin(t)))});
        }
    }
    out.push_back(b);
    return out;
}

Pt sideMiddle(const std::vector<BoardCorner>& corners, int after) {
    const Pt a = corners[after].at, b = corners[(after + 1) % corners.size()].at;
    const double c = std::max(1.0, distance(a, b)), s = corners[after].bend;
    return {Coord(std::lround((double(a.x) + b.x) / 2 + (double(b.y) - a.y) / c * s)), Coord(std::lround((double(a.y) + b.y) / 2 + (double(a.x) - b.x) / c * s))};
}

Coord bendTowards(const std::vector<BoardCorner>& corners, int after, Pt to) {
    const Pt a = corners[after].at, b = corners[(after + 1) % corners.size()].at;
    const double c = distance(a, b);
    if (c < 1) return 0;
    const double s = ((to.x - (double(a.x) + b.x) / 2) * (double(b.y) - a.y) + (to.y - (double(a.y) + b.y) / 2) * (double(a.x) - b.x)) / c;
    return Coord(std::lround(std::clamp(s, -1.5 * c, 1.5 * c)));
}

Coord bendOnwards(const std::vector<BoardCorner>& corners, Pt to) {
    if (corners.size() < 2) return 0;
    const BoardCorner& from = corners[corners.size() - 2];
    const Pt a = from.at, b = corners.back().at;
    const double c = distance(a, b), l = distance(b, to);
    if (c < 1 || l < 1) return 0;
    // The way it arrives: the straight line, turned by half of the arc.
    const double half = 2 * std::atan(2.0 * from.bend / c);
    const double dx = (double(b.x) - a.x) / c, dy = (double(b.y) - a.y) / c;
    const double tx = dx * std::cos(half) - dy * std::sin(half), ty = dy * std::cos(half) + dx * std::sin(half);
    const double ex = (double(to.x) - b.x) / l, ey = (double(to.y) - b.y) / l;
    const double turn = std::atan2(tx * ey - ty * ex, tx * ex + ty * ey);
    return Coord(std::lround(std::clamp(l / 2 * std::tan(turn / 2), -1.5 * l, 1.5 * l)));
}

bool chamferCorner(std::vector<BoardCorner>& corners, int i, Coord d) {
    const int n = int(corners.size());
    if (i < 0 || i >= n || d <= 0) return false;
    const BoardCorner &before = corners[(i + n - 1) % n], &after = corners[(i + 1) % n];
    const Pt c = corners[i].at;
    const double la = distance(c, before.at), lb = distance(c, after.at);
    if (corners[i].bend || before.bend || d >= la || d >= lb) return false;
    const auto along = [&](Pt to, double l) { return Pt{Coord(std::lround(c.x + (double(to.x) - c.x) * d / l)), Coord(std::lround(c.y + (double(to.y) - c.y) * d / l))}; };
    const Pt first = along(before.at, la), second = along(after.at, lb);
    corners[i] = {first};
    corners.insert(corners.begin() + i + 1, BoardCorner{second});
    return true;
}

void moveCornerTo(std::vector<BoardCorner>& corners, int i, Pt to) {
    const int n = int(corners.size()), before = (i + n - 1) % n, after = (i + 1) % n;
    const double a = distance(corners[before].at, corners[i].at), b = distance(corners[i].at, corners[after].at);
    corners[i].at = to;
    corners[before].bend = bendFor(corners[before].bend, a, distance(corners[before].at, to));
    corners[i].bend = bendFor(corners[i].bend, b, distance(to, corners[after].at));
}

void splitSide(std::vector<BoardCorner>& corners, int after, Pt at) {
    const Pt a = corners[after].at, b = corners[(after + 1) % corners.size()].at;
    BoardCorner added{at};
    if (const auto arc = sideArc(a, b, corners[after].bend)) {
        // On the circle, as far along it as the point is.
        double part = std::fmod(std::atan2(at.y - arc->y, at.x - arc->x) - arc->from, 2 * M_PI);
        if (part * arc->turn < 0) part += arc->turn > 0 ? 2 * M_PI : -2 * M_PI;
        if (std::fabs(part) > std::fabs(arc->turn)) part = arc->turn / 2;
        added.at = {Coord(std::lround(arc->x + arc->r * std::cos(arc->from + part))), Coord(std::lround(arc->y + arc->r * std::sin(arc->from + part)))};
        corners[after].bend = Coord(std::lround(distance(a, added.at) / 2 * std::tan(part / 4)));
        added.bend = Coord(std::lround(distance(added.at, b) / 2 * std::tan((arc->turn - part) / 4)));
    }
    corners.insert(corners.begin() + after + 1, added);
}

std::vector<BoardCorner> handDrawn(const std::vector<Pt>& line, double tolerance) {
    if (line.empty()) return {};
    // Douglas and Peucker: only the points that the shape needs.
    std::vector<char> keep(line.size(), 0);
    keep.front() = keep.back() = 1;
    std::vector<std::pair<std::size_t, std::size_t>> todo{{0, line.size() - 1}};
    while (!todo.empty()) {
        const auto [from, to] = todo.back();
        todo.pop_back();
        double most = tolerance;
        std::size_t at = 0;
        for (std::size_t i = from + 1; i < to; ++i)
            if (const double d = gap(Shape::line(line[from], line[to], 0), line[i]); d > most) most = d, at = i;
        if (!at) continue;
        keep[at] = 1;
        todo.push_back({from, at});
        todo.push_back({at, to});
    }
    std::vector<BoardCorner> out;
    for (std::size_t i = 0; i < line.size(); ++i)
        if (keep[i] && (out.empty() || out.back().at != line[i])) out.push_back({line[i]});
    for (std::size_t i = 1; i + 1 < out.size(); ++i) {
        const Pt a = out[i - 1].at, c = out[i].at, b = out[i + 1].at;
        const double turn = std::remainder(std::atan2(double(b.y) - c.y, double(b.x) - c.x) - std::atan2(double(c.y) - a.y, double(c.x) - a.x), 2 * M_PI);
        if (std::fabs(turn) < M_PI / 3) out[i].radius = mm(500);
    }
    return out;
}

void turnClockwise(std::vector<BoardCorner>& corners) {
    const std::size_t n = corners.size();
    double area = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const auto side = boardSide(corners, int(i));
        for (std::size_t k = 1; k < side.size(); ++k) area += double(side[k - 1].x) * side[k].y - double(side[k].x) * side[k - 1].y;
    }
    if (area >= 0) return;
    std::vector<BoardCorner> out;
    for (std::size_t i = n; i-- > 0;) out.push_back({corners[i].at, corners[i].radius, -corners[(i + n - 1) % n].bend});
    corners = std::move(out);
}

std::vector<BoardCorner> cornersOf(const Board& b) {
    if (!b.corners.empty()) return b.corners;
    const Box& o = b.outline;
    return {{{o.x0, o.y0}}, {{o.x1, o.y0}}, {{o.x1, o.y1}}, {{o.x0, o.y1}}};
}

std::optional<SideArc> cornerArc(const std::vector<BoardCorner>& corners, int i) {
    const std::size_t n = corners.size();
    const Pt c = corners[i].at, before = corners[(i + n - 1) % n].at, after = corners[(i + 1) % n].at;
    const double la = distance(c, before), lb = distance(c, after);
    if (corners[i].radius <= 0 || corners[i].bend || corners[(i + n - 1) % n].bend || la < 1 || lb < 1) return {};
    const double ax = (before.x - c.x) / la, ay = (before.y - c.y) / la, bx = (after.x - c.x) / lb, by = (after.y - c.y) / lb;
    const double half = std::acos(std::clamp(ax * bx + ay * by, -1.0, 1.0)) / 2;
    if (half < 0.01 || half > M_PI / 2 - 0.001) return {}; // straight on, or straight back
    // Neighbours share the piece between them half and half.
    const double t = std::min({corners[i].radius / std::tan(half), la / 2, lb / 2}), r = t * std::tan(half);
    const double mx = ax + bx, my = ay + by, ml = std::hypot(mx, my), away = r / std::sin(half);
    const double ox = c.x + mx / ml * away, oy = c.y + my / ml * away;
    const double from = std::atan2(c.y + ay * t - oy, c.x + ax * t - ox), to = std::atan2(c.y + by * t - oy, c.x + bx * t - ox);
    return SideArc{ox, oy, r, from, std::remainder(to - from, 2 * M_PI)};
}

std::vector<Pt> boardEdge(const Board& b) {
    const auto corners = cornersOf(b);
    std::vector<Pt> out;
    const auto add = [&](double x, double y) {
        const Pt p{Coord(std::lround(x)), Coord(std::lround(y))};
        if (out.empty() || out.back() != p) out.push_back(p);
    };
    for (int i = 0; i < int(corners.size()); ++i) {
        if (const auto arc = cornerArc(corners, i)) {
            const int steps = arcSteps(arc->r, arc->turn);
            for (int k = 0; k <= steps; ++k) add(arc->atX(double(k) / steps), arc->atY(double(k) / steps));
            continue;
        }
        add(corners[i].at.x, corners[i].at.y);
        if (corners[i].bend)
            for (Pt p : boardSide(corners, i)) add(p.x, p.y);
    }
    while (out.size() > 1 && out.front() == out.back()) out.pop_back();
    return out;
}

void tidyCorners(Board& b) {
    if (b.corners.size() != 4) return;
    const Box o = b.outline;
    const auto first = std::find_if(b.corners.begin(), b.corners.end(), [&](const BoardCorner& c) { return c.at == Pt{o.x0, o.y0}; });
    if (first == b.corners.end()) return;
    std::rotate(b.corners.begin(), first, b.corners.end());
    Board plain;
    plain.outline = o;
    if (b.corners == cornersOf(plain)) b.corners.clear();
}

void setCorners(Board& b, std::vector<BoardCorner> corners) {
    if (corners.size() < 3) return;
    b.bare = false;
    b.corners = std::move(corners);
    b.outline = boxAround(boardEdge(b));
}

void removeEdge(Board& b) {
    b.bare = true;
    followParts(b);
}

void followParts(Board& b) {
    if (!b.bare) return;
    b.corners.clear();
    if (!b.parts.empty() || !b.tracks.empty() || !b.vias.empty()) b.fitOutline(mm(5));
}

BoardForm formOf(const Board& b) {
    if (b.corners.empty()) return BoardForm::Rectangle;
    if (b.corners.size() != 4) return BoardForm::Free;
    const Box& o = b.outline;
    const Pt box[4] = {{o.x0, o.y0}, {o.x1, o.y0}, {o.x1, o.y1}, {o.x0, o.y1}};
    for (int i = 0; i < 4; ++i)
        if (b.corners[i].at != box[i] || b.corners[i].bend || b.corners[i].radius != b.corners[0].radius) return BoardForm::Free;
    const Coord r = b.corners[0].radius;
    return r >= kFull ? BoardForm::Round : r > 0 ? BoardForm::Rounded : BoardForm::Free;
}

void setForm(Board& b, BoardForm form, Coord radius) {
    b.bare = false;
    if (form == BoardForm::Free) {
        b.corners = cornersOf(b);
        return;
    }
    b.corners.clear();
    if (form == BoardForm::Rectangle) return;
    auto corners = cornersOf(b);
    for (auto& c : corners) c.radius = form == BoardForm::Round ? kFull : std::max(radius, 1);
    setCorners(b, corners);
}

void stretchBoard(Board& b, Box to) {
    b.bare = false;
    if (b.corners.empty()) {
        b.outline = to;
        return;
    }
    // The radius of a corner stays, so a sharp one may take a second pass.
    for (int pass = 0; pass < 8 && !(b.outline.x0 == to.x0 && b.outline.y0 == to.y0 && b.outline.x1 == to.x1 && b.outline.y1 == to.y1); ++pass) {
        const Box from = b.outline;
        auto corners = b.corners;
        const std::size_t n = corners.size();
        for (auto& c : corners) {
            c.at.x = to.x0 + Coord(std::lround((double(c.at.x) - from.x0) * to.width() / std::max(1, from.width())));
            c.at.y = to.y0 + Coord(std::lround((double(c.at.y) - from.y0) * to.height() / std::max(1, from.height())));
        }
        for (std::size_t i = 0; i < n; ++i)
            corners[i].bend = bendFor(corners[i].bend, distance(b.corners[i].at, b.corners[(i + 1) % n].at), distance(corners[i].at, corners[(i + 1) % n].at));
        setCorners(b, std::move(corners));
    }
}

std::vector<std::vector<Pt>> boardInset(const Board& b, double by) {
    cl::Path p;
    for (Pt q : boardEdge(b)) p.push_back({q.x, q.y});
    cl::Paths simple;
    cl::SimplifyPolygon(p, simple, cl::pftNonZero);
    cl::ClipperOffset o(2.0, 5.0);
    o.AddPaths(simple, cl::jtRound, cl::etClosedPolygon);
    cl::Paths moved;
    if (by == 0) moved = simple;
    else o.Execute(moved, -by);
    std::vector<std::vector<Pt>> out;
    for (const auto& path : moved) {
        out.emplace_back();
        for (const auto& q : path) out.back().push_back({Coord(q.X), Coord(q.Y)});
    }
    return out;
}

std::optional<Pt> crossedEdge(const Board& b) {
    std::vector<Pt> c;
    if (std::any_of(b.corners.begin(), b.corners.end(), [](const BoardCorner& k) { return k.bend != 0; })) c = boardEdge(b);
    else
        for (const auto& k : b.corners) c.push_back(k.at);
    const std::size_t n = c.size();
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t j = i + 2; j < n; ++j) {
            if (i == 0 && j == n - 1) continue; // neighbours
            const Pt p = c[i], q = c[i + 1], r = c[j], s = c[(j + 1) % n];
            const double d1 = cross(p, q, r), d2 = cross(p, q, s), d3 = cross(r, s, p), d4 = cross(r, s, q);
            if ((d1 > 0) == (d2 > 0) || (d3 > 0) == (d4 > 0)) continue;
            const double t = d3 / (d3 - d4);
            return Pt{Coord(p.x + (q.x - p.x) * t), Coord(p.y + (q.y - p.y) * t)};
        }
    return {};
}

BoardEdge::BoardEdge(const Board& b) : line_(boardEdge(b)), box_(b.outline), rectangle_(b.corners.empty()) {}

bool BoardEdge::contains(Pt p) const {
    if (!box_.contains(p)) return false;
    if (rectangle_) return true;
    bool in = false;
    for (std::size_t i = 0, j = line_.size() - 1; i < line_.size(); j = i++) {
        const Pt a = line_[i], c = line_[j];
        if ((a.y > p.y) != (c.y > p.y) && p.x < (double(c.x) - a.x) * (double(p.y) - a.y) / (double(c.y) - a.y) + a.x) in = !in;
    }
    return in;
}

double BoardEdge::room(const Shape& s) const {
    const Box k = s.bounds();
    const double sides = std::min({k.x0 - box_.x0, k.y0 - box_.y0, box_.x1 - k.x1, box_.y1 - k.y1});
    if (rectangle_ || sides < 0) return sides;
    double least = 1e18;
    for (std::size_t i = 0, j = line_.size() - 1; i < line_.size(); j = i++) least = std::min(least, gap(s, Shape::line(line_[j], line_[i], 0)));
    // On the edge counts as outside only when it also goes past it.
    if (least > 0) return contains(s.a) ? least : -least;
    return contains(k.center()) && contains(s.a) && contains(s.b) ? 0 : -1;
}

std::optional<Coord> BoardEdge::ahead(const Box& k, Pt d) const {
    if (!d.x && !d.y) return {};
    if (rectangle_) return d.x ? (d.x > 0 ? box_.x1 - k.x1 : k.x0 - box_.x0) : (d.y > 0 ? box_.y1 - k.y1 : k.y0 - box_.y0);
    const Pt c = k.center();
    if (!contains(c)) return {};
    // The nearest point of the edge in front, over the whole width.
    double nearest = 1e18;
    const bool flat = d.x != 0;
    const double way = flat ? (d.x > 0 ? 1 : -1) : (d.y > 0 ? 1 : -1);
    const double lo = flat ? k.y0 : k.x0, hi = flat ? k.y1 : k.x1, start = flat ? c.x : c.y;
    const double face = way * (flat ? (d.x > 0 ? k.x1 : k.x0) : (d.y > 0 ? k.y1 : k.y0));
    for (std::size_t i = 0, j = line_.size() - 1; i < line_.size(); j = i++) {
        double u0 = flat ? line_[j].y : line_[j].x, u1 = flat ? line_[i].y : line_[i].x, v0 = flat ? line_[j].x : line_[j].y, v1 = flat ? line_[i].x : line_[i].y;
        if (u0 > u1) std::swap(u0, u1), std::swap(v0, v1);
        if (u1 < lo || u0 > hi) continue;
        const auto at = [&](double u) { return u1 > u0 ? v0 + (v1 - v0) * (u - u0) / (u1 - u0) : v0; };
        for (double v : u1 > u0 ? std::vector<double>{at(std::max(lo, u0)), at(std::min(hi, u1))} : std::vector<double>{v0, v1})
            if (way * v >= way * start) nearest = std::min(nearest, way * v);
    }
    if (nearest > 1e17) return {};
    return Coord(std::floor(nearest - face));
}

} // namespace simc::pcb

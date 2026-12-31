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

#include <vector>

namespace simc::pcb {

// Board coordinates are whole micrometres: x grows to the right and y
// downwards, seen from the top side of the board.
using Coord = int;
constexpr Coord mm(double v) { return Coord(v * 1000.0 + (v < 0 ? -0.5 : 0.5)); }
constexpr double toMm(double v) { return v / 1000.0; }

struct Pt {
    Coord x = 0;
    Coord y = 0;
    bool operator==(const Pt& o) const { return x == o.x && y == o.y; }
    bool operator!=(const Pt& o) const { return !(*this == o); }
    bool operator<(const Pt& o) const { return x != o.x ? x < o.x : y < o.y; }
    Pt operator+(const Pt& o) const { return {x + o.x, y + o.y}; }
    Pt operator-(const Pt& o) const { return {x - o.x, y - o.y}; }
};
double distance(Pt a, Pt b);

struct Box {
    Coord x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    Coord width() const { return x1 - x0; }
    Coord height() const { return y1 - y0; }
    bool contains(Pt p) const { return p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1; }
    bool contains(const Box& b) const { return b.x0 >= x0 && b.x1 <= x1 && b.y0 >= y0 && b.y1 <= y1; }
    bool overlaps(const Box& b) const { return x0 < b.x1 && b.x0 < x1 && y0 < b.y1 && b.y0 < y1; }
    Box grown(Coord d) const { return {x0 - d, y0 - d, x1 + d, y1 + d}; }
    Box united(const Box& b) const;
    Pt center() const { return {(x0 + x1) / 2, (y0 + y1) / 2}; }
};

// A piece of copper (or a hole): an upright rectangle, or a line with round
// ends of radius `r` (a dot when both ends are the same point).
struct Shape {
    enum class Kind { Rect, Capsule } kind = Kind::Capsule;
    Pt a, b; // Rect: opposite corners, a = top left
    Coord r = 0;

    static Shape rect(Pt center, Coord w, Coord h);
    static Shape oval(Pt center, Coord w, Coord h);
    static Shape line(Pt a, Pt b, Coord width) { return {Kind::Capsule, a, b, width / 2}; }
    static Shape dot(Pt c, Coord diameter) { return {Kind::Capsule, c, c, diameter / 2}; }
    Box bounds() const;
    // The outline grown by `margin`, with round corners, as a polygon.
    std::vector<Pt> polygon(Coord margin = 0) const;
};
// Gap between two shapes; 0 when they touch or overlap.
double gap(const Shape& s, const Shape& t);
double gap(const Shape& s, Pt p);

// Path from a to b with one straight and one 45 degree piece, as boards are
// drawn. `diagonalFirst` chooses which comes first.
std::vector<Pt> path45(Pt a, Pt b, bool diagonalFirst);

} // namespace simc::pcb

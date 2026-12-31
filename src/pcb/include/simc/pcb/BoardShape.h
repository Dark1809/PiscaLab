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

#include <optional>
#include <vector>

namespace simc::pcb {

// The shape of the board. Without corners it is the rectangle of
// Board::outline; with them, a closed line with round corners.
enum class BoardForm { Rectangle, Rounded, Round, Free };
BoardForm formOf(const Board& b);
// The same size in another form. Free keeps what is there, now with corners
// that can be moved.
void setForm(Board& b, BoardForm form, Coord radius = mm(3));
// New corners; Board::outline follows as the box around them.
void setCorners(Board& b, std::vector<BoardCorner> corners);
// Takes the edge away, and keeps the box of a board without one around its
// parts and tracks.
void removeEdge(Board& b);
void followParts(Board& b);
// The corners of the board, the four of a rectangle too.
std::vector<BoardCorner> cornersOf(const Board& b);
// One corner to another place. The sides that touch it keep their curve.
void moveCornerTo(std::vector<BoardCorner>& corners, int corner, Pt to);
// A new corner on the side after a corner. A curved side becomes two arcs of
// the same circle.
void splitSide(std::vector<BoardCorner>& corners, int after, Pt at);
// The side after a corner, from one corner to the next one, both included.
std::vector<Pt> boardSide(const std::vector<BoardCorner>& corners, int after);
// The middle of that side, and the bend that takes it as near as it goes to a
// point.
Pt sideMiddle(const std::vector<BoardCorner>& corners, int after);
Coord bendTowards(const std::vector<BoardCorner>& corners, int after, Pt to);
// The bend that makes the side from the last corner to `to` go on in the
// direction of the side before it.
Coord bendOnwards(const std::vector<BoardCorner>& corners, Pt to);
// Cuts a corner at this distance along both sides. False when it does not fit
// or a side is curved.
bool chamferCorner(std::vector<BoardCorner>& corners, int corner, Coord distance);
// Corners for a line drawn by a hand: what shakes less than `tolerance` is
// gone, gentle turns become curves and sharp ones stay sharp.
std::vector<BoardCorner> handDrawn(const std::vector<Pt>& line, double tolerance);
// The order in which outwards is outwards: clockwise, seen from the top.
void turnClockwise(std::vector<BoardCorner>& corners);
// Four sharp corners in line with the axes are the plain rectangle again, and
// any four start at the upper left, where the forms expect them.
void tidyCorners(Board& b);
// The circle of a curved side, and the one that rounds a corner: from its
// start angle, by `turn`. Nothing when it is straight, or sharp.
struct SideArc {
    double x, y, r, from, turn;
    double atX(double part) const;
    double atY(double part) const;
};
std::optional<SideArc> sideArc(Pt a, Pt b, Coord bend);
std::optional<SideArc> cornerArc(const std::vector<BoardCorner>& corners, int corner);
// Stretches the whole shape to another size.
void stretchBoard(Board& b, Box to);

// The edge as short straight pieces, closed (the last joins the first).
std::vector<Pt> boardEdge(const Board& b);
// The edge moved inwards by `by` (outwards when negative): what is left may
// be in several pieces. Holes come after what they are cut from, turning the
// other way.
std::vector<std::vector<Pt>> boardInset(const Board& b, double by);
// Does the line cross itself? Where.
std::optional<Pt> crossedEdge(const Board& b);

// Questions about the edge, asked many times.
class BoardEdge {
public:
    explicit BoardEdge(const Board& b);
    bool contains(Pt p) const;
    // Room left between a piece and the edge; negative when it is outside or
    // across the edge.
    double room(const Shape& s) const;
    double room(const Box& k) const { return room(Shape{Shape::Kind::Rect, {k.x0, k.y0}, {k.x1, k.y1}, 0}); }
    // Where the board ends going from the box in one direction (one of its
    // coordinates is zero): how far the box can go until it reaches the edge.
    // Nothing when the box is not on the board.
    std::optional<Coord> ahead(const Box& k, Pt direction) const;
    const std::vector<Pt>& line() const { return line_; }

private:
    std::vector<Pt> line_;
    Box box_;
    bool rectangle_;
};

} // namespace simc::pcb

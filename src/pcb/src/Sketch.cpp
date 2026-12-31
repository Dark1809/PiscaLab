// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/Sketch.h"

#include <algorithm>
#include <cmath>

namespace simc::pcb {

namespace {

constexpr double kTouch = 15;    // micrometres: closer than this is the same place
constexpr double kHalfWay = 2.8; // an arc that turns more goes in two pieces

struct Spot {
    double x, y;
};
Pt rounded(Spot s) { return {Coord(std::lround(s.x)), Coord(std::lround(s.y))}; }
double apart(Spot a, Spot b) { return std::hypot(a.x - b.x, a.y - b.y); }
Spot spot(Pt p) { return {double(p.x), double(p.y)}; }

// One straight or round piece of a figure.
struct Piece {
    Pt a, b;
    std::optional<SideArc> arc;

    double length() const { return arc ? arc->r * std::fabs(arc->turn) : distance(a, b); }
    Spot at(double t) const {
        if (t <= 0) return spot(a);
        if (t >= 1) return spot(b);
        if (arc) return {arc->atX(t), arc->atY(t)};
        return {a.x + (double(b.x) - a.x) * t, a.y + (double(b.y) - a.y) * t};
    }
    // How far along the nearest place to a point is; past the ends too when
    // it is on their way: under 0 only for a straight piece.
    double along(Spot s) const {
        if (!arc) {
            const double dx = double(b.x) - a.x, dy = double(b.y) - a.y;
            return ((s.x - a.x) * dx + (s.y - a.y) * dy) / (dx * dx + dy * dy);
        }
        double turn = (std::atan2(s.y - arc->y, s.x - arc->x) - arc->from) * (arc->turn > 0 ? 1 : -1);
        turn = std::fmod(turn, 2 * M_PI);
        if (turn < 0) turn += 2 * M_PI;
        return turn / std::fabs(arc->turn);
    }
    double nearest(Spot s) const {
        const double t = along(s);
        if (t >= 0 && t <= 1) return t;
        return apart(s, spot(a)) < apart(s, spot(b)) ? 0 : 1;
    }
    // Where on it a point is, if it is.
    std::optional<double> holds(Spot s) const {
        const double t = nearest(s);
        if (apart(at(t), s) > kTouch) return {};
        return t;
    }
};

Piece piece(Pt a, Pt b, Coord bend) { return {a, b, sideArc(a, b, bend)}; }

Coord bendOf(Pt a, Pt b, double turn) { return Coord(std::lround(distance(a, b) / 2 * std::tan(turn / 4))); }

std::vector<Piece> piecesOf(const Figure& f) {
    const auto& c = f.corners;
    const int n = int(c.size());
    std::vector<std::optional<SideArc>> round(n);
    std::vector<Pt> in(n), out(n);
    for (int i = 0; i < n; ++i) {
        in[i] = out[i] = c[i].at;
        if (!f.closed && (i == 0 || i == n - 1)) continue;
        round[i] = cornerArc(c, i);
        if (round[i]) in[i] = rounded({round[i]->atX(0), round[i]->atY(0)}), out[i] = rounded({round[i]->atX(1), round[i]->atY(1)});
    }
    std::vector<Piece> all;
    for (int i = 0; i < n; ++i) {
        if (round[i] && distance(in[i], out[i]) > 2) all.push_back({in[i], out[i], round[i]});
        if (i == n - 1 && !f.closed) break;
        if (const Pt to = in[(i + 1) % n]; distance(out[i], to) > 2) all.push_back(piece(out[i], to, c[i].bend));
    }
    return all;
}

// Where the whole lines or circles of two pieces cross.
std::vector<Spot> meet(const Piece& p, const Piece& q) {
    if (p.arc && !q.arc) return meet(q, p);
    std::vector<Spot> out;
    const double dx = double(p.b.x) - p.a.x, dy = double(p.b.y) - p.a.y;
    if (!p.arc && !q.arc) {
        const double ex = double(q.b.x) - q.a.x, ey = double(q.b.y) - q.a.y, d = dx * ey - dy * ex;
        if (std::fabs(d) < 1e-9 * std::hypot(dx, dy) * std::hypot(ex, ey)) return out;
        const double t = ((double(q.a.x) - p.a.x) * ey - (double(q.a.y) - p.a.y) * ex) / d;
        out.push_back({p.a.x + dx * t, p.a.y + dy * t});
    } else if (!p.arc) {
        const SideArc& c = *q.arc;
        const double l = std::hypot(dx, dy), ux = dx / l, uy = dy / l;
        const double middle = (c.x - p.a.x) * ux + (c.y - p.a.y) * uy;
        const double away = apart({p.a.x + ux * middle, p.a.y + uy * middle}, {c.x, c.y});
        if (away > c.r + kTouch / 3) return out;
        const double half = std::sqrt(std::max(0.0, c.r * c.r - away * away));
        for (double t : {middle - half, middle + half}) out.push_back({p.a.x + ux * t, p.a.y + uy * t});
    } else {
        const SideArc &c = *p.arc, &d = *q.arc;
        const double l = apart({c.x, c.y}, {d.x, d.y});
        if (l < kTouch || l > c.r + d.r + kTouch / 3 || l < std::fabs(c.r - d.r) - kTouch / 3) return out;
        const double t = (l * l + c.r * c.r - d.r * d.r) / (2 * l), half = std::sqrt(std::max(0.0, c.r * c.r - t * t));
        const double ux = (d.x - c.x) / l, uy = (d.y - c.y) / l;
        for (double side : {-half, half}) out.push_back({c.x + ux * t - uy * side, c.y + uy * t + ux * side});
    }
    return out;
}

std::vector<Spot> crossings(const Piece& p, const Piece& q) {
    std::vector<Spot> out;
    for (Spot s : meet(p, q))
        if (p.holds(s) && q.holds(s)) out.push_back(s);
    // An end that only touches the other one.
    for (Pt e : {p.a, p.b})
        if (q.holds(spot(e))) out.push_back(spot(e));
    for (Pt e : {q.a, q.b})
        if (p.holds(spot(e))) out.push_back(spot(e));
    return out;
}

bool neighbours(int i, int j, int n, bool closed) { return std::abs(i - j) <= 1 || (closed && std::abs(i - j) == n - 1); }

// The places where a figure is crossed, by others or by itself: which piece,
// and how far along.
std::vector<double> cutsOf(const std::vector<std::vector<Piece>>& all, const std::vector<Figure>& figures, int f) {
    const auto& mine = all[f];
    const int n = int(mine.size());
    std::vector<double> out;
    const auto cut = [&](int i, const Piece& other) {
        for (Spot s : crossings(mine[i], other)) {
            const double t = *mine[i].holds(s), l = mine[i].length();
            double at = i + t;
            if (t * l < kTouch) at = i;
            else if ((1 - t) * l < kTouch) at = i + 1;
            if (figures[f].closed && at >= n) at -= n;
            out.push_back(at);
        }
    };
    for (int i = 0; i < n; ++i) {
        for (int g = 0; g < int(all.size()); ++g)
            if (g != f)
                for (const Piece& q : all[g]) cut(i, q);
        for (int j = 0; j < n; ++j)
            if (!neighbours(i, j, n, figures[f].closed)) cut(i, mine[j]);
    }
    std::sort(out.begin(), out.end());
    const auto place = [&](double at) { return at >= n ? spot(mine[n - 1].b) : mine[int(at)].at(at - int(at)); };
    out.erase(std::unique(out.begin(), out.end(), [&](double a, double b) { return b - a < 1 && apart(place(a), place(b)) < 2 * kTouch; }), out.end());
    if (!figures[f].closed) out.erase(std::remove_if(out.begin(), out.end(), [&](double at) { return at <= 0 || at >= n; }), out.end());
    return out;
}

// The figure from one place to another, as an open line. A closed one may go
// on past its start.
Figure between(const std::vector<Piece>& pieces, double from, double to) {
    const int n = int(pieces.size());
    Figure out;
    Pt end;
    for (int k = int(std::floor(from)); k < to; ++k) {
        const Piece& p = pieces[((k % n) + n) % n];
        const double t0 = std::max(from - k, 0.0), t1 = std::min(to - k, 1.0);
        if ((t1 - t0) * p.length() < 1) continue;
        const double turn = p.arc ? p.arc->turn * (t1 - t0) : 0;
        const int parts = std::fabs(turn) > kHalfWay ? 2 : 1;
        for (int i = 0; i < parts; ++i) {
            const Pt a = rounded(p.at(t0 + (t1 - t0) * i / parts)), b = rounded(p.at(t0 + (t1 - t0) * (i + 1) / parts));
            out.corners.push_back({a, 0, p.arc ? bendOf(a, b, turn / parts) : 0});
            end = b;
        }
    }
    if (!out.corners.empty()) out.corners.push_back({end});
    return out;
}

Figure turned(const Figure& f) {
    Figure out;
    const int n = int(f.corners.size());
    for (int i = n - 1; i >= 0; --i) out.corners.push_back({f.corners[i].at, f.corners[i].radius, i > 0 ? -f.corners[i - 1].bend : 0});
    return out;
}

// Open lines whose ends are at the same place become one, unless three or more
// meet there.
void join(std::vector<Figure>& figures) {
    const auto endOf = [&](const Figure& f, int which) { return which ? f.corners.back().at : f.corners.front().at; };
    for (bool again = true; again;) {
        again = false;
        for (std::size_t f = 0; f < figures.size() && !again; ++f)
            for (int side = 0; side < 2 && !again; ++side) {
                if (figures[f].closed) continue;
                const Pt here = endOf(figures[f], side);
                std::vector<std::pair<std::size_t, int>> met;
                for (std::size_t g = 0; g < figures.size(); ++g)
                    if (!figures[g].closed)
                        for (int k : {0, 1})
                            if ((g != f || k != side) && distance(endOf(figures[g], k), here) <= 2 * kTouch) met.push_back({g, k});
                if (met.size() != 1) continue;
                const auto [g, k] = met[0];
                if (g == f) {
                    auto& c = figures[f].corners;
                    if (c.size() < 3) continue; // there and back
                    c.pop_back();
                    figures[f].closed = true;
                } else {
                    Figure first = side ? figures[f] : turned(figures[f]);
                    const Figure second = k ? turned(figures[g]) : figures[g];
                    first.corners.back().bend = second.corners.front().bend;
                    first.corners.insert(first.corners.end(), second.corners.begin() + 1, second.corners.end());
                    figures[f] = std::move(first);
                    figures.erase(figures.begin() + long(g));
                }
                again = true;
            }
    }
}

double areaOf(const Figure& f) {
    const auto line = figureLine(f);
    double sum = 0;
    for (std::size_t i = 1; i < line.size(); ++i) sum += double(line[i - 1].x) * line[i].y - double(line[i].x) * line[i - 1].y;
    return std::fabs(sum) / 2;
}

bool sameWay(const Piece& p, const Piece& q) { // one goes on where the other ends
    if (p.arc && q.arc) return apart({p.arc->x, p.arc->y}, {q.arc->x, q.arc->y}) < 100 && std::fabs(p.arc->r - q.arc->r) < 100;
    if (p.arc || q.arc) return false;
    const double ax = double(p.b.x) - p.a.x, ay = double(p.b.y) - p.a.y, bx = double(q.b.x) - q.a.x, by = double(q.b.y) - q.a.y;
    return ax * bx + ay * by > 0 && std::fabs(ax * by - ay * bx) < 1e-3 * std::hypot(ax, ay) * std::hypot(bx, by);
}

std::vector<std::vector<Piece>> allPieces(const std::vector<Figure>& figures) {
    std::vector<std::vector<Piece>> out;
    for (const auto& f : figures) out.push_back(piecesOf(f));
    return out;
}

OnFigure nearestOf(const std::vector<std::vector<Piece>>& all, Pt to) {
    OnFigure best;
    best.distance = 1e18;
    for (int f = 0; f < int(all.size()); ++f)
        for (int i = 0; i < int(all[f].size()); ++i) {
            const double t = all[f][i].nearest(spot(to));
            const Spot s = all[f][i].at(t);
            if (const double d = apart(s, spot(to)); d < best.distance) best = {f, i + t, d, rounded(s)};
        }
    return best;
}

} // namespace

std::vector<Figure> figuresOf(const Board& b) {
    std::vector<Figure> out;
    if (!b.bare) out.push_back({cornersOf(b), true});
    out.insert(out.end(), b.figures.begin(), b.figures.end());
    return out;
}

void setFigures(Board& b, std::vector<Figure> figures) {
    figures.erase(std::remove_if(figures.begin(), figures.end(), [](const Figure& f) { return f.corners.size() < 2; }), figures.end());
    join(figures);
    int edge = -1;
    double most = 0;
    for (int i = 0; i < int(figures.size()); ++i)
        if (figures[i].closed)
            if (const double a = areaOf(figures[i]); a > most * 1.000001) most = a, edge = i;
    if (edge < 0) {
        b.figures = std::move(figures);
        removeEdge(b);
        return;
    }
    auto corners = std::move(figures[edge].corners);
    figures.erase(figures.begin() + edge);
    b.figures = std::move(figures);
    if (!b.bare && corners == cornersOf(b)) return; // the same: its form stays
    while (corners.size() < 3) splitSide(corners, 0, sideMiddle(corners, 0)); // two arcs
    turnClockwise(corners);
    setCorners(b, std::move(corners));
    tidyCorners(b);
}

std::vector<Pt> figureLine(const Figure& f) {
    std::vector<Pt> out;
    for (const Piece& p : piecesOf(f)) {
        const int steps = p.arc ? std::max(2, int(std::ceil(std::fabs(p.arc->turn) / (2 * std::acos(std::max(0.0, 1 - 10 / std::max(p.arc->r, 10.0))))))) : 1;
        if (out.empty()) out.push_back(p.a);
        for (int k = 1; k <= steps; ++k) out.push_back(rounded(p.at(double(k) / steps)));
    }
    return out;
}

Box figureBox(const Figure& f) {
    const auto line = figureLine(f);
    if (line.empty()) return {};
    Box k{line[0].x, line[0].y, line[0].x, line[0].y};
    for (Pt p : line) k = {std::min(k.x0, p.x), std::min(k.y0, p.y), std::max(k.x1, p.x), std::max(k.y1, p.y)};
    return k;
}

OnFigure nearestFigure(const std::vector<Figure>& figures, Pt to) { return nearestOf(allPieces(figures), to); }

std::optional<Pt> holdOn(const std::vector<Figure>& figures, Pt near, double reach, bool pointsOnly) {
    // Only what passes near counts, so that many corners stay quick.
    std::vector<std::pair<Piece, std::pair<int, int>>> close;
    const auto all = allPieces(figures);
    for (int f = 0; f < int(all.size()); ++f)
        for (int i = 0; i < int(all[f].size()); ++i)
            if (apart(all[f][i].at(all[f][i].nearest(spot(near))), spot(near)) <= reach) close.push_back({all[f][i], {f, i}});
    std::optional<Pt> best;
    double least = reach;
    const auto offer = [&](Spot s) {
        if (const double d = apart(s, spot(near)); d <= least) least = d, best = rounded(s);
    };
    for (const auto& [p, id] : close) {
        offer(spot(p.a));
        offer(spot(p.b));
        offer(p.at(0.5));
        for (const auto& [q, other] : close)
            if (id < other)
                for (Spot s : crossings(p, q)) offer(s);
    }
    if (best || pointsOnly) return best;
    for (const auto& [p, id] : close) offer(p.at(p.nearest(spot(near))));
    return best;
}

std::optional<Figure> trimFigure(std::vector<Figure>& figures, Pt at, double reach) {
    const auto all = allPieces(figures);
    const OnFigure on = nearestOf(all, at);
    if (on.figure < 0 || on.distance > reach) return {};
    const auto& pieces = all[on.figure];
    const int n = int(pieces.size());
    const bool closed = figures[on.figure].closed;
    const auto cuts = cutsOf(all, figures, on.figure);
    double lo, hi;
    if (cuts.size() >= (closed ? 2u : 1u)) {
        const auto after = std::upper_bound(cuts.begin(), cuts.end(), on.at);
        lo = after != cuts.begin() ? *(after - 1) : closed ? cuts.back() - n : 0;
        hi = after != cuts.end() ? *after : closed ? cuts.front() + n : n;
    } else {
        // The side alone, all of it: an arc may be in several pieces.
        int first = std::min(int(on.at), n - 1), last = first;
        const auto next = [&](int i) { return closed || (i >= 0 && i < n); };
        const auto get = [&](int i) -> const Piece& { return pieces[((i % n) + n) % n]; };
        while (last - first + 1 < n && next(first - 1) && sameWay(get(first - 1), get(first))) --first;
        while (last - first + 1 < n && next(last + 1) && sameWay(get(last), get(last + 1))) ++last;
        lo = first;
        hi = last + 1;
    }
    Figure gone = between(pieces, lo, hi);
    std::vector<Figure> left;
    if (closed) left.push_back(between(pieces, hi, lo + n));
    else left = {between(pieces, 0, lo), between(pieces, hi, n)};
    figures.erase(figures.begin() + on.figure);
    for (auto& f : left)
        if (f.corners.size() >= 2) figures.push_back(std::move(f));
    return gone;
}

std::optional<Figure> extendFigure(std::vector<Figure>& figures, Pt at, double reach) {
    const OnFigure on = nearestFigure(figures, at);
    if (on.figure < 0 || on.distance > reach || figures[on.figure].closed) return {};
    // The end wanted goes last.
    const Figure& was = figures[on.figure];
    const bool start = distance(was.corners.front().at, at) < distance(was.corners.back().at, at);
    Figure line = start ? turned(was) : was;
    const auto mine = piecesOf(line);
    if (mine.empty()) return {};
    const Piece last = mine.back();
    const double length = last.length();
    double best = last.arc ? 2 * M_PI / std::fabs(last.arc->turn) : 1e18; // once around at most
    std::optional<Spot> to;
    const auto look = [&](const Piece& q) {
        auto places = meet(last, q);
        places.push_back(spot(q.a));
        places.push_back(spot(q.b));
        for (Spot s : places) {
            if (!q.holds(s)) continue;
            const double t = last.along(s);
            const bool onWay = last.arc ? std::fabs(apart(s, {last.arc->x, last.arc->y}) - last.arc->r) <= kTouch
                                        : apart(s, {last.a.x + (double(last.b.x) - last.a.x) * t, last.a.y + (double(last.b.y) - last.a.y) * t}) <= kTouch;
            if (onWay && (t - 1) * length > 2 * kTouch && t < best) best = t, to = s;
        }
    };
    for (int f = 0; f < int(figures.size()); ++f)
        if (f != on.figure)
            for (const Piece& q : piecesOf(figures[f])) look(q);
    for (std::size_t i = 0; i + 1 < mine.size(); ++i) look(mine[i]);
    if (!to) return {};
    Figure added;
    const Pt end = rounded(*to);
    if (last.arc) {
        Piece longer = last;
        longer.arc->from += last.arc->turn;
        longer.arc->turn *= best - 1;
        longer.a = last.b;
        longer.b = end;
        added = between({longer}, 0, 1);
        line.corners.back().bend = added.corners.front().bend;
        line.corners.insert(line.corners.end(), added.corners.begin() + 1, added.corners.end());
    } else {
        added.corners = {{last.b}, {end}};
        line.corners.back().at = end;
    }
    figures[on.figure] = std::move(line);
    return added;
}

} // namespace simc::pcb

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Boards that are not a rectangle: everything has to stay inside the line.

#include "simc/pcb/AutoRouter.h"
#include "simc/pcb/BoardCheck.h"
#include "simc/pcb/BoardShape.h"
#include "simc/pcb/BoardSync.h"
#include "simc/pcb/Gerber.h"
#include "simc/pcb/Milling.h"
#include "simc/pcb/Model3D.h"
#include "simc/pcb/Placement.h"
#include "simc/pcb/Sketch.h"

#include "Examples.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>

using namespace simc;
using namespace simc::pcb;
using Catch::Approx;

namespace {

double area(const std::vector<Pt>& line) {
    double sum = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const Pt p = line[i], q = line[(i + 1) % line.size()];
        sum += toMm(p.x) * toMm(q.y) - toMm(q.x) * toMm(p.y);
    }
    return std::fabs(sum) / 2;
}

Board shaped(const std::string& form, Box k = {0, 0, mm(60), mm(40)}) {
    Board b;
    b.outline = k;
    const Coord w = k.width(), h = k.height();
    const auto at = [&](double x, double y) { return Pt{k.x0 + Coord(w * x), k.y0 + Coord(h * y)}; };
    if (form == "round") setForm(b, BoardForm::Round);
    if (form == "rounded") setForm(b, BoardForm::Rounded, mm(6));
    if (form == "L") setCorners(b, {{at(0, 0)}, {at(1, 0)}, {at(1, 0.6), mm(2)}, {at(0.55, 0.6), mm(3)}, {at(0.55, 1)}, {at(0, 1)}});
    if (form == "notch") setCorners(b, {{at(0, 0)}, {at(0.4, 0)}, {at(0.4, 0.3)}, {at(0.6, 0.3)}, {at(0.6, 0)}, {at(1, 0)}, {at(1, 1)}, {at(0, 1)}});
    if (form == "slanted") setCorners(b, {{at(0.25, 0)}, {at(0.75, 0)}, {at(1, 0.5)}, {at(0.75, 1)}, {at(0.25, 1)}, {at(0, 0.5)}});
    // Curved sides: one outwards, one inwards.
    if (form == "curved") setCorners(b, {{at(0, 0)}, {at(1, 0), 0, Coord(w * 0.15)}, {at(1, 1)}, {at(0, 1), 0, -Coord(h * 0.12)}});
    return b;
}

const std::vector<std::string> kForms{"round", "rounded", "L", "notch", "slanted", "curved"};

} // namespace

TEST_CASE("The forms of the board", "[outline]") {
    Board b;
    CHECK(formOf(b) == BoardForm::Rectangle);
    CHECK(area(boardEdge(b)) == Approx(2400));
    setForm(b, BoardForm::Rounded, mm(5));
    CHECK(formOf(b) == BoardForm::Rounded);
    CHECK(area(boardEdge(b)) == Approx(2400 - (4 - M_PI) * 25).epsilon(0.001));
    CHECK(b.outline.width() == mm(60));

    // As round as it can be: a pill, and a circle on a square.
    setForm(b, BoardForm::Round);
    CHECK(formOf(b) == BoardForm::Round);
    CHECK(area(boardEdge(b)) == Approx(M_PI * 400 + 20 * 40).epsilon(0.001));
    stretchBoard(b, {0, 0, mm(40), mm(40)});
    CHECK(formOf(b) == BoardForm::Round);
    CHECK(area(boardEdge(b)) == Approx(M_PI * 400).epsilon(0.001));

    setForm(b, BoardForm::Rectangle);
    CHECK(b.corners.empty());
    setForm(b, BoardForm::Free);
    CHECK(b.corners.size() == 4);
    CHECK(formOf(b) == BoardForm::Free);

    for (const auto& form : kForms) {
        CAPTURE(form);
        Board s = shaped(form);
        CHECK(!crossedEdge(s));
        const Box to{mm(-10), mm(5), mm(80), mm(55)};
        stretchBoard(s, to);
        CHECK(s.outline.x0 == to.x0);
        CHECK(s.outline.y1 == to.y1);
    }
    b = shaped("L");
    std::swap(b.corners[1], b.corners[2]);
    CHECK(crossedEdge(b));
}

TEST_CASE("Inside, outside and how far", "[outline]") {
    const Board b = shaped("L"); // 60 x 40, the arm goes down to 24 mm and starts at 33 mm
    const BoardEdge e(b);
    CHECK(e.contains({mm(50), mm(10)}));
    CHECK(e.contains({mm(10), mm(35)}));
    CHECK(!e.contains({mm(50), mm(35)}));
    CHECK(e.room(Shape::dot({mm(50), mm(20)}, mm(2))) == Approx(3000));
    CHECK(e.room(Shape::dot({mm(50), mm(23.5)}, mm(2))) <= 0);
    CHECK(e.room(Shape::dot({mm(50), mm(30)}, mm(2))) < 0);
    CHECK(e.room(Shape::line({mm(10), mm(38)}, {mm(55), mm(20)}, 200)) <= 0); // across the inside corner
    CHECK(e.ahead(Box{mm(40), mm(10), mm(44), mm(14)}, {0, 1}) == mm(10));
    CHECK(e.ahead(Box{mm(40), mm(10), mm(44), mm(14)}, {1, 0}) == mm(16));
    CHECK(!e.ahead(Box{mm(50), mm(30), mm(54), mm(34)}, {1, 0}));
}

TEST_CASE("The automatic board stays inside any shape", "[outline]") {
    for (const auto& form : kForms)
        for (bool home : {false, true}) {
            CAPTURE(form, home);
            Board b = shaped(form, {0, 0, mm(80), mm(70)});
            if (home) b.rules = Rules::homeMade();
            const auto before = b.corners;
            syncBoard(b, ui::Examples::supplyBoard());
            CHECK(buildBoard(b) == 0);
            // The shape belongs to the user; round corners only follow the size.
            if (form == "rounded") CHECK((formOf(b) == BoardForm::Rounded && b.corners[0].radius == mm(6)));
            else CHECK(b.corners == before);
            b.fill[1] = "0";
            const auto copper = b.copper();
            const auto fill = computeFill(b, copper);
            for (const auto& i : checkBoard(b, copper, findLinks(b, copper, fill))) {
                CAPTURE(int(i.code), i.a, i.b, i.at.x, i.at.y);
                CHECK(!i.serious);
                CHECK(i.code != BoardIssueCode::NearEdge);
            }
            const BoardEdge e(b);
            REQUIRE(!fill.empty());
            REQUIRE(!fill[0].islands.empty());
            for (const auto& island : fill[0].islands)
                for (Pt p : island.outer) CHECK(e.room(Shape::dot(p, 0)) >= b.rules.edge - 15);
            // A jack opens at the edge.
            for (const auto& p : b.parts)
                if (p.outwards() != Pt{}) CHECK(e.ahead(p.toBoard(footprintOf(p).body), p.outwards()).value_or(mm(99)) <= 1);

            // Everything else follows the same line.
            for (const auto& f : fabricationFiles(b, "x"))
                if (f.first.find("Edge") != std::string::npos) CHECK(std::count(f.second.begin(), f.second.end(), '*') > long(boardEdge(b).size()));
            const MillPlan plan = planMilling(b, {});
            CHECK(plan.closed.empty());
            REQUIRE(plan.jobs.back().kind == MillJob::Kind::Cut);
            for (const auto& m : plan.jobs.back().moves)
                if (m.z < 0) {
                    const Pt at = fromMachine(b, plan.jobs.back().side, m.x, m.y);
                    if (e.contains(at)) continue; // a hole made by the same cutter
                    double away = 1e9;
                    for (std::size_t i = 0; i < e.line().size(); ++i)
                        away = std::min(away, gap(Shape::line(e.line()[i], e.line()[(i + 1) % e.line().size()], 0), at));
                    CHECK(away == Approx(1000).margin(30));
                }
        }
}

TEST_CASE("The size follows the parts, the shape does not", "[outline]") {
    for (const auto& form : kForms) {
        CAPTURE(form);
        Board b = shaped(form, {0, 0, mm(12), mm(12)});
        const std::size_t corners = b.corners.size();
        const BoardForm was = formOf(b);
        syncBoard(b, ui::Examples::supplyBoard());
        arrangeParts(b, {});
        b.fitOutline();
        CHECK(b.corners.size() == corners);
        CHECK(formOf(b) == was);
        if (form == "round") CHECK(b.outline.width() == b.outline.height());
        const BoardEdge e(b);
        for (const auto& p : b.parts)
            if (p.outwards() == Pt{}) CHECK(e.room(p.toBoard(footprintOf(p).courtyard)) >= 0);
    }
}

TEST_CASE("Warnings of a shaped board", "[outline]") {
    Board b = shaped("L");
    b.started = true;
    addHole(b, {mm(50), mm(35)}); // in the box, but not on the board
    const auto codes = [](const Board& of) {
        std::multiset<BoardIssueCode> out;
        const auto copper = of.copper();
        for (const auto& i : checkBoard(of, copper, findLinks(of, copper))) out.insert(i.code);
        return out;
    };
    CHECK(codes(b).count(BoardIssueCode::PartOutside) == 1);
    b.parts[0].pos = {mm(50), mm(10)};
    CHECK(codes(b).empty());
    std::swap(b.corners[1], b.corners[2]);
    CHECK(codes(b).count(BoardIssueCode::CrossedOutline) == 1);

    // A notch narrower than the cutter.
    Board n = shaped("notch");
    MillSettings s;
    CHECK(planMilling(n, s).closed.empty());
    n.corners[1].at.x = n.corners[2].at.x = mm(29.5);
    n.corners[3].at.x = n.corners[4].at.x = mm(30.5);
    const auto closed = planMilling(n, s).closed;
    REQUIRE(closed.size() == 1);
    CHECK(std::abs(closed[0].x - mm(30)) < mm(1));
}

TEST_CASE("The 3D sheet has the shape too", "[outline]") {
    const Board b = shaped("round", {0, 0, mm(40), mm(40)});
    ModelOptions o;
    o.parts = false;
    for (const auto& t : boardModel(b, o))
        for (int i = 0; i < 3; ++i) {
            const double dx = t.p[i].x - 20, dy = t.p[i].y - 20;
            CHECK(std::hypot(dx, dy) == Approx(20).margin(0.05));
            CHECK(t.n[i].x * dx + t.n[i].y * dy > 0); // looks out
        }
}

TEST_CASE("Curved sides", "[outline]") {
    // Two half circles and two straight sides.
    Board b;
    std::vector<BoardCorner> c{{{0, 0}}, {{mm(40), 0}, 0, mm(10)}, {{mm(40), mm(20)}}, {{0, mm(20)}, 0, mm(10)}};
    setCorners(b, c);
    CHECK(formOf(b) == BoardForm::Free);
    CHECK((b.outline.x0 == -mm(10) && b.outline.x1 == mm(50) && b.outline.y0 == 0 && b.outline.y1 == mm(20)));
    CHECK(area(boardEdge(b)) == Approx(800 + M_PI * 100).epsilon(0.002));
    for (Pt p : boardSide(c, 1)) CHECK(distance(p, {mm(40), mm(10)}) == Approx(10000).margin(2));
    CHECK(sideMiddle(c, 1) == Pt{mm(50), mm(10)});
    CHECK(bendTowards(c, 1, {mm(47), mm(3)}) == mm(7));
    CHECK(bendTowards(c, 1, {mm(37), mm(3)}) == -mm(3));
    CHECK(!crossedEdge(b));

    // A new corner stays on the same circle, on either way of bending.
    for (Coord bend : {mm(10), mm(4), -mm(4), mm(14)}) {
        CAPTURE(bend);
        c[1].bend = bend;
        setCorners(b, c);
        const double was = area(boardEdge(b));
        auto more = c;
        const auto line = boardSide(c, 1);
        splitSide(more, 1, line[line.size() / 3]);
        REQUIRE(more.size() == 5);
        setCorners(b, more);
        CHECK(area(boardEdge(b)) == Approx(was).epsilon(0.002));
    }

    // Stretched, and moved by a corner, the curve goes along.
    c[1].bend = mm(10);
    setCorners(b, c);
    stretchBoard(b, {0, 0, mm(120), mm(40)});
    CHECK((b.outline.x0 == 0 && b.outline.x1 == mm(120) && b.outline.y1 == mm(40)));
    CHECK(b.corners[1].bend == Approx(20000).margin(100));
    moveCornerTo(c, 2, {mm(40), mm(40)});
    CHECK(c[1].bend == mm(20));

    // Deep enough inwards, one curve reaches the other.
    c = {{{0, 0}}, {{mm(20), 0}, 0, -mm(12)}, {{mm(20), mm(20)}}, {{0, mm(20)}, 0, -mm(12)}};
    setCorners(b, c);
    CHECK(crossedEdge(b));

    // Turned the other way, it is the same board.
    c = {{{0, 0}}, {{0, mm(20)}, mm(2)}, {{mm(40), mm(20)}, 0, -mm(5)}, {{mm(40), 0}}};
    setCorners(b, c);
    const double was = area(boardEdge(b));
    turnClockwise(c);
    CHECK(*std::max_element(c.begin(), c.end(), [](const auto& p, const auto& q) { return p.bend < q.bend; }) == BoardCorner{{mm(40), 0}, 0, mm(5)});
    setCorners(b, c);
    CHECK(b.outline.x1 == mm(45));
    CHECK(area(boardEdge(b)) == Approx(was));
    const auto same = c;
    turnClockwise(c);
    CHECK(c == same);
}

TEST_CASE("A line drawn by a hand", "[outline]") {
    // A circle with a tremor: few corners, all of them round.
    std::vector<Pt> line;
    for (int i = 0; i <= 200; ++i) {
        const double t = 2 * M_PI * i / 200, r = 20000 + 80 * std::sin(37 * t);
        line.push_back({Coord(30000 + r * std::cos(t)), Coord(30000 + r * std::sin(t))});
    }
    auto drawn = handDrawn(line, 250);
    drawn.pop_back();
    CHECK(drawn.size() >= 8);
    CHECK(drawn.size() <= 40);
    Board b;
    setCorners(b, drawn);
    CHECK(area(boardEdge(b)) == Approx(M_PI * 400).epsilon(0.03));

    // A square corner stays one.
    line.clear();
    for (int i = 0; i <= 50; ++i) line.push_back({i * 500, (i % 2) * 60});
    for (int i = 1; i <= 50; ++i) line.push_back({25000 + (i % 2) * 60, i * 500});
    const auto square = handDrawn(line, 250);
    REQUIRE(square.size() == 3);
    CHECK(square[1].radius == 0);
}

namespace {

Figure box(double x0, double y0, double x1, double y1) {
    return {{{{mm(x0), mm(y0)}}, {{mm(x1), mm(y0)}}, {{mm(x1), mm(y1)}}, {{mm(x0), mm(y1)}}}, true};
}
Figure round(double x, double y, double r) {
    Board b;
    b.outline = {mm(x - r), mm(y - r), mm(x + r), mm(y + r)};
    setForm(b, BoardForm::Round);
    return {b.corners, true};
}
Figure line(std::vector<BoardCorner> c) { return {std::move(c), false}; }

// Trims at each place, as clicks do.
void trim(Board& b, std::vector<Pt> places) {
    for (Pt p : places) {
        CAPTURE(p.x, p.y);
        auto f = figuresOf(b);
        REQUIRE(trimFigure(f, p, mm(1)));
        setFigures(b, f);
    }
}
double size(const Board& b) { return area(boardEdge(b)); }

} // namespace

TEST_CASE("Figures live side by side, the largest closed one is the board", "[outline][sketch]") {
    Board b;
    b.outline = {0, 0, mm(20), mm(20)};
    auto f = figuresOf(b);
    f.push_back(round(50, 10, 5));
    setFigures(b, f);
    CHECK(formOf(b) == BoardForm::Rectangle);
    CHECK(b.figures.size() == 1);
    f = figuresOf(b);
    f.push_back(round(100, 100, 30));
    setFigures(b, f);
    CHECK(formOf(b) == BoardForm::Round);
    CHECK(b.figures.size() == 2);
    f = figuresOf(b);
    f.erase(f.begin());
    setFigures(b, f);
    CHECK(formOf(b) == BoardForm::Rectangle);
    CHECK(b.outline.x1 == mm(20));
    // Four loose lines are a board once their ends meet, drawn in any
    // direction.
    b.bare = true;
    b.figures = {line({{{0, 0}}, {{mm(30), 0}}}), line({{{mm(30), mm(20)}}, {{mm(30), 0}}})};
    setFigures(b, b.figures);
    CHECK(b.bare);
    CHECK(b.figures.size() == 1);
    b.figures.push_back(line({{{mm(30), mm(20)}, 0, mm(3)}, {{0, mm(20)}}, {{0, 0}}}));
    setFigures(b, b.figures);
    CHECK(!b.bare);
    CHECK(b.figures.empty());
    CHECK(size(b) > 600);
}

TEST_CASE("Trimming figures that cross", "[outline][sketch]") {
    Board b;
    // Two rectangles make an L.
    b.bare = true;
    setFigures(b, {box(0, 0, 40, 20), box(0, 10, 15, 50)});
    // The left side they share is there twice, and one of the two goes too.
    trim(b, {{mm(15), mm(15)}, {mm(10), mm(20)}, {0, mm(15)}});
    CHECK(b.figures.empty());
    CHECK(size(b) == Approx(800 + 15 * 30).epsilon(0.001));
    CHECK(!crossedEdge(b));

    // A rectangle with a round bite, and one with a round nose, from the same
    // two figures.
    const double bow = M_PI * 25 / 2;
    b.bare = true;
    setFigures(b, {box(0, 0, 40, 20), round(40, 10, 5)});
    trim(b, {{mm(45), mm(10)}, {mm(40), mm(10)}});
    CHECK(size(b) == Approx(800 - bow).epsilon(0.001));
    CHECK(b.figures.empty());
    CHECK(b.outline.x1 == mm(40));
    b.bare = true;
    setFigures(b, {box(0, 0, 40, 20), round(40, 10, 5)});
    trim(b, {{mm(35), mm(10)}, {mm(40), mm(10)}});
    CHECK(size(b) == Approx(800 + bow).epsilon(0.001));
    CHECK(b.outline.x1 == Approx(mm(45)).margin(5));

    // Two circles as one shape.
    b.bare = true;
    setFigures(b, {round(0, 0, 10), round(12, 0, 10)});
    trim(b, {{mm(10), 0}, {mm(2), 0}});
    CHECK(b.figures.empty());
    CHECK(b.outline.width() == Approx(mm(32)).margin(10));
    const double lens = 2 * 100 * std::acos(0.6) - 12 * 8;
    CHECK(size(b) == Approx(2 * M_PI * 100 - lens).epsilon(0.002));

    // Round corners are cut like anything else.
    b.bare = true;
    Figure soft = box(0, 0, 40, 30);
    for (auto& c : soft.corners) c.radius = mm(8);
    setFigures(b, {soft, line({{{mm(-5), mm(2)}}, {{mm(45), mm(2)}}})});
    CHECK(formOf(b) == BoardForm::Rounded);
    const double whole = size(b);
    trim(b, {{mm(20), 0}});
    CHECK(b.bare); // still with the ends of the line
    trim(b, {{mm(-4), mm(2)}, {mm(44), mm(2)}});
    CHECK(!b.bare);
    CHECK(b.outline.y0 == Approx(mm(2)).margin(5));
    CHECK(size(b) < whole - 40);
    CHECK(size(b) > whole - 80);

    // Without a crossing the side goes, and a line alone goes whole.
    b.bare = true;
    setFigures(b, {box(0, 0, 40, 20)});
    trim(b, {{mm(20), 0}});
    CHECK(b.bare);
    REQUIRE(b.figures.size() == 1);
    CHECK(b.figures[0].corners.size() == 4);
    setFigures(b, {line({{{0, 0}}, {{mm(9), 0}}})});
    trim(b, {{mm(4), 0}});
    CHECK(b.figures.empty());
    // A line that crosses itself loses its tails.
    b.bare = true;
    setFigures(b, {line({{{0, 0}}, {{mm(30), 0}}, {{mm(30), mm(20)}}, {{mm(10), mm(-10)}}})});
    trim(b, {{mm(2), 0}, {mm(12), mm(-7)}});
    CHECK(!b.bare);
    CHECK(size(b) == Approx(0.5 * 20 * 13.3333).epsilon(0.001));
    // Too far away is no click.
    auto f = figuresOf(b);
    CHECK(!trimFigure(f, {mm(100), mm(100)}, mm(1)));
}

TEST_CASE("Extending lines", "[outline][sketch]") {
    // Up to a line, from the end that is near; the other end waits.
    std::vector<Figure> f{line({{{mm(10), mm(5)}}, {{mm(20), mm(5)}}}), line({{{mm(30), 0}}, {{mm(30), mm(20)}}}), line({{{0, 0}}, {{0, mm(20)}}})};
    REQUIRE(extendFigure(f, {mm(19), mm(5)}, mm(1)));
    CHECK(f[0].corners.back().at == Pt{mm(30), mm(5)});
    REQUIRE(extendFigure(f, {mm(11), mm(5)}, mm(1)));
    CHECK(figureBox(f[0]).x0 == 0);
    CHECK(figureBox(f[0]).x1 == mm(30));
    CHECK(!extendFigure(f, {mm(1), mm(5)}, mm(1))); // nothing further on

    // An arc goes on along its circle.
    f = {line({{{mm(10), 0}, 0, bendOnwards({{{mm(10), mm(-1)}}, {{mm(10), 0}}}, {0, mm(10)})}, {{0, mm(10)}}}), line({{{mm(-20), 0}}, {{0, 0}}})};
    REQUIRE(extendFigure(f, {mm(1), mm(10)}, mm(1)));
    CHECK(f[0].corners.back().at == Pt{mm(-10), 0});
    for (Pt p : figureLine(f[0])) CHECK(distance(p, {0, 0}) == Approx(10000).margin(3));

    // To a closed figure, and then trimmed: a board with a chimney.
    Board b;
    b.bare = true;
    setFigures(b, {box(0, 10, 40, 30), line({{{mm(10), mm(5)}}, {{mm(10), 0}}, {{mm(20), 0}}, {{mm(20), mm(5)}}})});
    for (Pt p : {Pt{mm(10), mm(4)}, Pt{mm(20), mm(4)}}) {
        auto all = figuresOf(b);
        REQUIRE(extendFigure(all, p, mm(1)));
        setFigures(b, all);
    }
    trim(b, {{mm(15), mm(10)}});
    CHECK(b.figures.empty());
    CHECK(size(b) == Approx(800 + 100).epsilon(0.001));
}

TEST_CASE("Points to hold on to", "[outline][sketch]") {
    const std::vector<Figure> f{box(0, 0, 40, 20), line({{{mm(10), mm(-5)}}, {{mm(10), mm(8)}}})};
    CHECK(holdOn(f, {mm(0.3), mm(0.2)}, mm(1), false) == Pt{0, 0});
    CHECK(holdOn(f, {mm(20.3), mm(0.2)}, mm(1), false) == Pt{mm(20), 0});       // the middle
    CHECK(holdOn(f, {mm(10.2), mm(0.3)}, mm(1), false) == Pt{mm(10), 0});       // a crossing
    CHECK(holdOn(f, {mm(33), mm(0.4)}, mm(1), false) == Pt{mm(33), 0});         // anywhere on it
    CHECK(!holdOn(f, {mm(33), mm(0.4)}, mm(1), true));
    CHECK(!holdOn(f, {mm(30), mm(10)}, mm(1), false));
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// What the user asks of the automatic board: sides, wires, size, and where the
// capacitors go.

#include "simc/pcb/AutoRouter.h"
#include "simc/pcb/BoardCheck.h"
#include "simc/pcb/BoardSync.h"
#include "simc/pcb/Placement.h"

#include "ExampleCatalog.h"
#include "Examples.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace simc;
using namespace simc::pcb;

namespace {

Board from(const Schematic& s, bool home) {
    Board b;
    b.started = true;
    if (home) b.rules = Rules::homeMade();
    syncBoard(b, s);
    return b;
}

Schematic example(const char* id) {
    for (const auto& ex : ui::exampleCatalog(std::filesystem::path(SIMC_SOURCE_DIR) / "data" / "biblioteca-basica"))
        if (ex.id == QLatin1String(id)) return ex.build();
    FAIL("no example " << id);
    return {};
}

int shorts(const Board& b) {
    const auto copper = b.copper();
    const auto issues = checkBoard(b, copper, findLinks(b, copper));
    return int(std::count_if(issues.begin(), issues.end(), [](const BoardIssue& i) { return i.serious && i.code != BoardIssueCode::NotRouted; }));
}

double padGap(const Board& b, const CloseTo& c) {
    double least = 1e18;
    for (const Copper& p : b.padCopper(*b.part(c.part)))
        for (const Copper& q : b.padCopper(*b.part(c.chip)))
            if (p.net == c.net && q.net == c.net) least = std::min(least, distance(p.at, q.at));
    return least;
}

} // namespace

TEST_CASE("One side only: nothing on the other", "[limits]") {
    for (Side side : {Side::Bottom, Side::Top})
        for (const char* id : {"supply-board", "keypad", "blink"}) {
            CAPTURE(id, int(side));
            Board b = from(example(id), true);
            b.rules.copper = side;
            b.rules.jumpers = false;
            const int missing = buildBoard(b);
            CHECK(b.wireCount() == 0);
            CHECK(b.vias.empty());
            CHECK(std::all_of(b.tracks.begin(), b.tracks.end(), [&](const Track& t) { return t.side == side; }));
            CHECK(shorts(b) == 0);
            CHECK(missing == 0);
        }
}

TEST_CASE("Wires over the board are the last choice", "[limits]") {
    // On the same arrangement, never more wires than going straight for them.
    int wires = 0;
    for (const char* id : {"keypad", "stm32-oled", "matrix"}) {
        CAPTURE(id);
        Board b = from(example(id), true);
        arrangeParts(b, {});
        CHECK(autoRoute(b, {{}, true}).missing == 0);
        CHECK(shorts(b) == 0);
        wires += b.wireCount();
    }
    CHECK(wires <= 3); // 1 + 1 + 2 before
}

TEST_CASE("The largest size is kept", "[limits]") {
    Board free = from(ui::Examples::supplyBoard(), false);
    REQUIRE(buildBoard(free) == 0);
    for (auto [w, h] : {std::pair{mm(30), 0}, std::pair{0, mm(30)}, std::pair{mm(50), mm(35)}}) {
        CAPTURE(w, h);
        Board b = from(ui::Examples::supplyBoard(), false);
        b.limits.width = w;
        b.limits.height = h;
        CHECK(buildBoard(b) == 0);
        CHECK(!b.tooLarge());
        if (w) CHECK(b.outline.width() <= w);
        if (h) CHECK(b.outline.height() <= h);
        CHECK(shorts(b) == 0);
    }
    // No room at all: the board is made, and says so.
    Board tiny = from(ui::Examples::supplyBoard(), false);
    tiny.limits.width = tiny.limits.height = mm(15);
    CHECK(buildBoard(tiny) == 0);
    CHECK(tiny.tooLarge());
    const auto copper = tiny.copper();
    const auto issues = checkBoard(tiny, copper, findLinks(tiny, copper));
    CHECK(std::any_of(issues.begin(), issues.end(), [](const BoardIssue& i) { return i.code == BoardIssueCode::TooLarge && !i.serious; }));
}

TEST_CASE("Capacitors go beside the pin that they steady", "[limits]") {
    double with = 0, without = 0;
    for (unsigned seed = 1; seed <= 5; ++seed)
        for (bool practice : {true, false}) {
            Board b = from(ui::Examples::supplyBoard(), false);
            b.limits.practice = practice;
            const auto close = steadyingCapacitors(b);
            REQUIRE(close.size() == 2); // one at the input of the regulator, one at the output
            CHECK(close[0].net != close[1].net);
            CHECK(close[0].chip == close[1].chip);
            ArrangeOptions o;
            o.seed = seed;
            arrangeParts(b, o);
            for (const auto& c : close) (practice ? with : without) += padGap(b, c) / 10;
        }
    INFO("with " << with << " without " << without);
    CHECK(with < without);
    CHECK(with < 9000); // micrometres, on average
}

TEST_CASE("Only the chosen parts move", "[limits]") {
    Board b = from(ui::Examples::supplyBoard(), false);
    REQUIRE(buildBoard(b) == 0);
    const Board before = b;
    BoardPart* lost = b.partByReference("R1");
    REQUIRE(lost);
    const int id = lost->id;
    b.movePart(id, {mm(60), mm(40)});
    ArrangeOptions o;
    o.only = {id};
    arrangeParts(b, o);
    for (const auto& p : b.parts) {
        CHECK(p.locked == before.part(p.id)->locked);
        if (p.id != id) CHECK(p.pos == before.part(p.id)->pos);
    }
    CHECK(b.outline.x1 == before.outline.x1);
    CHECK(b.outline.contains(b.part(id)->toBoard(footprintOf(*b.part(id)).courtyard)));
    CHECK(!b.tracks.empty()); // the others keep theirs
    CHECK(shorts(b) == 0);
    CHECK(autoRoute(b, {}).missing == 0);
    CHECK(shorts(b) == 0);
}

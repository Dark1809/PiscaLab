// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The G-code is run on a sheet of copper made of little squares: what is left
// is compared with the board.

#include "simc/pcb/BoardSync.h"
#include "simc/pcb/CopperFill.h"
#include "simc/pcb/Milling.h"
#include "simc/pcb/Placement.h"

#include "ExampleCatalog.h"
#include "Examples.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <clocale>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
#include <sstream>

using namespace simc;
using namespace simc::pcb;

namespace {

std::filesystem::path basicLibrary() { return std::filesystem::path(SIMC_SOURCE_DIR) / "data" / "biblioteca-basica"; }

// What a machine understands of a file; it stops at anything it does not know.
std::vector<MillMove> readFile(const std::string& text) {
    std::vector<MillMove> out{{0, 0, 50, 0}};
    std::istringstream in(text);
    std::map<char, double> now{{'X', 0}, {'Y', 0}, {'Z', 50}, {'F', 0}};
    int mode = -1;
    bool millimetres = false, absolute = false, spinning = false, ended = false;
    for (std::string line; std::getline(in, line);) {
        CAPTURE(line);
        REQUIRE(line.size() <= 78); // GRBL holds 80
        REQUIRE(!ended);
        for (char c : line) REQUIRE((c >= ' ' && c <= '~'));
        if (line[0] == '(') {
            REQUIRE(line.back() == ')');
            continue;
        }
        std::istringstream words(line);
        bool moves = false;
        for (std::string w; words >> w;) {
            const double v = std::stod(w.substr(1));
            if (w == "G21") millimetres = true;
            else if (w == "G90") absolute = true;
            else if (w == "G17" || w == "G94") continue;
            else if (w == "G4") break; // a pause
            else if (w == "M3") spinning = true;
            else if (w[0] == 'S') CHECK(v > 0);
            else if (w == "M5") spinning = false;
            else if (w == "M2") ended = true;
            else if (w == "G0" || w == "G1") mode = int(v);
            else {
                REQUIRE(now.count(w[0]));
                now[w[0]] = v;
                moves |= w[0] != 'F';
            }
        }
        if (!moves) continue;
        REQUIRE(millimetres);
        REQUIRE(absolute);
        REQUIRE(mode >= 0);
        if (mode == 1) {
            REQUIRE(spinning);
            REQUIRE(now['F'] > 0);
        }
        const MillMove& was = out.back();
        // In the air it only goes sideways above the sheet.
        if (mode == 0 && (now['X'] != was.x || now['Y'] != was.y)) {
            REQUIRE(was.z > 0);
            REQUIRE(now['Z'] > 0);
        }
        out.push_back({now['X'], now['Y'], now['Z'], mode ? now['F'] : 0});
    }
    CHECK(ended);
    return out;
}

std::string fileOf(const MillJob& job, const MillSettings& s) {
    std::setlocale(LC_NUMERIC, "pt_BR.UTF-8"); // commas must not reach the machine
    const std::string text = millFile(millControllers().front(), job, s, {"Furos (0,8 mm) " + std::string(100, 'x'), "Isolação"});
    std::setlocale(LC_NUMERIC, "C");
    return text;
}

// The sheet, from above the side that is up.
struct Sheet {
    static constexpr double kCell = 0.05;
    double x0, y0;
    int w, h;
    std::vector<char> gone;
    std::vector<float> deepest;
    Sheet(double width, double height) : x0(-5), y0(-5), w(int((width + 10) / kCell)), h(int((height + 10) / kCell)), gone(std::size_t(w) * h), deepest(gone.size()) {}
    MachinePoint at(int i) const { return {x0 + (i % w + 0.5) * kCell, y0 + (i / w + 0.5) * kCell}; }
    int cell(double x, double y) const { return int((y - y0) / kCell) * w + int((x - x0) / kCell); }
    bool has(double x, double y) const { return x > x0 && y > y0 && x < x0 + w * kCell && y < y0 + h * kCell; }
    void run(const std::vector<MillMove>& moves, double tool) {
        const double r = tool / 2;
        for (std::size_t k = 1; k < moves.size(); ++k) {
            const auto &a = moves[k - 1], &b = moves[k];
            const double z = std::max(a.z, b.z) >= 0 ? (a.x == b.x && a.y == b.y ? std::min(a.z, b.z) : 1) : std::max(a.z, b.z);
            if (z >= 0) continue;
            const int cx0 = std::max(0, int((std::min(a.x, b.x) - r - x0) / kCell)), cx1 = std::min(w - 1, int((std::max(a.x, b.x) + r - x0) / kCell));
            const int cy0 = std::max(0, int((std::min(a.y, b.y) - r - y0) / kCell)), cy1 = std::min(h - 1, int((std::max(a.y, b.y) + r - y0) / kCell));
            const double dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy;
            for (int y = cy0; y <= cy1; ++y)
                for (int x = cx0; x <= cx1; ++x) {
                    const int i = y * w + x;
                    const auto p = at(i);
                    const double t = l > 0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / l, 0.0, 1.0) : 0;
                    if (std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy) > r) continue;
                    gone[i] = 1;
                    deepest[i] = std::min(deepest[i], float(z));
                }
        }
    }
};

} // namespace

namespace {

// Mills one side and tells which nets are still joined by the sheet, and how
// much of the wanted copper was eaten (parts per thousand).
struct Milled {
    std::set<std::set<std::string>> joined;
    double eaten = 0;
};
Milled mill(const Board& b, const MillSettings& s, const MillPlan& plan, Side side) {
    Sheet sheet(toMm(b.outline.width()), toMm(b.outline.height()));
    for (const auto& job : plan.jobs)
        if (job.kind == MillJob::Kind::Isolate && job.side == side) sheet.run(readFile(fileOf(job, s)), job.tool);
    const auto copper = b.copper();
    const auto fill = computeFill(b, copper);
    // Wanted copper by net, a hair inside for the size of the squares.
    std::vector<int> net(sheet.gone.size(), -1);
    std::vector<std::string> names;
    std::map<std::string, int> index;
    int alone = 0;
    for (const auto& c : copper) {
        if (!(c.sides & maskOf(side)) || !c.plated) continue;
        const std::string name = c.net.empty() ? "?" + std::to_string(alone++) : c.net;
        const auto [it, fresh] = index.emplace(name, int(names.size()));
        if (fresh) names.push_back(name);
        const Box k = c.shape.bounds();
        for (int i = 0; i < int(net.size()); ++i) {
            // Only the rows and columns of the piece.
            const auto m = sheet.at(i);
            const Pt p = fromMachine(b, side, m.x, m.y);
            if (p.y < k.y0 || p.y > k.y1) {
                i += sheet.w - 1 - i % sheet.w;
                continue;
            }
            if (k.contains(p) && gap(c.shape, p) <= 0) net[i] = it->second;
        }
    }
    Milled out;
    std::size_t wanted = 0, eaten = 0;
    for (std::size_t i = 0; i < net.size(); ++i)
        if (net[i] >= 0) {
            ++wanted;
            if (!sheet.gone[i]) continue;
            // On the very edge a square may fall either way.
            bool inner = true;
            for (int d : {-1, 1, -sheet.w, sheet.w}) inner &= net[i + std::size_t(d)] >= 0;
            eaten += inner;
        }
    out.eaten = 1000.0 * double(eaten) / double(std::max<std::size_t>(1, wanted));
    std::vector<char> seen(net.size());
    for (int start = 0; start < int(net.size()); ++start) {
        if (seen[start] || sheet.gone[start] || net[start] < 0) continue;
        std::set<std::string> touched;
        std::vector<int> todo{start};
        seen[start] = 1;
        while (!todo.empty()) {
            const int i = todo.back();
            todo.pop_back();
            if (net[i] >= 0) touched.insert(names[net[i]]);
            for (auto [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                const int x = i % sheet.w + dx, y = i / sheet.w + dy;
                if (x < 0 || y < 0 || x >= sheet.w || y >= sheet.h) continue;
                const int q = y * sheet.w + x;
                if (seen[q] || sheet.gone[q]) continue;
                seen[q] = 1;
                todo.push_back(q);
            }
        }
        if (touched.size() > 1) out.joined.insert(touched);
    }
    return out;
}

Board made(const Schematic& s, bool home) {
    Board b;
    if (home) b.rules = Rules::homeMade();
    syncBoard(b, s);
    buildBoard(b);
    return b;
}

} // namespace

TEST_CASE("The milled sheet is the board: nets apart, copper whole", "[milling]") {
    const MillSettings s;
    CHECK(s.isolationWidth() == Catch::Approx(0.1536).margin(0.0005));
    int boards = 0;
    for (const auto& ex : ui::exampleCatalog(basicLibrary())) {
        // One of each kind is enough: the others only repeat them.
        if (!std::set<QString>{"rc", "supply-board", "blink", "lcd", "seg7"}.count(ex.id)) continue;
        for (bool home : {true, false}) {
            CAPTURE(ex.id.toStdString(), home);
            const Board b = made(ex.build(), home);
            const MillPlan plan = planMilling(b, s);
            CHECK(plan.tight.empty());
            ++boards;
            for (Side side : {Side::Bottom, Side::Top}) {
                if (home && side == Side::Top) continue;
                const Milled m = mill(b, s, plan, side);
                for (const auto& group : m.joined)
                    for (const auto& n : group) UNSCOPED_INFO("joined: " << n);
                CHECK(m.joined.empty());
                CHECK(m.eaten < 1);
            }
        }
    }
    CHECK(boards == 10);
}

TEST_CASE("Copper only on the top is milled from above", "[milling]") {
    Board b;
    b.rules = Rules::homeMade();
    b.rules.copper = Side::Top;
    syncBoard(b, ui::Examples::supplyBoard());
    buildBoard(b);
    const MillPlan plan = planMilling(b, {});
    for (const auto& job : plan.jobs) CHECK(job.side == Side::Top);
    CHECK(std::count_if(plan.jobs.begin(), plan.jobs.end(), [](const MillJob& j) { return j.kind == MillJob::Kind::Isolate; }) == 1);
    const Milled m = mill(b, {}, plan, Side::Top);
    CHECK(m.joined.empty());
    CHECK(m.eaten < 1);
}

TEST_CASE("Where the tool does not fit, it says so", "[milling]") {
    const Board b = made(ui::Examples::supplyBoard(), true);
    MillSettings s;
    s.vBit = false;
    s.flat = 1.0; // the gap between two legs is smaller
    const MillPlan plan = planMilling(b, s);
    REQUIRE(!plan.tight.empty());
    std::set<std::string> told, joined;
    for (const auto& i : plan.tight) {
        CHECK(b.outline.contains(i.at));
        told.insert(i.a);
        told.insert(i.b);
    }
    // And only there: whatever is joined was in the list.
    const Milled m = mill(b, s, plan, Side::Bottom);
    for (const auto& group : m.joined)
        for (const auto& n : group) CHECK((told.count(n) || (n[0] == '?' && told.count(""))));
}

TEST_CASE("The ground plane is milled too", "[milling]") {
    Board b = made(ui::Examples::supplyBoard(), true);
    b.fill[1] = "0";
    const MillPlan plan = planMilling(b, {});
    CHECK(plan.tight.empty());
    CHECK(mill(b, {}, plan, Side::Bottom).joined.empty());
}

TEST_CASE("Every hole is drilled and the board stays on its bridges", "[milling]") {
    const Board b = made(ui::Examples::supplyBoard(), true);
    MillSettings s;
    MillPlan plan = planMilling(b, s);
    REQUIRE(plan.jobs.front().kind == MillJob::Kind::Isolate);
    REQUIRE(plan.jobs.back().kind == MillJob::Kind::Cut);

    Sheet sheet(toMm(b.outline.width()), toMm(b.outline.height()));
    int holes = 0, files = 0;
    for (const auto& job : plan.jobs) {
        CHECK(job.minutes() > 0);
        if (job.kind == MillJob::Kind::Isolate) continue;
        ++files;
        holes += job.holes;
        sheet.run(readFile(fileOf(job, s)), job.tool);
    }
    int wanted = 0;
    for (const auto& c : b.copper()) {
        if (!c.drill) continue;
        ++wanted;
        for (Pt p : {c.at - c.slot, c.at, c.at + c.slot}) {
            const auto m = toMachine(b, Side::Bottom, p);
            CHECK(sheet.deepest[sheet.cell(m.x, m.y)] < -s.thickness);
        }
    }
    CHECK(holes == wanted);
    CHECK(files >= 3);

    // Round the edge: cut through, but for four bridges as wide as asked.
    const double w = toMm(b.outline.width()), h = toMm(b.outline.height()), r = s.cutter / 2;
    int bridges = 0, uncut = 0;
    bool was = false;
    std::vector<MachinePoint> walk;
    for (double x = -r; x < w + r; x += 0.05) walk.push_back({x, -r});
    for (double y = -r; y < h + r; y += 0.05) walk.push_back({w + r, y});
    for (double x = w + r; x > -r; x -= 0.05) walk.push_back({x, h + r});
    for (double y = h + r; y > -r; y -= 0.05) walk.push_back({-r, y});
    for (const auto& p : walk) {
        const float z = sheet.deepest[sheet.cell(p.x, p.y)];
        CHECK(z <= -(s.thickness - s.tabHeight) + 0.001);
        const bool bridge = z > -s.thickness;
        bridges += bridge && !was;
        uncut += bridge;
        was = bridge;
    }
    CHECK(bridges == s.tabs);
    CHECK(uncut * 0.05 / bridges == Catch::Approx(s.tabWidth).margin(0.15));
    // Nothing of the board itself is cut by the edge.
    for (double x = 0.1; x < w; x += 0.5) CHECK(sheet.gone[sheet.cell(x, 0.1)] == 0);

    SECTION("with the drills that the user has") {
        s.bits = {0.8, 1.0, 1.3};
        plan = planMilling(b, s);
        for (const auto& job : plan.jobs)
            if (job.kind == MillJob::Kind::Drill) CHECK((job.tool == 0.8 || job.tool == 1.0 || job.tool == 1.3));
        CHECK(plan.wrongBits.empty());
        s.bits = {3.0};
        CHECK(!planMilling(b, s).wrongBits.empty());
    }
    SECTION("a screw hole comes out of the cutter") {
        Board screw = b;
        addHole(screw, b.outline.center());
        const auto cut = planMilling(screw, s).jobs.back();
        CHECK(cut.holes == 1);
        Sheet one(w, h);
        one.run(cut.moves, cut.tool);
        const auto m = toMachine(b, Side::Bottom, b.outline.center());
        CHECK(one.deepest[one.cell(m.x + 1.5, m.y)] < -s.thickness);
        CHECK(one.gone[one.cell(m.x + 1.7, m.y)] == 0);
    }
}

TEST_CASE("Two sides meet on the same pins", "[milling]") {
    const Board b = made(ui::Examples::supplyBoard(), false);
    const MillPlan plan = planMilling(b, {});
    REQUIRE(plan.jobs.front().kind == MillJob::Kind::Align);
    std::set<std::pair<int, int>> pins, turned;
    for (const auto& m : plan.jobs.front().moves)
        if (m.z < -3) {
            pins.insert({int(std::lround(m.x * 1000)), int(std::lround(m.y * 1000))});
            // Turned over left to right, the sheet shows x from the other side.
            turned.insert({b.outline.width() - int(std::lround(m.x * 1000)), int(std::lround(m.y * 1000))});
        }
    CHECK(pins.size() == 2);
    CHECK(pins == turned);
    // The holes are drilled before the sheet is turned.
    Side up = Side::Bottom;
    for (const auto& job : plan.jobs) {
        if (job.side != up) up = job.side;
        if (job.kind == MillJob::Kind::Drill) CHECK(up == Side::Bottom);
        if (job.kind == MillJob::Kind::Cut) CHECK(up == Side::Top);
    }
    const Pt p{b.outline.x0 + 1234, b.outline.y0 + 5678};
    for (Side s : {Side::Top, Side::Bottom}) {
        const auto m = toMachine(b, s, p);
        CHECK(fromMachine(b, s, m.x, m.y) == p);
    }
}

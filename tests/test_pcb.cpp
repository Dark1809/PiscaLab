// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/AutoRouter.h"
#include "simc/pcb/BoardCheck.h"
#include "simc/pcb/BoardSync.h"
#include "simc/pcb/CopperFill.h"
#include "simc/pcb/CurrentWidth.h"
#include "simc/pcb/FootprintChoice.h"
#include "simc/pcb/FootprintPlan.h"
#include "simc/pcb/Gerber.h"
#include "simc/pcb/KicadFootprint.h"
#include "simc/pcb/Placement.h"

#include "BoardCurrents.h"
#include "BoardFile.h"
#include "ExampleCatalog.h"
#include "Examples.h"

#include "simc/core/BoxPart.h"
#include "simc/core/ComponentFactory.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QJsonArray>
#include <QJsonObject>

#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>

using namespace simc;
using namespace simc::pcb;

namespace {

std::filesystem::path basicLibrary() { return std::filesystem::path(SIMC_SOURCE_DIR) / "data" / "biblioteca-basica"; }

struct Checked {
    BoardLinks links;
    std::vector<BoardIssue> issues;
    int count(BoardIssueCode code) const {
        return int(std::count_if(issues.begin(), issues.end(), [&](const BoardIssue& i) { return i.code == code; }));
    }
};
Checked check(const Board& b) {
    Checked r;
    const auto copper = b.copper();
    r.links = findLinks(b, copper, computeFill(b, copper));
    r.issues = checkBoard(b, copper, r.links);
    return r;
}

} // namespace

namespace {

// Two resistors in series between two labelled nets, side by side.
Schematic series() {
    Schematic s;
    s.addPart(ComponentFactory::create("resistor", "R1"), {{10, 0}});
    s.addPart(ComponentFactory::create("resistor", "R2"), {{30, 0}});
    s.addWire({{13, 0}, {27, 0}});
    s.addLabel({7, 0}, "IN");
    s.addLabel({33, 0}, "OUT");
    s.addWire({{4, 0}, {7, 0}});
    s.addWire({{33, 0}, {36, 0}});
    return s;
}

Pt padAt(const Board& b, const BoardPart& p, const char* number) {
    for (const auto& c : b.padCopper(p))
        if (footprintOf(p).pads[c.pad].number == number) return c.at;
    FAIL("no pad " << number);
    return {};
}

} // namespace

TEST_CASE("Every example becomes a board without errors", "[pcb][examples]") {
    for (const auto& ex : simc::ui::exampleCatalog(basicLibrary())) {
        for (bool home : {false, true}) {
            Board b;
            if (home) b.rules = Rules::homeMade();
            const Schematic drawing = ex.build();
            syncBoard(b, drawing);
            if (b.parts.empty()) continue;
            CAPTURE(ex.id.toStdString(), home);
            CHECK(buildBoard(b) == 0);
            const auto c = check(b);
            CHECK(c.links.missing.empty());
            for (const auto& i : c.issues) {
                CAPTURE(int(i.code), i.a, i.b, i.value);
                CHECK(!i.serious);
            }
            // The drawing again changes nothing.
            CHECK(!syncBoard(b, drawing).changed());
            if (const char* folder = std::getenv("SIMC_DUMP")) {
                const std::string base = std::string(folder) + "/" + ex.id.toStdString() + (home ? "-casa" : "");
                std::filesystem::create_directories(base);
                for (const auto& [name, text] : fabricationFiles(b, "p")) std::ofstream(base + "/" + name, std::ios::binary) << text;
                std::ofstream pads(base + "/pads.txt");
                for (const auto& p : b.parts)
                    for (const auto& k : b.padCopper(p))
                        if (k.plated) pads << k.at.x - b.outline.x0 << ' ' << b.outline.y1 - k.at.y << ' ' << k.sides << ' ' << p.reference << '.' << footprintOf(p).pads[k.pad].number << ' ' << (k.net.empty() ? "-" : k.net) << '\n';
            }
        }
    }
}

TEST_CASE("Footprints have the published measures", "[pcb]") {
    for (const auto& id : fixedFootprints()) {
        CAPTURE(id);
        const auto f = makeFootprint(id);
        REQUIRE(f);
        CHECK(!f->pads.empty());
        for (const auto& p : f->pads) {
            if (p.drill && p.plated) CHECK(std::min(p.w, p.h) >= p.drill + 300); // copper around the hole
            CHECK(f->courtyard.contains(p.pos));
        }
        for (std::size_t i = 0; i < f->pads.size(); ++i)
            for (std::size_t j = i + 1; j < f->pads.size(); ++j)
                if (f->pads[i].number != f->pads[j].number) CHECK(distance(f->pads[i].pos, f->pads[j].pos) > (std::min(f->pads[i].w, f->pads[i].h) + std::min(f->pads[j].w, f->pads[j].h)) / 2.0);
    }
    // DIP: 2.54 mm between legs, counted counterclockwise from the top left.
    const auto dip = makeFootprint("DIP-28");
    REQUIRE(dip);
    REQUIRE(dip->pads.size() == 28);
    auto pos = [&](const char* n) {
        for (const auto& p : dip->pads)
            if (p.number == n) return p.pos;
        return Pt{};
    };
    CHECK(pos("2") - pos("1") == Pt{0, 2540});
    CHECK(pos("28") - pos("1") == Pt{7620, 0});
    CHECK(pos("15") - pos("14") == Pt{7620, 0});
    CHECK(!makeFootprint("DIP-7"));
    CHECK(!makeFootprint("nada"));
}

TEST_CASE("Potentiometers, switches and capacitors have their usual packages", "[pcb]") {
    auto at = [](const Footprint& f, const char* n) {
        for (const Pad& p : f.pads)
            if (p.number == n) return p.pos;
        return Pt{};
    };
    const std::map<std::string, std::vector<std::string>> wanted{
        {"potentiometer", {"POT-16", "POT-16H", "POT-9", "POT-SLIDE", "POT-3296", "TRIM-3386", "TRIM-6"}},
        {"spdt", {"SLIDE", "TOGGLE"}}, {"switch", {"SLIDE", "TOGGLE"}}, {"button", {"BUTTON-6", "BUTTON-6L", "BUTTON-12"}}, {"capacitor", {"C-DISC", "C-FILM"}}};
    for (const auto& [kind, ids] : wanted) {
        CAPTURE(kind);
        const auto c = ComponentFactory::create(kind, "X1");
        const auto choices = footprintChoices(*c);
        REQUIRE(choices.size() >= ids.size());
        for (std::size_t i = 0; i < ids.size(); ++i) {
            CHECK(choices[i].footprint == ids[i]);
            const auto f = makeFootprint(ids[i]);
            REQUIRE(f);
            const auto numbers = f->padNumbers();
            CHECK(int(choices[i].pins.size()) == c->pinCount());
            for (const auto& [pin, pad] : choices[i].pins) CHECK(std::find(numbers.begin(), numbers.end(), pad) != numbers.end());
        }
        if (kind == "potentiometer") CHECK(choices[0].pins.at("W") == "2");
        if (kind == "spdt") CHECK(choices[1].pins.at("C") == "2");
    }
    for (const char* id : {"POT-16", "POT-16H"}) CHECK(at(*makeFootprint(id), "3") - at(*makeFootprint(id), "1") == Pt{10000, 0});
    CHECK(at(*makeFootprint("POT-9"), "3") - at(*makeFootprint("POT-9"), "1") == Pt{5000, 0});
    CHECK(at(*makeFootprint("POT-SLIDE"), "3") - at(*makeFootprint("POT-SLIDE"), "1") == Pt{58500, 0});
    CHECK(at(*makeFootprint("TRIM-6"), "2") - at(*makeFootprint("TRIM-6"), "1") == Pt{2500, 5000});
    CHECK(at(*makeFootprint("TRIM-3386"), "2") - at(*makeFootprint("TRIM-3386"), "1") == Pt{2540, -2540});
    CHECK(at(*makeFootprint("BUTTON-12"), "2") - at(*makeFootprint("BUTTON-12"), "1") == Pt{0, 5000});
    // The can of the one that lies down does not cover its terminals.
    const auto round = makeFootprint("POT-16");
    CHECK(round->body.width() == 17000);
    CHECK(at(*round, "2").y - (round->body.y0 + 17000) >= 4000);
}

TEST_CASE("The flat AVR has the pins of its datasheet", "[pcb]") {
    // Pin of the DIP -> its name -> pad of the TQFP, some of each side.
    const std::map<std::string, std::vector<std::array<std::string, 3>>> wanted{
        {"atmega328p", {{"1", "RESET", "29"}, {"2", "PD0", "30"}, {"5", "PD3", "1"}, {"7", "VCC", "4,6"}, {"8", "GND", "3,5"}, {"9", "XTAL1", "7"}, {"19", "PB5", "17"}, {"20", "AVCC", "18"}, {"21", "AREF", "20"}, {"28", "PC5", "28"}}},
        {"atmega32", {{"1", "PB0", "40"}, {"6", "PB5", "1"}, {"9", "RESET", "4"}, {"10", "VCC", "5,17,38"}, {"12", "XTAL2", "7"}, {"14", "PD0", "9"}, {"21", "PD7", "16"}, {"22", "PC0", "19"}, {"32", "AREF", "29"}, {"33", "PA7", "30"}, {"40", "PA0", "37"}}},
        {"attiny85", {{"1", "", "1"}, {"8", "", "8"}}}, {"attiny2313", {{"20", "", "20"}}}, {"attiny84", {{"14", "", "14"}}}};
    const std::map<std::string, std::string> flat{{"atmega328p", "TQFP-32"}, {"atmega32", "TQFP-44"}, {"attiny85", "SOIC-8W"}, {"attiny2313", "SOIC-20W"}, {"attiny84", "SOIC-14"}};
    for (const auto& [name, pins] : wanted) {
        CAPTURE(name);
        const auto c = std::make_unique<BoxPart>("U1", chipDefinition(name));
        const auto choices = footprintChoices(*c);
        const auto it = std::find_if(choices.begin(), choices.end(), [&, id = flat.at(name)](const FootprintChoice& k) { return k.footprint == id; });
        REQUIRE(it != choices.end());
        CHECK(int(it->pins.size()) == c->pinCount());
        std::set<std::string> used;
        const auto numbers = makeFootprint(it->footprint)->padNumbers();
        for (const auto& [pin, pads] : it->pins)
            for (std::size_t from = 0; from <= pads.size();) {
                const std::size_t to = std::min(pads.find(',', from), pads.size());
                const std::string pad = pads.substr(from, to - from);
                CHECK(used.insert(pad).second); // no pad twice
                CHECK(std::find(numbers.begin(), numbers.end(), pad) != numbers.end());
                from = to + 1;
            }
        for (const auto& [number, label, pads] : pins) {
            CHECK(it->pins.at(number) == pads);
            if (!label.empty())
                for (const auto& p : c->boxDefinition()->pins)
                    if (std::to_string(p.number) == number) CHECK(p.name == label);
        }
        CHECK(choices.front().footprint.rfind("DIP-", 0) == 0); // the usual one stays first
    }
}

TEST_CASE("Boards are routed with the packages of the gallery", "[pcb]") {
    // The same circuit with everything for surface mount, and then with large parts.
    const std::vector<std::map<std::string, std::string>> sets{
        {{"resistor", "R-0603"}, {"led", "LED-3020"}, {"potentiometer", "TRIM-6"}, {"box", "TQFP-32"}},
        {{"resistor", "R-AXIAL-L"}, {"led", "LED-10"}, {"potentiometer", "POT-9"}, {"box", "DIP-28S"}}};
    const Schematic s = ui::Examples::serialMonitor("");
    for (const auto& wanted : sets) {
        Board b;
        syncBoard(b, s);
        int changed = 0;
        for (const auto& part : s.parts()) {
            const Component& c = *part.component;
            const auto it = wanted.find(c.boxDefinition() ? "box" : c.kindId());
            if (it == wanted.end()) continue;
            for (const auto& choice : footprintChoices(c))
                if (choice.footprint == it->second) setFootprint(b, b.partByReference(c.reference())->id, choice), ++changed;
        }
        CHECK(changed >= 4);
        CHECK(buildBoard(b) == 0);
        const auto c = check(b);
        CHECK(c.links.missing.empty());
        for (const auto& i : c.issues) {
            CAPTURE(int(i.code), i.a, i.b, i.value);
            CHECK(!i.serious);
        }
    }
}

TEST_CASE("A standing potentiometer goes to the edge, with the shaft out", "[pcb]") {
    Schematic s = ui::Examples::supplyBoard();
    Board b;
    syncBoard(b, s);
    BoardPart* p = b.partByReference("J3"); // a part that is already at the edge, in another package
    REQUIRE(p);
    p->footprint = "POT-16H";
    REQUIRE(buildBoard(b) == 0);
    p = b.partByReference("J3");
    const Box body = p->toBoard(footprintOf(*p).body);
    const Pt out = p->outwards();
    CHECK(out != Pt{});
    CHECK((out.x > 0 ? b.outline.x1 - body.x1 : out.x < 0 ? body.x0 - b.outline.x0 : out.y > 0 ? b.outline.y1 - body.y1 : body.y0 - b.outline.y0) == 0);
}

TEST_CASE("The board follows the drawing", "[pcb]") {
    Schematic s = series();
    Board b;
    CHECK(syncBoard(b, s).added.size() == 2);
    CHECK(findLinks(b, b.copper()).total == 1);
    REQUIRE(b.partByReference("R1"));
    const Pt before = b.partByReference("R1")->pos;

    // A renamed part keeps its place; a deleted one leaves.
    for (const auto& p : s.parts())
        if (p.component->reference() == "R1") s.part(p.id)->component->setReference("R7");
    auto r = syncBoard(b, s);
    CHECK(r.added.empty());
    CHECK(r.removed.empty());
    REQUIRE(b.partByReference("R7"));
    CHECK(b.partByReference("R7")->pos == before);
    int gone = 0;
    for (const auto& p : s.parts())
        if (p.component->reference() == "R2") gone = p.id;
    s.remove({ItemType::Part, gone});
    r = syncBoard(b, s);
    CHECK(r.removed == std::vector<std::string>{"R2"});
    CHECK(findLinks(b, b.copper()).total == 0);
}

TEST_CASE("Supplies of the same voltage are one rail", "[pcb]") {
    Schematic s;
    for (int i = 0; i < 2; ++i) {
        s.addPart(ComponentFactory::create("vterm", "VT" + std::to_string(i + 1)), {{i * 20, 0}});
        s.addPart(ComponentFactory::create("resistor", "R" + std::to_string(i + 1)), {{i * 20 + 3, 0}}); // pins at x = i*20 and +6
    }
    Board b;
    SECTION("no names: joined") {
        syncBoard(b, s);
        CHECK(findLinks(b, b.copper()).total == 1);
        CHECK(netsWithoutConnector(b).size() == 1);
    }
    SECTION("names of the user keep them apart") {
        s.addLabel({0, 0}, "VCC");
        s.addLabel({20, 0}, "AVCC");
        syncBoard(b, s);
        CHECK(findLinks(b, b.copper()).total == 0);
        CHECK(netsWithoutConnector(b).size() == 2);
    }
    SECTION("other voltage: apart") {
        for (const auto& p : s.parts())
            if (p.component->reference() == "VT2") s.part(p.id)->component->setParameter("voltage", 12);
        syncBoard(b, s);
        CHECK(netsWithoutConnector(b).size() == 2);
    }
}

TEST_CASE("The check finds what is wrong", "[pcb]") {
    Board b;
    syncBoard(b, series());
    b.part(b.parts[0].id)->pos = {mm(15), mm(20)};
    b.part(b.parts[1].id)->pos = {mm(40), mm(20)};
    b.outline = {0, 0, mm(60), mm(40)};
    b.refreshNets();
    BoardPart &r1 = b.parts[0], &r2 = b.parts[1];
    const Pt in = padAt(b, r1, "1"), mid = padAt(b, r1, "2"), mid2 = padAt(b, r2, "1");
    const std::string net = r1.padNet.at("2");
    REQUIRE(net == r2.padNet.at("1"));

    SECTION("nothing, once connected") {
        CHECK(check(b).count(BoardIssueCode::NotRouted) == 1);
        b.addTrack(Side::Bottom, mid, mid2, 250, net);
        b.refreshNets();
        CHECK(check(b).links.missing.empty());
        CHECK(check(b).count(BoardIssueCode::Short) == 0);
    }
    SECTION("a short, even one drawn without a net") {
        b.addTrack(Side::Bottom, in, mid, 250, "");
        b.refreshNets();
        CHECK(check(b).count(BoardIssueCode::Short) >= 1);
    }
    SECTION("tracks that cross on different sides do not touch") {
        b.addTrack(Side::Bottom, {mm(25), mm(5)}, {mm(25), mm(35)}, 250, "IN");
        b.addTrack(Side::Top, {mm(22), mm(10)}, {mm(28), mm(10)}, 250, net);
        CHECK(check(b).count(BoardIssueCode::Short) == 0);
        b.tracks.back().side = Side::Bottom;
        CHECK(check(b).count(BoardIssueCode::Short) == 1);
    }
    SECTION("too close: just under the gap, but not just over it") {
        b.addTrack(Side::Bottom, {mm(5), mm(5)}, {mm(30), mm(5)}, 200, "IN");
        b.addTrack(Side::Bottom, {mm(5), mm(5) + 200 + b.rules.clearance - 20}, {mm(30), mm(5) + 200 + b.rules.clearance - 20}, 200, net);
        CHECK(check(b).count(BoardIssueCode::TooClose) == 1);
        b.tracks.back().a.y += 40;
        b.tracks.back().b.y += 40;
        CHECK(check(b).count(BoardIssueCode::TooClose) == 0);
    }
    SECTION("edge, thin track, parts on top of each other and outside") {
        b.addTrack(Side::Bottom, {100, mm(5)}, {mm(10), mm(5)}, 100, "IN");
        auto c = check(b);
        CHECK(c.count(BoardIssueCode::NearEdge) == 1);
        CHECK(c.count(BoardIssueCode::ThinTrack) == 1);
        r2.pos = r1.pos + Pt{mm(2), 0};
        CHECK(check(b).count(BoardIssueCode::PartsOverlap) == 1);
        r2.pos = {mm(80), mm(20)};
        CHECK(check(b).count(BoardIssueCode::PartOutside) == 1);
    }
}

TEST_CASE("The autorouter respects what the user did", "[pcb]") {
    Board b;
    syncBoard(b, simc::ui::Examples::rc());
    REQUIRE(b.parts.size() >= 2);
    arrangeParts(b, {});
    const auto links = findLinks(b, b.copper());
    REQUIRE(links.missing.size() >= 2);

    SECTION("one connection only") {
        const std::string net = links.missing[0].net;
        RouteOptions o;
        o.nets = {net};
        CHECK(autoRoute(b, o).missing == 0);
        REQUIRE(!b.tracks.empty());
        for (const auto& t : b.tracks) CHECK(t.net == net);
    }
    SECTION("all the tracks on the chosen side") {
        RouteOptions o;
        o.restart = true;
        for (Side side : {Side::Top, Side::Bottom}) {
            b.rules.layers = 1;
            b.rules.copper = side;
            b.rules.jumpers = false;
            matchSides(b);
            CHECK(autoRoute(b, o).missing == 0);
            REQUIRE(!b.tracks.empty());
            for (const auto& t : b.tracks) CHECK(t.side == side);
            CHECK(b.wireCount() == 0);
            CHECK(check(b).count(BoardIssueCode::OtherSideOnly) == 0);
            b.tracks.front().side = otherSide(side);
            CHECK(check(b).count(BoardIssueCode::OtherSideOnly) == 1);
            CHECK(b.wireCount() == 1);
        }
    }
    SECTION("locked tracks stay when everything is routed again") {
        autoRoute(b, {});
        b.tracks.front().locked = true;
        const int id = b.tracks.front().id;
        RouteOptions o;
        o.restart = true;
        CHECK(autoRoute(b, o).missing == 0);
        CHECK(b.track(id));
        CHECK(findLinks(b, b.copper()).missing.empty());
    }
    SECTION("stopping leaves a board without shorts") {
        int calls = 0;
        const auto r = autoRoute(b, {}, [&](const RouteProgress&) { return ++calls < 2; });
        CHECK((r.stopped || r.missing == 0));
        CHECK(check(b).count(BoardIssueCode::Short) == 0);
    }
    SECTION("locked parts do not move") {
        b.parts[0].locked = true;
        const Pt at = b.parts[0].pos;
        ArrangeOptions o;
        o.seed = 7;
        arrangeParts(b, o);
        CHECK(b.parts[0].pos == at);
    }
}

TEST_CASE("The ground plane connects its net and stays away from the others", "[pcb]") {
    Board b;
    syncBoard(b, simc::ui::Examples::rc());
    arrangeParts(b, {});
    b.fill[int(Side::Bottom)] = "0";
    const auto copper = b.copper();
    const auto fill = computeFill(b, copper);
    REQUIRE(fill.size() == 1);
    REQUIRE(!fill[0].islands.empty());
    for (const auto& m : findLinks(b, copper, fill).missing) CHECK(m.net != "0");
    // Every corner of the copper keeps the gap from the pads of other nets.
    for (const auto& island : fill[0].islands) {
        auto far = [&](const std::vector<Pt>& points) {
            for (Pt p : points)
                for (const auto& c : copper)
                    if (c.net != "0") CHECK(gap(c.shape, p) >= b.rules.clearance - 10);
        };
        far(island.outer);
        for (const auto& h : island.holes) far(h);
    }
}

TEST_CASE("Fabrication files", "[pcb]") {
    Board b;
    syncBoard(b, series());
    buildBoard(b);
    addHole(b, {b.outline.x0 + mm(4), b.outline.y0 + mm(4)});
    const auto files = fabricationFiles(b, "x");
    std::map<std::string, std::string> by(files.begin(), files.end());
    CHECK(files.size() == 9);
    CHECK(by.at("x-F_Cu.gbr").find("%FSLAX46Y46*%") != std::string::npos);
    for (const auto& [name, text] : files) {
        CAPTURE(name);
        if (name.find(".gbr") != std::string::npos) CHECK(text.find("M02*") != std::string::npos);
        else CHECK(text.find("M30") != std::string::npos);
    }
    // Four pads with 0.8 mm holes, and one hole without copper.
    auto count = [](const std::string& text) { return std::count(text.begin(), text.end(), 'X'); };
    CHECK(count(by.at("x-PTH.drl")) == 4);
    CHECK(count(by.at("x-NPTH.drl")) == 1);
}

TEST_CASE("The board is saved with the circuit", "[pcb]") {
    Board b;
    b.rules = Rules::homeMade();
    syncBoard(b, simc::ui::Examples::rc());
    buildBoard(b);
    b.fill[1] = "0";
    b.texts.push_back({b.newId(), {mm(3), mm(3)}, "Olá", 2000, 1, Side::Bottom});
    addHole(b, {mm(1), mm(1)});
    b.rules.copper = Side::Top;
    const auto json = simc::ui::BoardFile::toJson(b);
    const Board back = simc::ui::BoardFile::fromJson(json);
    CHECK(back.rules.copper == Side::Top);
    CHECK(back.rules.layers == 1);
    CHECK(simc::ui::BoardFile::toJson(back) == json);
    CHECK(back.tracks.size() == b.tracks.size());
    CHECK(findLinks(back, back.copper()).missing.size() == findLinks(b, b.copper()).missing.size());
    // Ids do not clash after opening.
    Board more = back;
    const int id = more.newId();
    CHECK(!back.part(id));
    CHECK(!more.track(id));
    // Damaged data opens as an empty board, not as a crash.
    auto broken = json;
    broken["pecas"] = 5;
    broken["trilhas"] = QJsonArray{1, QJsonObject{}};
    broken["contorno"] = "x";
    simc::ui::BoardFile::fromJson(broken);
}

// --- footprints of the user ----------------------------------------------------

TEST_CASE("A footprint comes out of the measures of the datasheet", "[pcb][own]") {
    FootprintPlan dip;
    dip.pins = 8;
    const Footprint f = drawFootprint(dip, "meu DIP");
    const Footprint known = *makeFootprint("DIP-8");
    REQUIRE(f.pads.size() == 8);
    for (int i = 0; i < 8; ++i) {
        CHECK(f.pads[i].number == known.pads[i].number);
        CHECK(f.pads[i].pos == known.pads[i].pos);
        CHECK(f.pads[i].drill == 800);
    }
    CHECK(checkFootprint(f, 8).empty());

    // SOIC-8: E = 6.0, L = 0.8, b = 0.42.
    FootprintPlan so;
    so.surfaceMount = true;
    so.pitch = 1.27, so.span = 6.0, so.lead = 0.42, so.foot = 0.8, so.bodyWidth = 3.9, so.bodyHeight = 4.9;
    const Footprint s = drawFootprint(so, "SO");
    REQUIRE(s.pads.size() == 8);
    for (const Pad& p : s.pads) {
        // The leg, with its tip at 3 mm from the middle, rests inside.
        const Box b = p.shape().bounds();
        const Coord side = p.pos.x < 0 ? -1 : 1;
        CHECK(std::max(side * b.x0, side * b.x1) >= 3000 + 300);
        CHECK(std::min(side * b.x0, side * b.x1) <= 2200 - 300);
        CHECK(p.h >= 420);
        CHECK(p.drill == 0);
    }
    CHECK(checkFootprint(s, 8).empty());

    // Four sides, counterclockwise, with the metal below.
    FootprintPlan q;
    q.kind = FootprintPlan::Kind::FourSides, q.surfaceMount = true;
    q.pins = 32, q.pitch = 0.8, q.span = 9, q.lead = 0.37, q.foot = 0.6, q.bodyWidth = q.bodyHeight = 7;
    q.thermalWidth = q.thermalHeight = 3;
    const Footprint t = drawFootprint(q, "QFP");
    REQUIRE(t.pads.size() == 33);
    CHECK(t.pads[0].pos.x < 0);
    CHECK(t.pads[0].pos.y < t.pads[7].pos.y);
    CHECK(t.pads[8].pos.y > 0);
    CHECK(t.pads[8].pos.x < t.pads[15].pos.x);
    CHECK(t.pads[16].pos.x > 0);
    CHECK(t.pads[24].pos.y < 0);
    CHECK(checkFootprint(t, 32).empty());
    // The ink stays off the pads.
    for (const auto& l : t.silk)
        for (Pt p : l)
            for (const Pad& pad : t.pads) CHECK(gap(pad.shape(), p) >= 100);

    CHECK(checkFootprint(f, 9).front().problem == FootprintProblem::FewPads);
    FootprintPlan thick = dip;
    thick.lead = 2.4;
    const auto problems = checkFootprint(drawFootprint(thick, "x"), 8);
    CHECK_FALSE(problems.empty());
}

TEST_CASE("KiCad files are read and written", "[pcb][own]") {
    // KiCad 6 and later.
    const auto r = readKicadFootprint(R"((footprint "Lib:Jack \"DC\"" (version 20221018) (generator pcbnew) (layer "F.Cu")
      (descr "power jack") (attr through_hole)
      (fp_text reference "REF**" (at 0 -3) (layer "F.SilkS"))
      (fp_line (start 8 -4) (end 22 -4) (stroke (width 0.12) (type solid)) (layer "F.SilkS"))
      (fp_arc (start 9 10) (mid 10 9) (end 11 10) (layer "F.SilkS"))
      (fp_rect (start 7 -5) (end 23 5) (layer "F.Fab"))
      (fp_poly (pts (xy 6 -6) (xy 24 -6) (xy 24 6) (xy 6 6)) (layer "F.CrtYd"))
      (pad "1" thru_hole rect (at 10 0 90) (size 4 2.4) (drill oval 3 1) (layers "*.Cu" "*.Mask"))
      (pad "2" thru_hole oval (at 16 0) (size 2.4 4) (drill oval 1 3) (layers "*.Cu" "*.Mask"))
      (pad "3" thru_hole circle (at 20 0) (size 2 2) (drill 1.1) (layers *.Cu *.Mask))
      (pad "" np_thru_hole circle (at 15 3) (size 1.6 1.6) (drill 1.6) (layers "*.Cu" "*.Mask"))
      (pad "4" smd roundrect (at 12 2 45) (size 2 1) (layers "F.Cu" "F.Mask") (roundrect_rratio 0.25))
      (pad "5" smd rect (at 12 2) (size 2 1) (layers "B.Cu"))
      (pad "" smd rect (at 12 2) (size 1 1) (layers "F.Paste"))
    ))");
    REQUIRE(r);
    const Footprint& f = r->footprint;
    CHECK(f.name == "Jack \"DC\"");
    CHECK(f.description == "power jack");
    REQUIRE(f.pads.size() == 5);
    // The middle of the pads is the origin.
    CHECK(f.pads[0].pos == Pt{-5000, -1000});
    CHECK(f.pads[2].pos == Pt{5000, -1000});
    CHECK(f.pads[0].w == 2400);
    CHECK(f.pads[0].h == 4000);
    CHECK(f.pads[0].drill == 1000);
    CHECK(f.pads[0].slot == Pt{0, 1000});
    CHECK(f.pads[1].slot == Pt{0, 1000});
    CHECK_FALSE(f.pads[3].plated);
    CHECK(f.body.width() == 16000);
    CHECK(f.courtyard.width() == 18000);
    REQUIRE(f.silk.size() == 2);
    // The arc goes over the top.
    Coord top = 1000000;
    for (Pt p : f.silk[1]) top = std::min(top, p.y);
    CHECK(top == f.silk[1].front().y - 1000);
    CHECK(r->notes == std::vector<FootprintNote>{FootprintNote::PadAngle, FootprintNote::BottomPad});

    // KiCad 4 and 5.
    const auto old = readKicadFootprint("(module R_0805 (layer F.Cu) (tedit 5B36C52B) (fp_line (start -1 0.6) (end 1 0.6) (layer F.Fab) (width 0.1))\n"
                                        "(pad 1 smd rect (at -0.95 0) (size 1 1.45) (layers F.Cu F.Paste F.Mask))\n"
                                        "(pad 2 smd rect (at 0.95 0) (size 1 1.45) (layers F.Cu F.Paste F.Mask)))\n");
    REQUIRE(old);
    CHECK(old->footprint.pads[1].pos == Pt{950, 0});
    CHECK(old->footprint.surfaceMount());

    for (const char* bad : {"", "(", "(footprint", "(kicad_pcb (pad))", "(footprint \"x\")", "(footprint \"x\" (pad \"1\" smd rect (at 0 0) (size nan 1)))", "hello"})
        CHECK_FALSE(readKicadFootprint(bad));
    CHECK_FALSE(readKicadFootprint(std::string(100000, '(')));
}

TEST_CASE("Every footprint survives the KiCad format, and the id says what is in it", "[pcb][own]") {
    std::vector<std::string> ids = fixedFootprints();
    ids.insert(ids.end(), {"DIP-28", "SOIC-16", "HEADER-6", "TERMINAL-3", "MODULE-38-25.4"});
    for (const auto& id : ids) {
        INFO(id);
        Footprint f = *makeFootprint(id);
        if (f.padNumbers().empty()) continue; // only the screw hole
        f.name = id;
        const std::string own = registerFootprint(f);
        CHECK(isOwnFootprint(own));
        const auto back = readKicadFootprint(writeKicadFootprint(f));
        REQUIRE(back);
        CHECK(registerFootprint(back->footprint) == own);
        REQUIRE(back->footprint.pads.size() == f.pads.size());
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            CHECK(back->footprint.pads[i].w == f.pads[i].w);
            CHECK(back->footprint.pads[i].drill == f.pads[i].drill);
            CHECK(back->footprint.pads[i].plated == f.pads[i].plated);
        }
        CHECK(back->footprint.hasAntenna() == f.hasAntenna());
    }
    Footprint a = *makeFootprint("DIP-8");
    const std::string before = registerFootprint(a);
    a.pads[0].w += 100;
    CHECK(registerFootprint(a) != before);
    CHECK_FALSE(makeFootprint("@0000000000000000"));
}

TEST_CASE("Long holes go to the drill file as slots", "[pcb][own]") {
    Footprint f;
    f.name = "slot";
    f.pads.push_back({"1", {0, 0}, 2400, 4000, Pad::Form::Oval, 1000, true, {0, 1000}});
    f.body = {-2000, -2000, 2000, 2000};
    outlineFootprint(f);
    Board b;
    b.outline = {0, 0, 20000, 20000};
    BoardPart p;
    p.id = b.newId();
    p.reference = "J1";
    p.boardOnly = true;
    p.footprint = registerFootprint(f);
    p.padNet["1"] = "";
    p.pos = {10000, 8000};
    b.parts.push_back(p);
    auto drill = [&] {
        std::string all;
        for (const auto& [name, text] : fabricationFiles(b, "x"))
            if (name.find(".drl") != std::string::npos) all += text;
        return all;
    };
    CHECK(drill().find("X10.000Y13.000G85X10.000Y11.000") != std::string::npos);
    b.rotatePart(b.parts[0].id);
    const std::string turned = drill();
    CHECK((turned.find("X9.000Y12.000G85X11.000Y12.000") != std::string::npos || turned.find("X11.000Y12.000G85X9.000Y12.000") != std::string::npos));
}

TEST_CASE("The width of a track comes from its current", "[pcb][current]") {
    // Values anyone can check in an IPC-2221 calculator (outer side).
    CHECK(widthForCurrent(1, 10, 35) == Catch::Approx(300).margin(4));
    CHECK(widthForCurrent(5, 10, 35) == Catch::Approx(2765).margin(30));
    CHECK(widthForCurrent(3, 20, 70) == Catch::Approx(450).margin(5));
    CHECK(widthForCurrent(0, 10, 35) == 0);
    for (double a : {0.5, 1.0, 8.0}) CHECK(currentForWidth(widthForCurrent(a, 10, 35), 10, 35) == Catch::Approx(a).epsilon(0.02));

    Board b;
    syncBoard(b, series());
    const std::string net = sanitizeNodeName("IN");
    CHECK(b.widthFor(net) == b.rules.track);
    b.currents[net].simulated = 1.5;
    CHECK(b.currentOf(net) == 3.0); // twice, by default
    CHECK(b.widthFor(net) == 1400);
    b.currents[net].typed = 1.0; // no factor on what the user typed
    CHECK(b.currentOf(net) == 1.0);
    CHECK(b.widthFor(net) == 350);
    b.currents[net].typed = 0.01; // never thinner than the rules
    CHECK(b.widthFor(net) == b.rules.track);
}

TEST_CASE("The effective current is the one of the worst second", "[pcb][current]") {
    using simc::ui::heatingCurrent;
    CHECK(heatingCurrent({0}, {-2}) == 2);
    CHECK(heatingCurrent({0, 0.1}, {3, 3}) == Catch::Approx(3));
    std::vector<double> t, sine, late;
    for (int i = 0; i <= 100000; ++i) {
        t.push_back(i * 1e-4);
        sine.push_back(std::sin(2 * M_PI * 60 * t.back()));
        late.push_back(t.back() > 8 ? 2.0 : 0.0); // a button pressed at the end
    }
    CHECK(heatingCurrent(t, sine) == Catch::Approx(1 / std::sqrt(2)).epsilon(0.001));
    CHECK(heatingCurrent(t, late) == Catch::Approx(2).epsilon(0.001));
}

TEST_CASE("The current of each net is measured in the simulation", "[pcb][current]") {
    SECTION("a net carries the sum of its branches") {
        Schematic s;
        auto v = ComponentFactory::create("vdc", "V1");
        v->setParameter("dc", 10);
        s.addPart(std::move(v), {{0, 0}, 1});
        for (int i = 0; i < 2; ++i) {
            auto r = ComponentFactory::create("resistor", "R" + std::to_string(i + 1));
            r->setParameter("value", i ? 20 : 10);
            s.addPart(std::move(r), {{10 + 10 * i, 0}, 1});
        }
        std::vector<std::vector<GridPoint>> pins;
        for (const auto& p : s.parts()) pins.push_back(s.pinPositions(p));
        for (const auto& at : pins) {
            s.addLabel(at[0], "V");
            s.addLabel(at[1], "GND");
        }
        const auto m = ui::measureCurrents(s, OpAnalysis{});
        REQUIRE(m.ok());
        for (const auto& [net, amps] : m.amps) {
            CAPTURE(net);
            CHECK(amps == Catch::Approx(1.5).epsilon(0.001));
        }
        CHECK(m.amps.size() == 2);
    }
    SECTION("stopped half way") {
        const auto m = ui::measureCurrents(ui::Examples::supplyBoard(), TranAnalysis::fromSamples(100, 1000000), [](double) { return false; });
        CHECK(m.stopped);
        CHECK(!m.ok());
    }
}

TEST_CASE("The autorouter draws the width of the current", "[pcb][current]") {
    Board b;
    syncBoard(b, ui::Examples::supplyBoard());
    const std::string in = sanitizeNodeName("Vin"), out = sanitizeNodeName("Vout");
    b.currents["0"].typed = b.currents[in].typed = b.currents[out].typed = 3;
    REQUIRE(b.widthFor(out) == 1400);
    CHECK(buildBoard(b) == 0);
    const auto c = check(b);
    CHECK(c.links.missing.empty());
    CHECK(c.count(BoardIssueCode::Short) == 0);
    CHECK(c.count(BoardIssueCode::TooClose) == 0);
    CHECK(c.count(BoardIssueCode::ThinForCurrent) == 0);
    double wide = 0, all = 0;
    for (const auto& t : b.tracks) {
        if (t.net != in && t.net != out && t.net != "0") {
            CHECK(t.width == b.rules.track);
            continue;
        }
        all += distance(t.a, t.b);
        if (t.width == 1400) wide += distance(t.a, t.b);
    }
    CHECK(wide > 0.5 * all); // narrower only beside the pads

    // A hand-made thin one is told.
    for (auto& t : b.tracks) t.width = 250;
    CHECK(check(b).count(BoardIssueCode::ThinForCurrent) >= 1);
}

TEST_CASE("The currents are kept with the circuit and follow their pads", "[pcb][current]") {
    Schematic s = series();
    Board b;
    syncBoard(b, s);
    const std::string middle = b.partByReference("R1")->padNet.at("2");
    b.currents[middle] = {0.5, 1.25};
    b.currents[sanitizeNodeName("IN")].simulated = 0.2;
    b.currentRules = {3, 20, 70};
    const Board back = ui::BoardFile::fromJson(ui::BoardFile::toJson(b));
    CHECK(back.currents == b.currents);
    CHECK(back.currentRules == b.currentRules);

    s.addLabel({20, 0}, "MEIO"); // the net gets another name
    syncBoard(b, s);
    CHECK(b.currents.count(middle) == 0);
    REQUIRE(b.currents.count(sanitizeNodeName("MEIO")));
    CHECK(b.currents[sanitizeNodeName("MEIO")].typed == 1.25);
    CHECK(b.currents.size() == 2);
}

TEST_CASE("Every example is measured", "[pcb][current][measured]") {
    // Not those that need QEMU, which a machine may not have.
    for (const auto& ex : simc::ui::exampleCatalog(basicLibrary())) {
        if (ex.id.contains("esp32") && !std::getenv("SIMC_QEMU_ESP32")) continue;
        CAPTURE(ex.id.toStdString());
        const Schematic s = ex.build();
        Board b;
        syncBoard(b, s);
        if (b.parts.empty()) continue;
        const auto m = ui::measureCurrents(s, TranAnalysis::fromSamples(0.05, 500));
        for (const auto& d : m.diagnostics.items()) UNSCOPED_INFO(d.subject << " " << d.detail);
        CHECK(m.ok());
        for (const auto& [net, amps] : m.amps) {
            CAPTURE(net, amps);
            CHECK(std::isfinite(amps));
            if (std::getenv("SIMC_SHOW") && amps > 1e-6) std::printf("%s %s %.4g\n", ex.id.toStdString().c_str(), net.c_str(), amps);
        }
    }
}

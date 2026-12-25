// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/ComponentFactory.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Schematic.h"

#include <catch2/catch_test_macros.hpp>

using namespace simc;

namespace {
// The RC circuit of telas/Imagem 9, drawn with wires.
struct DrawnRc {
    Schematic s;
    int v1, r1, c1, gnd;
    DrawnRc() {
        v1 = s.addPart(ComponentFactory::create("vpulse", "V1"), {{0, 0}});
        r1 = s.addPart(ComponentFactory::create("resistor", "R1"), {{6, -8}});
        c1 = s.addPart(ComponentFactory::create("capacitor", "C1"), {{12, 0}, 1});
        gnd = s.addPart(ComponentFactory::create("ground", "GND"), {{0, 8}});
        s.addWire({{0, -4}, {0, -8}, {3, -8}});
        s.addWire({{9, -8}, {12, -8}, {12, -3}});
        s.addWire({{12, 3}, {12, 8}, {0, 8}});
        s.addWire({{0, 4}, {0, 8}});
    }
};
} // namespace

TEST_CASE("placement rotates clockwise and mirrors", "[schematic]") {
    Placement p{{10, 10}, 1, false};
    CHECK(p.toWorld({3, 0}) == GridPoint{10, 13});
    p.rotation = 2;
    CHECK(p.toWorld({3, 0}) == GridPoint{7, 10});
    Placement m{{0, 0}, 0, true};
    CHECK(m.toWorld({3, 0}) == GridPoint{-3, 0});
}

TEST_CASE("drawn RC resolves into three nets with a junction at ground", "[schematic]") {
    DrawnRc d;
    Connectivity c = d.s.connectivity();
    CHECK(c.unconnectedPins.empty());
    CHECK(c.pinGroup.at({d.v1, 1}) == c.pinGroup.at({d.gnd, 0}));
    CHECK(c.pinGroup.at({d.c1, 1}) == c.pinGroup.at({d.gnd, 0}));
    CHECK(c.pinGroup.at({d.v1, 0}) == c.pinGroup.at({d.r1, 0}));
    CHECK(c.pinGroup.at({d.r1, 1}) == c.pinGroup.at({d.c1, 0}));
    CHECK(c.pinGroup.at({d.r1, 0}) != c.pinGroup.at({d.r1, 1}));
    REQUIRE(c.junctions.size() == 1);
    CHECK(c.junctions[0] == GridPoint{0, 8});

    auto built = d.s.buildCircuit();
    Diagnostics diag;
    Netlist nl = NetlistGenerator::generate(*built.circuit, OpAnalysis{}, diag);
    CHECK(diag.items().empty());
    CHECK(nl.lines[2] == "R1 n1 n2 1000");
    CHECK(nl.lines[3] == "C1 n2 0 1e-05");
}

TEST_CASE("a wire end on the middle of another wire makes a T junction", "[schematic]") {
    Schematic s;
    int a = s.addPart(ComponentFactory::create("resistor", "R1"), {{0, 0}});
    int b = s.addPart(ComponentFactory::create("resistor", "R2"), {{20, 0}});
    int c = s.addPart(ComponentFactory::create("resistor", "R3"), {{10, 10}, 1});
    s.addWire({{3, 0}, {17, 0}});  // R1.2 to R2.1
    s.addWire({{10, 7}, {10, 0}}); // R3.1 up to the middle of that wire
    Connectivity con = s.connectivity();
    CHECK(con.pinGroup.at({a, 1}) == con.pinGroup.at({b, 0}));
    CHECK(con.pinGroup.at({c, 0}) == con.pinGroup.at({a, 1}));
    CHECK(con.junctions.size() == 1);
}

TEST_CASE("crossing wires do not connect", "[schematic]") {
    Schematic s;
    s.addWire({{0, 5}, {10, 5}});
    s.addWire({{5, 0}, {5, 10}});
    Connectivity c = s.connectivity();
    CHECK(c.wireGroup.at(s.wires()[0].id) != c.wireGroup.at(s.wires()[1].id));
    CHECK(c.junctions.empty());
}

TEST_CASE("two labels on one drawn pin both count", "[schematic]") {
    Schematic s;
    s.addPart(std::make_unique<Resistor>("R1"), {{0, 0}});  // (-3,0) (3,0)
    s.addPart(std::make_unique<Resistor>("R2"), {{20, 0}});
    s.addPart(std::make_unique<Resistor>("R3"), {{40, 0}});
    s.addLabel({3, 0}, "A");
    s.addLabel({3, 0}, "B");
    s.addLabel({17, 0}, "A");
    s.addLabel({37, 0}, "B");
    const auto b = s.buildCircuit();
    Diagnostics d;
    const NetMap nets = b.circuit->resolveNets(d);
    const auto net = [&](size_t part, int pin) {
        return nets.netOf(b.circuit->find(b.partToComponent.at(s.parts()[part].id))->pin(pin));
    };
    CHECK(net(0, 1) == net(1, 0));
    CHECK(net(0, 1) == net(2, 0));
}

TEST_CASE("unconnected pins are reported; labels count as connections", "[schematic]") {
    Schematic s;
    int r = s.addPart(ComponentFactory::create("resistor", "R1"), {{0, 0}});
    CHECK(s.connectivity().unconnectedPins.size() == 2);
    s.addLabel({-3, 0}, "Vin");
    auto c = s.connectivity();
    REQUIRE(c.unconnectedPins.size() == 1);
    CHECK(c.unconnectedPins[0] == std::make_pair(r, 1));
}

TEST_CASE("moving a part drags the attached wire ends", "[schematic]") {
    DrawnRc d;
    d.s.move({{ItemType::Part, d.r1}}, {0, -2});
    Connectivity c = d.s.connectivity();
    CHECK(c.unconnectedPins.empty());
    CHECK(c.pinGroup.at({d.v1, 0}) == c.pinGroup.at({d.r1, 0}));
    // Wires stay horizontal/vertical.
    for (const auto& w : d.s.wires())
        for (size_t k = 0; k + 1 < w.points.size(); ++k)
            CHECK((w.points[k].x == w.points[k + 1].x || w.points[k].y == w.points[k + 1].y));
}

TEST_CASE("rotating keeps wires attached", "[schematic]") {
    Schematic s;
    int r = s.addPart(ComponentFactory::create("resistor", "R1"), {{0, 0}});
    s.addWire({{3, 0}, {10, 0}});
    s.rotate({{ItemType::Part, r}});
    const auto pins = s.pinPositions(*s.part(r));
    CHECK(pins[1] == GridPoint{0, 3});
    CHECK(s.wires()[0].points.front() == GridPoint{0, 3});
}

TEST_CASE("copies are deep and references auto-number", "[schematic]") {
    DrawnRc d;
    Schematic copy = d.s;
    copy.part(d.r1)->component->setParameter("value", 2e3);
    CHECK(*d.s.part(d.r1)->component->parameter("value") == 1e3);
    CHECK(d.s.nextReference("R") == "R2");
    CHECK(d.s.nextReference("C") == "C2");
}

TEST_CASE("pulse parameters are what a beginner expects", "[schematic]") {
    auto v = ComponentFactory::create("vpulse", "V1");
    CHECK(*v->parameter("frequency") == 20.0);
    CHECK(*v->parameter("duty") == 50.0);
    REQUIRE(v->setParameter("frequency", 1000));
    CHECK(*v->parameter("frequency") == 1000.0);
    CHECK(*v->parameter("duty") == 50.0);
    REQUIRE(v->setParameter("duty", 25));
    CHECK(*v->parameter("duty") == 25.0);
    CHECK_FALSE(v->setParameter("frequency", -1));
    auto r = ComponentFactory::create("resistor", "R1");
    CHECK_FALSE(r->setParameter("value", 0));
    CHECK(r->setParameter("tolerance", 1));
}

TEST_CASE("dragging a wire segment straightens it without moving anything else", "[schematic]") {
    using V = std::vector<GridPoint>;
    Schematic s;
    // Resistor pins at (-3,0) and (3,0).
    s.addPart(std::make_unique<Resistor>("R1", 1e3), {{0, 0}});
    // A wire from the right pin that went too far: right, down, back left.
    const int w = s.addWire({{3, 0}, {10, 0}, {10, 6}, {0, 6}});
    // Pull the vertical segment (index 1) back to x = 6.
    REQUIRE(s.dragWireSegment(w, 1, {-4, 3})); // the y part is ignored
    CHECK(s.wire(w)->points == V{{3, 0}, {6, 0}, {6, 6}, {0, 6}});
    CHECK(s.parts().front().placement.pos == GridPoint{0, 0});

    // The first segment ends on the pin: dragging it keeps the pin end and
    // adds a corner instead of pulling the wire off the pin.
    REQUIRE(s.dragWireSegment(w, 0, {0, -2}));
    CHECK(s.wire(w)->points.front() == GridPoint{3, 0});
    CHECK(s.wire(w)->points == V{{3, 0}, {3, -2}, {6, -2}, {6, 6}, {0, 6}});

    // The free end (0,6) moves with its segment.
    REQUIRE(s.dragWireSegment(w, 3, {0, 2}));
    CHECK(s.wire(w)->points.back() == GridPoint{0, 8});
}

TEST_CASE("dragging a wire end onto a pin connects it and keeps right angles", "[schematic]") {
    using V = std::vector<GridPoint>;
    Schematic s;
    s.addPart(std::make_unique<Resistor>("R1", 1e3), {{0, 0}}); // pins (-3,0) (3,0)
    // Wire ending one step short of the left pin, as in the user's drawing.
    const int w = s.addWire({{-10, 6}, {-10, 1}, {-4, 1}});
    REQUIRE(s.dragWirePoint(w, 2, {-3, 0}));
    const auto& pts = s.wire(w)->points;
    CHECK(pts.back() == GridPoint{-3, 0});
    for (size_t k = 0; k + 1 < pts.size(); ++k)
        CHECK((pts[k].x == pts[k + 1].x || pts[k].y == pts[k + 1].y));
    CHECK(s.isAttached({-3, 0}, w));
    // Moving a corner adds the corners needed on both sides.
    const int w2 = s.addWire({{20, 0}, {30, 0}, {30, 10}});
    REQUIRE(s.dragWirePoint(w2, 1, {32, 4}));
    CHECK(s.wire(w2)->points == V{{20, 0}, {32, 0}, {32, 4}, {30, 4}, {30, 10}});
}

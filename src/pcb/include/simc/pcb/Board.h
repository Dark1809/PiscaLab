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

#include "simc/pcb/FootprintChoice.h"
#include "simc/pcb/Geometry.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace simc::pcb {

enum class Side { Top, Bottom };
inline Side otherSide(Side s) { return s == Side::Top ? Side::Bottom : Side::Top; }
constexpr unsigned kTop = 1, kBottom = 2, kBothSides = 3;
inline unsigned maskOf(Side s) { return s == Side::Top ? kTop : kBottom; }

// What the board must respect, in micrometres.
struct Rules {
    enum class Preset { Factory, HomeMade, Custom } preset = Preset::Factory;
    Coord track = 250;       // width of a signal track
    Coord power = 600;       // width of a supply track (GND, +5V...)
    Coord clearance = 200;   // least gap between coppers that must not touch
    Coord edge = 300;        // least gap from the copper to the edge of the board
    Coord viaSize = 800;     // copper of a via
    Coord viaDrill = 400;    // its hole
    int layers = 2;          // copper sides: 1 = only the side `copper`
    // One side: what does not fit crosses over by the other side as a piece
    // of wire between two holes. Tracks and vias of that side are those wires.
    bool jumpers = false;
    Side copper = Side::Bottom; // when there is one side
    bool hasCopper(Side s) const { return layers > 1 || s == copper; }
    static Rules factory() { return {}; }
    // Toner transfer or marker, one side, drilled by hand.
    static Rules homeMade() { return {Preset::HomeMade, 800, 1200, 400, 800, 2000, 800, 1, true}; }
};

// Current of a net, in amperes. What the simulation measured is multiplied by
// the safety factor; what the user typed is taken as it is.
struct NetCurrent {
    double simulated = 0;
    std::optional<double> typed;
    bool operator==(const NetCurrent& o) const { return simulated == o.simulated && typed == o.typed; }
};
struct CurrentRules {
    double factor = 2;   // the simulation may miss the worst case
    double heating = 10; // °C above the air
    double copper = 35;  // thickness in micrometres (1 oz)
    bool operator==(const CurrentRules& o) const { return factor == o.factor && heating == o.heating && copper == o.copper; }
};

// What the user asks of the automatic placement, besides the rules.
struct AutoLimits {
    Coord width = 0, height = 0; // the board is no larger than this; 0 = as needed
    // As a designer does it: the capacitor beside the chip pin that it
    // steadies, and what gets hot at the edge.
    bool practice = true;
    bool operator==(const AutoLimits& o) const { return width == o.width && height == o.height && practice == o.practice; }
};

struct BoardPart {
    int id = 0;
    std::string reference;     // "R1"
    std::string kind;          // component kind, "" for a part only of the board
    std::string value;         // "1 kΩ", for the drawings and the parts list
    std::string footprint;     // makeFootprint() id; "" while none was chosen
    PinMap pins;               // symbol pin -> pads
    std::map<std::string, std::string> padNet; // pad number -> net
    Pt pos;
    int rotation = 0;          // quarter turns, clockwise on screen
    Side side = Side::Top;
    bool boardOnly = false;    // connector or screw hole added on the board
    bool locked = false;       // automatic placement leaves it alone
    // Position and turn of the reference text from the middle of the part;
    // unset: above it.
    std::optional<Pt> labelAt;
    bool showReference = true;

    Pt toBoard(Pt local) const;
    Shape toBoard(const Shape& local) const;
    Box toBoard(const Box& local) const;
    // Side of the board that the plug or the wires come from; {0, 0}: above.
    Pt outwards() const;
};

struct Track {
    int id = 0;
    Side side = Side::Bottom;
    Pt a, b;
    Coord width = 0;
    std::string net;
    bool locked = false; // routing everything again keeps it
    Shape shape() const { return Shape::line(a, b, width); }
};

struct Via {
    int id = 0;
    Pt pos;
    Coord size = 0, drill = 0;
    std::string net;
    bool locked = false;
};

struct BoardText {
    int id = 0;
    Pt pos;
    std::string text; // UTF-8
    Coord height = 1500;
    int rotation = 0;
    Side side = Side::Top;
};

// Any piece of copper of the board, ready for distance checks.
struct Copper {
    enum class Kind { Pad, Track, Via } kind = Kind::Pad;
    int id = 0;      // of the part, track or via
    int pad = 0;     // index in the pads of the footprint
    Shape shape;
    unsigned sides = kBothSides;
    std::string net; // "" = connected to nothing
    Coord drill = 0;
    bool plated = true;
    Pt at;           // middle of the pad or via; first end of the track
    Pt slot;         // half of a long hole, from its middle
    Shape hole() const { return Shape::line(at - slot, at + slot, drill); }
};

// A corner of a board that is not a plain rectangle.
struct BoardCorner {
    Pt at;
    Coord radius = 0; // 0 = sharp; no more than fits is used
    // How far the middle of the side up to the next corner leaves the straight
    // line: an arc, outwards when positive. A corner beside an arc is sharp.
    Coord bend = 0;
    bool operator==(const BoardCorner& o) const { return at == o.at && radius == o.radius && bend == o.bend; }
};

// A figure drawn beside the edge: closed, or a line that ends somewhere.
struct Figure {
    std::vector<BoardCorner> corners;
    bool closed = false;
    bool operator==(const Figure& o) const { return corners == o.corners && closed == o.closed; }
};

enum class BoardItem { Part, Track, Via, Text };
struct BoardRef {
    BoardItem type = BoardItem::Part;
    int id = 0;
    bool operator<(const BoardRef& o) const { return type != o.type ? type < o.type : id < o.id; }
    bool operator==(const BoardRef& o) const { return type == o.type && id == o.id; }
};

// The board of one circuit.
class Board {
public:
    bool started = false; // the user opened the board of this circuit
    Box outline{0, 0, mm(60), mm(40)};
    // Its real shape; empty = the whole outline. With corners the outline is
    // the box around them: change them with the functions of BoardShape.h.
    std::vector<BoardCorner> corners;
    // The user took the edge away and has not drawn another. The outline is
    // then only a box around everything, never shown nor made.
    bool bare = false;
    // What else was drawn, for the edge to be made of. Never made as it is;
    // change it with the functions of Sketch.h.
    std::vector<Figure> figures;
    Rules rules;
    std::vector<BoardPart> parts;
    std::vector<Track> tracks;
    std::vector<Via> vias;
    std::vector<BoardText> texts;
    std::string fill[2];              // net that fills the free area of top and bottom; "" = none
    std::set<std::string> powerNets;  // nets drawn with rules.power
    CurrentRules currentRules;
    AutoLimits limits;
    std::map<std::string, NetCurrent> currents; // nets without one follow the rules alone
    std::map<std::string, std::string> netNames; // net -> what to call it on screen

    int newId();
    BoardPart* part(int id);
    const BoardPart* part(int id) const;
    BoardPart* partByReference(const std::string& ref);
    Track* track(int id);
    Via* via(int id);
    BoardText* text(int id);
    bool contains(BoardRef r) const;

    int addTrack(Side side, Pt a, Pt b, Coord width, const std::string& net);
    int addVia(Pt pos, const std::string& net);
    bool remove(BoardRef r);
    // Tracks and vias; the locked ones too if asked.
    void clearRouting(bool lockedToo = false);
    // Pieces of wire that cross over a board with one side of copper.
    int wireCount() const;
    // Reference not used yet: "J1", "J2"...
    std::string nextReference(const std::string& prefix) const;

    // Moves, turns (quarter turns) or flips parts. Track ends on their pads
    // go along.
    void movePart(int id, Pt delta) { place(id, [delta](BoardPart& p) { p.pos = p.pos + delta; }); }
    void rotatePart(int id, int quarters = 1);
    void flipPart(int id);
    template <class F> void place(int id, F change) {
        BoardPart* p = part(id);
        if (!p) return;
        const auto before = padCenters(*p);
        change(*p);
        followPads(before, padCenters(*p));
    }

    // Copper of every pad, track and via (screw holes too, not plated).
    std::vector<Copper> copper() const;
    std::vector<Copper> padCopper(const BoardPart& p) const;
    // Current the tracks of a net must carry; 0 when nobody said.
    double currentOf(const std::string& net) const;
    // What that current asks for, and the width of a new track: the larger of
    // it and the rules.
    Coord currentWidth(const std::string& net) const;
    Coord widthFor(const std::string& net) const { return std::max(powerNets.count(net) ? rules.power : rules.track, currentWidth(net)); }
    std::string netName(const std::string& net) const;
    // Larger than the limits of the user.
    bool tooLarge() const { return (limits.width && outline.width() > limits.width) || (limits.height && outline.height() > limits.height); }
    Box partsBounds() const;
    // Grows or shrinks the outline to the parts and tracks, with a margin. A
    // board of another shape keeps it, as large as everything needs.
    void fitOutline(Coord margin = mm(3));
    // Gives tracks and vias the net of the pads they reach.
    void refreshNets();

private:
    std::vector<Pt> padCenters(const BoardPart& p) const;
    void followPads(const std::vector<Pt>& before, const std::vector<Pt>& after);
};

// Footprint of a part, cached; an empty one while none was chosen.
const Footprint& footprintOf(const BoardPart& p);

// Copper that covers the free area of one side ("plano de terra"), joined to
// the pads of its net by four thin bridges so that they can be soldered.
// Loose islands are left out.
struct FillArea {
    struct Island {
        std::vector<Pt> outer;
        std::vector<std::vector<Pt>> holes;
        std::vector<int> joined; // items of Board::copper() that it joins
    };
    Side side = Side::Bottom;
    std::string net;
    std::vector<Island> islands;
};

// Which pads are joined by copper and what is left to do.
struct Missing { // a connection still to be made
    std::string net;
    Pt a, b;
};
struct BoardLinks {
    std::vector<int> group;       // per item of Board::copper(): joined items share a number
    std::vector<Missing> missing; // straight lines between what is not joined yet
    int total = 0;                // connections of the circuit (pads - 1, per net)
};
BoardLinks findLinks(const Board& b, const std::vector<Copper>& copper, const std::vector<FillArea>& fill = {});

} // namespace simc::pcb

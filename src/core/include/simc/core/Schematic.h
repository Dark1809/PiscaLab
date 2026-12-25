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

#include "simc/core/Circuit.h"
#include "simc/core/Component.h"
#include "simc/core/Diagnostics.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace simc {

// Integer position on the schematic grid.
struct GridPoint {
    int x = 0;
    int y = 0;
    bool operator==(const GridPoint& o) const { return x == o.x && y == o.y; }
    bool operator!=(const GridPoint& o) const { return !(*this == o); }
    bool operator<(const GridPoint& o) const { return x != o.x ? x < o.x : y < o.y; }
    GridPoint operator+(const GridPoint& o) const { return {x + o.x, y + o.y}; }
    GridPoint operator-(const GridPoint& o) const { return {x - o.x, y - o.y}; }
};

// Pin positions and body box of a symbol, in local grid units, before
// rotation and mirroring.
struct SymbolShape {
    std::vector<GridPoint> pins; // same order as Component::pins()
    GridPoint bodyMin, bodyMax;
};
SymbolShape symbolShape(const std::string& kindId);
// Shape of a placed part: a box part (BoxPart) has its own layout.
SymbolShape symbolShape(const Component& component);

// Where and how a symbol is drawn. Rotation is in 90° clockwise steps;
// mirroring flips the symbol left-right before rotating.
struct Placement {
    GridPoint pos;
    int rotation = 0;
    bool mirrored = false;
    GridPoint toWorld(GridPoint local) const;
};

struct Part {
    int id = 0;
    std::unique_ptr<Component> component;
    Placement placement;
};

struct Wire {
    int id = 0;
    std::vector<GridPoint> points; // polyline, at least two points
};

struct NetLabel {
    int id = 0;
    GridPoint pos;
    std::string text;
    int rotation = 0; // where the name runs from the point: 0 right, 1 down, 2 left, 3 up
};

enum class ProbeKind { Voltage, Current, DmmPlus, DmmMinus };

// Voltage probe: placed on a point of a net. Current probe: on a part.
// DmmPlus / DmmMinus: the red and black leads of the multimeter panel; they
// sit on a net like a voltage probe, at most one of each in a drawing.
struct Probe {
    int id = 0;
    ProbeKind kind = ProbeKind::Voltage;
    GridPoint pos;
    std::string partReference; // current probes only
};

enum class ItemType { Part, Wire, Label, Probe };
// True for probes that sit on a net (voltage probe and multimeter leads).
inline bool onNet(ProbeKind k) { return k != ProbeKind::Current; }
// True for oscilloscope channels (CH1, CH2...).
inline bool isScopeChannel(ProbeKind k) { return k == ProbeKind::Voltage || k == ProbeKind::Current; }

struct ItemRef {
    ItemType type = ItemType::Part;
    int id = 0;
    bool operator<(const ItemRef& o) const { return type != o.type ? type < o.type : id < o.id; }
    bool operator==(const ItemRef& o) const { return type == o.type && id == o.id; }
};

// Result of the geometric connectivity analysis.
struct Connectivity {
    std::map<std::pair<int, int>, int> pinGroup; // (part id, pin) -> group
    std::map<int, int> wireGroup;                // wire id -> group
    std::vector<GridPoint> junctions;            // where three or more conductors meet
    std::vector<std::pair<int, int>> unconnectedPins; // (part id, pin)
    std::optional<int> groupAt(GridPoint p) const;
    std::map<GridPoint, int> pointGroup; // every pin, wire end and wire vertex
};

// The schematic document: placed symbols, wires, labels and probes. It is
// copyable (deep copy), which the editor uses for undo snapshots.
class Schematic {
public:
    Schematic() = default;
    Schematic(const Schematic& other);
    Schematic& operator=(const Schematic& other);
    Schematic(Schematic&&) = default;
    Schematic& operator=(Schematic&&) = default;

    int addPart(std::unique_ptr<Component> c, Placement p);
    int addWire(std::vector<GridPoint> points);
    int addLabel(GridPoint pos, std::string text, int rotation = 0);
    int addProbe(Probe probe);
    bool remove(ItemRef item);
    void clear();

    const std::vector<Part>& parts() const { return parts_; }
    const std::vector<Wire>& wires() const { return wires_; }
    const std::vector<NetLabel>& labels() const { return labels_; }
    const std::vector<Probe>& probes() const { return probes_; }
    Part* part(int id);
    const Part* part(int id) const;
    const Part* partByReference(const std::string& ref) const;
    Wire* wire(int id);
    NetLabel* label(int id);
    Probe* probe(int id);
    bool contains(ItemRef item) const;
    bool empty() const { return parts_.empty() && wires_.empty() && labels_.empty() && probes_.empty(); }

    std::vector<GridPoint> pinPositions(const Part& p) const;
    // First unused reference for a prefix: "R" -> "R3".
    std::string nextReference(const std::string& prefix) const;

    // Moves the items by `delta`. Wire ends attached to a moved pin follow
    // it, and the next corner is adjusted so wires stay horizontal/vertical.
    void move(const std::set<ItemRef>& items, GridPoint delta);
    // Wire editing as in Proteus: drag one segment of a wire sideways (it
    // stays horizontal/vertical and the segments next to it stretch), or
    // drag one end or corner point. A wire end that is connected to a pin
    // or another wire stays where it is: a corner is added instead.
    // Nothing else in the drawing moves. Returns false if nothing changed.
    bool dragWireSegment(int wireId, int segment, GridPoint delta);
    bool dragWirePoint(int wireId, int index, GridPoint to);
    // True if a pin or another wire touches this point.
    bool isAttached(GridPoint p, int exceptWire) const;
    // Rotates (90° clockwise) or mirrors parts in place; wires follow.
    void rotate(const std::set<ItemRef>& items);
    void mirror(const std::set<ItemRef>& items);

    Connectivity connectivity() const;
    // Net group of a point: a pin, a wire vertex, or any point on a wire.
    std::optional<int> groupAt(const Connectivity& c, GridPoint p) const;

    // Netlist-ready circuit built from the drawing.
    struct Built {
        std::unique_ptr<Circuit> circuit;
        std::map<int, ComponentId> partToComponent;
        std::map<int, PinRef> voltageProbePin; // probe id -> a pin on that net
    };
    Built buildCircuit() const;

private:
    void relocatePins(const std::map<GridPoint, GridPoint>& moved, const std::set<int>& skipWires);
    int newId() { return nextId_++; }

    std::vector<Part> parts_;
    std::vector<Wire> wires_;
    std::vector<NetLabel> labels_;
    std::vector<Probe> probes_;
    int nextId_ = 1;
};

// True if p lies on the segment a-b (end points included).
bool onSegment(GridPoint p, GridPoint a, GridPoint b);

} // namespace simc

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Connectors.h"
#include "simc/core/Schematic.h"
#include "simc/core/BoxPart.h"
#include "simc/core/Digital.h"
#include "simc/core/Displays.h"
#include "simc/core/Modules.h"

#include <algorithm>
#include <functional>
#include <numeric>

namespace simc {

namespace {
// The origin is pin 1, so that a connector grows downwards. The special
// plugs have their pins on the right, as a supply at the left of the drawing.
SymbolShape connectorShape(const Connector& c) {
    const std::string kind = c.kindId();
    if (kind == "conn-audio") return {{{4, -2}, {4, 0}, {4, 2}}, {-4, -3}, {3, 3}};
    if (kind == "conn-dc") return {{{4, -2}, {4, 2}, {4, 0}}, {-4, -3}, {3, 3}};
    if (kind == "conn-usbc") return {{{4, -3}, {4, 3}, {4, -1}, {4, 1}}, {-4, -4}, {3, 4}};
    if (c.rows() == 1) {
        SymbolShape s{{}, {2, -1}, {4, 2 * c.pinCount() - 1}};
        for (int i = 0; i < c.pinCount(); ++i) s.pins.push_back({0, 2 * i});
        return s;
    }
    const bool named = kind == "conn-icsp";
    const int width = named ? 8 : 6;
    SymbolShape s{{}, {2, -1}, {2 + width, c.pinCount() - 1}};
    for (int i = 0; i < c.pinCount(); ++i) s.pins.push_back({i % 2 ? width + 4 : 0, i / 2 * 2});
    return s;
}
} // namespace

SymbolShape symbolShape(const Component& c) {
    if (const BoxDefinition* box = c.boxDefinition()) return boxShape(*box);
    if (const auto* conn = dynamic_cast<const Connector*>(&c)) return connectorShape(*conn);
    return symbolShape(c.kindId());
}

namespace {
// Blocks of the digital library: inputs on the left (and the select ones at
// the bottom), outputs on the right, 2 apart and centred.
SymbolShape blockShape(const LogicBlockSpec& spec) {
    const int left = int(spec.left.size()), right = int(spec.right.size()), bottom = int(spec.bottom.size());
    const int half = std::max(left, right) + 1;
    SymbolShape s{{}, {-spec.halfWidth, -half}, {spec.halfWidth, half + (bottom > 0 ? 1 : 0)}};
    for (int i = 0; i < left; ++i) s.pins.push_back({-spec.halfWidth - 2, 2 * i - left + 1});
    for (int i = 0; i < bottom; ++i) s.pins.push_back({2 * i - bottom + 1, s.bodyMax.y + 2});
    for (int i = 0; i < right; ++i) s.pins.push_back({spec.halfWidth + 2, 2 * i - right + 1});
    return s;
}
} // namespace

SymbolShape symbolShape(const std::string& kind) {
    if (const auto* conn = Connector::spec(kind)) return connectorShape(Connector(*conn, {}));
    if (kind == "ground") return {{{0, 0}}, {-1, 0}, {1, 2}};
    if (kind == "vterm") return {{{0, 0}}, {-2, -3}, {2, 0}};
    if (kind == "vgen") return {{{0, 0}}, {-2, -3}, {2, 0}};
    if (kind == "mux4") return {{{-5, -5}, {-5, -3}, {-5, -1}, {-5, 1}, {-5, 3}, {-5, 5}, {5, 0}}, {-3, -7}, {3, 6}};
    if (kind == "demux2") return {{{-5, -1}, {-5, 1}, {5, -1}, {5, 1}}, {-3, -3}, {3, 3}};
    if (kind == "demux4") return {{{-5, -2}, {-5, 0}, {-5, 2}, {5, -3}, {5, -1}, {5, 1}, {5, 3}}, {-3, -5}, {3, 5}};
    if (kind == "decoder") return {{{-5, -1}, {-5, 1}, {5, -3}, {5, -1}, {5, 1}, {5, 3}}, {-3, -5}, {3, 5}};
    if (kind == "encoder") return {{{-5, -3}, {-5, -1}, {-5, 1}, {-5, 3}, {5, -1}, {5, 1}}, {-3, -5}, {3, 5}};
    if (kind == "diode" || kind == "switch" || kind == "button" || kind == "zener" || kind == "schottky" ||
        kind == "diac")
        return {{{-3, 0}, {3, 0}}, {-2, -1}, {2, 1}};
    if (kind == "led") return {{{-3, 0}, {3, 0}}, {-2, -2}, {2, 1}};
    if (kind == "npn" || kind == "nmos" || kind == "pnp" || kind == "pmos" || kind == "njf" || kind == "pjf")
        return {{{-3, 0}, {1, -3}, {1, 3}}, {-2, -2}, {2, 2}};
    if (kind == "scr") return {{{-3, 0}, {3, 0}, {1, 3}}, {-2, -1}, {2, 2}};
    if (kind == "triac") return {{{3, 0}, {-3, 0}, {1, 3}}, {-2, -2}, {2, 2}};
    if (kind == "bridge") return {{{0, -4}, {0, 4}, {4, 0}, {-4, 0}}, {-3, -3}, {3, 3}};
    if (kind == "opamp") return {{{-4, 1}, {-4, -1}, {4, 0}, {0, -3}, {0, 3}}, {-3, -3}, {3, 3}};
    if (kind == "regulator") return {{{-4, 0}, {0, 3}, {4, 0}}, {-2, -1}, {2, 2}};
    if (kind == "transformer") return {{{-3, -2}, {-3, 2}, {3, -2}, {3, 2}}, {-2, -2}, {2, 2}};
    if (kind == "crystal") return {{{-3, 0}, {3, 0}}, {-2, -2}, {2, 2}};
    if (kind == "spdt") return {{{-3, 0}, {3, -1}, {3, 1}}, {-2, -1}, {2, 1}};
    if (kind == "vcvs" || kind == "vccs" || kind == "cccs" || kind == "ccvs")
        return {{{2, -4}, {2, 4}, {-3, -2}, {-3, 2}}, {-2, -3}, {3, 3}};
    if (kind == "funcgen" || kind == "battery") return {{{0, -4}, {0, 4}}, {-3, -3}, {3, 3}};
    if (kind == "motor-dc" || kind == "motor-dcp") return {{{0, -4}, {0, 4}}, {-3, -3}, {3, 3}};
    if (kind == "servo") return {{{-4, -2}, {-4, 0}, {-4, 2}}, {-3, -3}, {3, 3}};
    if (kind == "stepper") return {{{-4, -3}, {-4, -1}, {-4, 1}, {-4, 3}}, {-3, -4}, {3, 4}};
    if (kind == "stepper-uni") return {{{-4, -4}, {-4, -2}, {-4, 0}, {-4, 2}, {-4, 4}}, {-3, -5}, {3, 5}};
    if (kind == "joystick") return {{{-6, -4}, {-6, -2}, {-6, 0}, {-6, 2}, {-6, 4}}, {-5, -5}, {5, 5}};
    if (kind == "keypad4x4")
        return {{{-10, -7}, {-10, -5}, {-10, -3}, {-10, -1}, {-10, 1}, {-10, 3}, {-10, 5}, {-10, 7}}, {-8, -8}, {8, 8}};
    if (kind == "hcsr04") return {{{-3, 7}, {-1, 7}, {1, 7}, {3, 7}}, {-9, -5}, {9, 5}};
    if (kind == "dht11") return {{{-2, 9}, {0, 9}, {2, 9}}, {-5, -7}, {5, 7}};
    if (isBusModuleKind(kind)) return {{{-3, 9}, {-1, 9}, {1, 9}, {3, 9}}, {-6, -7}, {6, 7}};
    if (isSdCardKind(kind)) return {{{-5, 9}, {-3, 9}, {-1, 9}, {1, 9}, {3, 9}, {5, 9}}, {-7, -7}, {7, 7}};
    // Displays: the pins where the real ones have them.
    if (kind == "seg7")
        return {{{-4, 9}, {-2, 9}, {0, 9}, {2, 9}, {4, 9}, {4, -9}, {2, -9}, {0, -9}, {-2, -9}, {-4, -9}}, {-5, -7}, {5, 7}};
    if (kind == "seg7x4")
        return {{{-10, 9}, {-6, 9}, {-2, 9}, {2, 9}, {6, 9}, {10, 9}, {10, -9}, {6, -9}, {2, -9}, {-2, -9}, {-6, -9}, {-10, -9}},
                {-15, -7}, {15, 7}};
    if (kind == "lcd1602" || kind == "lcd2004") {
        SymbolShape s{{}, {-18, -7}, {18, 7}};
        if (kind == "lcd2004") s = {{}, {-20, -10}, {20, 10}};
        for (int i = 0; i < 16; ++i) s.pins.push_back({-15 + 2 * i, s.bodyMin.y - 2});
        return s;
    }
    if (kind == "lcd1602i2c") return {{{-22, -3}, {-22, -1}, {-22, 1}, {-22, 3}}, {-20, -5}, {18, 5}};
    if (kind == "lcd2004i2c") return {{{-24, -3}, {-24, -1}, {-24, 1}, {-24, 3}}, {-22, -8}, {20, 8}};
    if (kind == "oled12864") return {{{-3, -11}, {-1, -11}, {1, -11}, {3, -11}}, {-14, -9}, {14, 8}};
    if (kind == "oled12864spi") return {{{-6, -11}, {-4, -11}, {-2, -11}, {0, -11}, {2, -11}, {4, -11}, {6, -11}}, {-14, -9}, {14, 8}};
    if (kind == "matrix8x8") return {{{-11, -4}, {-11, -2}, {-11, 0}, {-11, 2}, {-11, 4}}, {-9, -7}, {8, 7}};
    if (kind == "matrix32x8") return {{{-23, -4}, {-23, -2}, {-23, 0}, {-23, 2}, {-23, 4}}, {-21, -6}, {20, 6}};
    if (const auto [w, h] = colourSize(kind); w > 0) {
        SymbolShape s{{}, {-12, -18}, {12, 16}};
        if (kind == "tft128x160") s = {{}, {-10, -14}, {10, 12}};
        if (kind == "tft240x240") s = {{}, {-11, -13}, {11, 11}};
        const int pins = kind == "tft240x320" ? 9 : kind == "tft128x160" ? 8 : 7;
        for (int i = 0; i < pins; ++i) s.pins.push_back({2 * i - 2 * (pins / 2), s.bodyMin.y - 2});
        return s;
    }
    if (kind == "voltmeter" || kind == "ammeter") return {{{-3, 0}, {3, 0}}, {-2, -2}, {2, 2}};
    if (kind == "potentiometer") return {{{-3, 0}, {0, -3}, {3, 0}}, {-2, -2}, {2, 1}};
    // Digital parts.
    if (kind == "tribuf") return {{{-4, 0}, {0, 3}, {4, 0}}, {-2, -2}, {2, 2}};
    if (kind == "lhex") return {{{-3, 6}, {-1, 6}, {1, 6}, {3, 6}}, {-4, -5}, {4, 4}};
    if (kind == "and3" || kind == "or3" || kind == "nand3" || kind == "nor3")
        return {{{-4, -2}, {-4, 0}, {-4, 2}, {4, 0}}, {-2, -3}, {2, 3}};
    if (kind == "and4" || kind == "or4" || kind == "nand4" || kind == "nor4")
        return {{{-4, -3}, {-4, -1}, {-4, 1}, {-4, 3}, {4, 0}}, {-2, -4}, {2, 4}};
    if (kind == "not" || kind == "buffer") return {{{-4, 0}, {4, 0}}, {-2, -2}, {2, 2}};
    if (kind == "and2" || kind == "or2" || kind == "nand2" || kind == "nor2" || kind == "xor2" || kind == "xnor2")
        return {{{-4, -1}, {-4, 1}, {4, 0}}, {-2, -2}, {2, 2}};
    if (kind == "dff" || kind == "tff" || kind == "srlatch")
        return {{{-5, -2}, {-5, 2}, {5, -2}, {5, 2}}, {-3, -4}, {3, 4}};
    if (kind == "jkff") return {{{-5, -2}, {-5, 0}, {-5, 2}, {5, -2}, {5, 2}}, {-3, -4}, {3, 4}};
    if (kind == "counter4")
        return {{{-5, -2}, {-5, 2}, {5, -3}, {5, -1}, {5, 1}, {5, 3}}, {-3, -5}, {3, 5}};
    if (kind == "mux2") return {{{-5, -2}, {-5, 0}, {-5, 2}, {5, 0}}, {-3, -4}, {3, 4}};
    if (kind == "clock") return {{{4, 0}}, {-2, -2}, {2, 2}};
    if (kind == "lswitch") return {{{3, 0}}, {-2, -1}, {1, 1}};
    if (kind == "lled") return {{{-3, 0}}, {-1, -1}, {1, 1}};
    if (const LogicBlockSpec* spec = LogicBlock::spec(kind)) return blockShape(*spec);
    // Sources (v..., i...); the inductor also starts with "i" but lies like a resistor.
    if (kind != "inductor" && kind.size() > 1 && (kind[0] == 'v' || kind[0] == 'i'))
        return {{{0, -4}, {0, 4}}, {-3, -3}, {3, 3}};
    // Two-terminal passives (resistor, capacitor, inductor) and default.
    return {{{-3, 0}, {3, 0}}, {-2, -1}, {2, 1}};
}

GridPoint Placement::toWorld(GridPoint local) const {
    GridPoint p = local;
    if (mirrored) p.x = -p.x;
    for (int i = 0; i < ((rotation % 4) + 4) % 4; ++i) p = {-p.y, p.x}; // 90° clockwise, y down
    return pos + p;
}

bool onSegment(GridPoint p, GridPoint a, GridPoint b) {
    const long cross = long(b.x - a.x) * (p.y - a.y) - long(b.y - a.y) * (p.x - a.x);
    if (cross != 0) return false;
    return std::min(a.x, b.x) <= p.x && p.x <= std::max(a.x, b.x) &&
           std::min(a.y, b.y) <= p.y && p.y <= std::max(a.y, b.y);
}

std::optional<int> Connectivity::groupAt(GridPoint p) const {
    auto it = pointGroup.find(p);
    if (it == pointGroup.end()) return std::nullopt;
    return it->second;
}

// --- copy -------------------------------------------------------------

Schematic::Schematic(const Schematic& o) { *this = o; }

Schematic& Schematic::operator=(const Schematic& o) {
    if (this == &o) return *this;
    parts_.clear();
    for (const auto& p : o.parts_) parts_.push_back(Part{p.id, p.component->clone(), p.placement});
    wires_ = o.wires_;
    labels_ = o.labels_;
    probes_ = o.probes_;
    notes_ = o.notes_;
    pages_ = o.pages_;
    nextId_ = o.nextId_;
    return *this;
}

// --- editing ----------------------------------------------------------

int Schematic::addPart(std::unique_ptr<Component> c, Placement p) {
    const int id = newId();
    parts_.push_back(Part{id, std::move(c), p});
    return id;
}

int Schematic::addWire(std::vector<GridPoint> points) {
    // Drop repeated points and corners that do not turn.
    std::vector<GridPoint> clean;
    for (const auto& p : points) {
        if (!clean.empty() && clean.back() == p) continue;
        if (clean.size() >= 2 && onSegment(clean.back(), clean[clean.size() - 2], p)) clean.back() = p;
        else clean.push_back(p);
    }
    if (clean.size() < 2) return 0;
    const int id = newId();
    wires_.push_back(Wire{id, std::move(clean)});
    return id;
}

namespace {
// Drops repeated points and corners that do not turn.
std::vector<GridPoint> cleanPolyline(const std::vector<GridPoint>& points) {
    std::vector<GridPoint> clean;
    for (const auto& p : points) {
        if (!clean.empty() && clean.back() == p) continue;
        if (clean.size() >= 2 && onSegment(clean.back(), clean[clean.size() - 2], p)) clean.back() = p;
        else clean.push_back(p);
    }
    return clean;
}
} // namespace

bool Schematic::isAttached(GridPoint p, int exceptWire) const {
    for (const auto& part : parts_)
        for (const auto& pin : pinPositions(part))
            if (pin == p) return true;
    for (const auto& w : wires_) {
        if (w.id == exceptWire) continue;
        for (size_t k = 0; k + 1 < w.points.size(); ++k)
            if (onSegment(p, w.points[k], w.points[k + 1])) return true;
    }
    for (const auto& l : labels_)
        if (l.pos == p) return true;
    return false;
}

bool Schematic::dragWireSegment(int wireId, int segment, GridPoint delta) {
    Wire* w = wire(wireId);
    if (!w || segment < 0 || segment + 1 >= int(w->points.size())) return false;
    std::vector<GridPoint> pts = w->points;
    const GridPoint a = pts[segment], b = pts[segment + 1];
    // Only sideways: a horizontal segment moves up/down, a vertical one left/right.
    GridPoint d = delta;
    if (a.y == b.y) d.x = 0;
    else if (a.x == b.x) d.y = 0;
    if (d == GridPoint{}) return false;
    int s = segment;
    const bool firstEnd = s == 0, lastEnd = s + 2 == int(pts.size());
    // A connected end stays put: keep a copy of it as the new end.
    if (lastEnd && isAttached(b, wireId)) pts.push_back(b);
    if (firstEnd && isAttached(a, wireId)) {
        pts.insert(pts.begin(), a);
        ++s;
    }
    pts[s] = pts[s] + d;
    pts[s + 1] = pts[s + 1] + d;
    auto clean = cleanPolyline(pts);
    if (clean.size() < 2 || clean == w->points) return false;
    w->points = std::move(clean);
    return true;
}

bool Schematic::dragWirePoint(int wireId, int index, GridPoint to) {
    Wire* w = wire(wireId);
    if (!w || index < 0 || index >= int(w->points.size())) return false;
    std::vector<GridPoint> pts = w->points;
    const GridPoint old = pts[index];
    if (old == to) return false;
    pts[index] = to;
    // Keep the segments horizontal/vertical: add a corner next to the moved
    // point, in the direction the old segment had.
    auto corner = [&](GridPoint neighbour) {
        const bool wasHorizontal = neighbour.y == old.y;
        return wasHorizontal ? GridPoint{to.x, neighbour.y} : GridPoint{neighbour.x, to.y};
    };
    std::vector<GridPoint> out;
    for (int i = 0; i < int(pts.size()); ++i) {
        if (i == index && i > 0) {
            const GridPoint c = corner(pts[i - 1]);
            if (c != pts[i - 1] && c != to) out.push_back(c);
        }
        out.push_back(pts[i]);
        if (i == index && i + 1 < int(pts.size())) {
            const GridPoint c = corner(pts[i + 1]);
            if (c != pts[i + 1] && c != to) out.push_back(c);
        }
    }
    auto clean = cleanPolyline(out);
    if (clean.size() < 2 || clean == w->points) return false;
    w->points = std::move(clean);
    return true;
}

int Schematic::addLabel(GridPoint pos, std::string text, int rotation) {
    const int id = newId();
    labels_.push_back(NetLabel{id, pos, std::move(text), ((rotation % 4) + 4) % 4});
    return id;
}

void Schematic::takeProbes(const Schematic& from) {
    probes_ = from.probes_;
    nextId_ = std::max(nextId_, from.nextId_);
}

int Schematic::addProbe(Probe probe) {
    // The multimeter has one red and one black lead: placing it again moves it.
    if (probe.kind == ProbeKind::DmmPlus || probe.kind == ProbeKind::DmmMinus)
        probes_.erase(std::remove_if(probes_.begin(), probes_.end(), [&](const Probe& p) { return p.kind == probe.kind; }),
                      probes_.end());
    probe.id = newId();
    probes_.push_back(std::move(probe));
    return probes_.back().id;
}

int Schematic::addNote(Note note) {
    note.id = newId();
    notes_.push_back(std::move(note));
    return notes_.back().id;
}

namespace {
template <class V>
bool eraseId(V& v, int id) {
    auto it = std::find_if(v.begin(), v.end(), [id](const auto& x) { return x.id == id; });
    if (it == v.end()) return false;
    v.erase(it);
    return true;
}
template <class V>
auto findId(V& v, int id) -> decltype(&v.front()) {
    for (auto& x : v)
        if (x.id == id) return &x;
    return nullptr;
}
} // namespace

bool Schematic::remove(ItemRef item) {
    switch (item.type) {
    case ItemType::Part: {
        const Part* p = part(item.id);
        if (!p) return false;
        // Current probes on this part go with it.
        const std::string ref = p->component->reference();
        probes_.erase(std::remove_if(probes_.begin(), probes_.end(),
                                     [&](const Probe& pr) {
                                         return pr.kind == ProbeKind::Current && pr.partReference == ref;
                                     }),
                      probes_.end());
        return eraseId(parts_, item.id);
    }
    case ItemType::Wire: return eraseId(wires_, item.id);
    case ItemType::Label: return eraseId(labels_, item.id);
    case ItemType::Probe: return eraseId(probes_, item.id);
    case ItemType::Note: return eraseId(notes_, item.id);
    }
    return false;
}

void Schematic::clear() {
    parts_.clear();
    wires_.clear();
    labels_.clear();
    probes_.clear();
    notes_.clear();
    pages_ = {SchematicPage{}};
}

// --- sheets ---------------------------------------------------------------

int Schematic::slotOf(int x) {
    const long shifted = long(x) + kPageSpan / 2;
    return int(shifted >= 0 ? shifted / kPageSpan : -((-shifted + kPageSpan - 1) / kPageSpan));
}

const SchematicPage* Schematic::page(int slot) const {
    for (const auto& p : pages_)
        if (p.slot == slot) return &p;
    return nullptr;
}

int Schematic::slotOf(ItemRef item) const {
    auto* self = const_cast<Schematic*>(this);
    switch (item.type) {
    case ItemType::Part:
        if (const Part* p = part(item.id)) return slotOf(p->placement.pos.x);
        break;
    case ItemType::Wire:
        if (const Wire* w = self->wire(item.id)) return slotOf(w->points.front().x);
        break;
    case ItemType::Label:
        if (const NetLabel* l = self->label(item.id)) return slotOf(l->pos.x);
        break;
    case ItemType::Probe:
        if (const Probe* p = self->probe(item.id)) return slotOf(p->pos.x);
        break;
    case ItemType::Note:
        if (const Note* n = note(item.id)) return slotOf(n->x);
        break;
    }
    return pages_.front().slot;
}

int Schematic::addPage(std::string name, DrawingSheet sheet) {
    SchematicPage p;
    while (page(p.slot)) ++p.slot;
    for (const auto& q : pages_) p.group = std::max(p.group, q.group + 1);
    p.name = std::move(name);
    p.sheet = std::move(sheet);
    p.sheet.x = originX(p.slot) + (p.sheet.x - originX(slotOf(p.sheet.x)));
    pages_.push_back(std::move(p));
    return pages_.back().slot;
}

bool Schematic::removePage(int slot) {
    if (pages_.size() < 2 || !page(slot)) return false;
    std::set<int> rest;
    for (const auto& p : pages_)
        if (p.slot != slot) rest.insert(p.slot);
    *this = only(rest);
    for (auto& p : pages_) p.sheet.place = p.sheet.total = 0;
    return true;
}

bool Schematic::movePage(int from, int to) {
    const int n = int(pages_.size());
    if (from == to || from < 0 || to < 0 || from >= n || to >= n) return false;
    SchematicPage p = std::move(pages_[from]);
    pages_.erase(pages_.begin() + from);
    pages_.insert(pages_.begin() + to, std::move(p));
    return true;
}

bool Schematic::renamePage(int slot, std::string name) {
    for (auto& p : pages_)
        if (p.slot == slot && p.name != name) {
            p.name = std::move(name);
            return true;
        }
    return false;
}

bool Schematic::linked(int a, int b) const {
    const SchematicPage *pa = page(a), *pb = page(b);
    return pa && pb && pa->group == pb->group;
}

bool Schematic::setLinked(int a, int b, bool on) {
    if (a == b || !page(a) || !page(b) || linked(a, b) == on) return false;
    const int mine = page(a)->group, other = page(b)->group;
    int fresh = 0;
    for (const auto& p : pages_) fresh = std::max(fresh, p.group + 1);
    for (auto& p : pages_) {
        if (on && p.group == other) p.group = mine;
        if (!on && p.slot == b) p.group = fresh;
    }
    return true;
}

void Schematic::setPages(std::vector<SchematicPage> pages) {
    pages_.clear();
    for (auto& p : pages)
        if (!page(p.slot)) pages_.push_back(std::move(p));
    if (pages_.empty()) pages_.push_back({});
}

Schematic Schematic::only(const std::set<int>& slots) const {
    Schematic s = *this;
    auto out = [&](int x) { return !slots.count(slotOf(x)); };
    auto drop = [](auto& list, const auto& gone) { list.erase(std::remove_if(list.begin(), list.end(), gone), list.end()); };
    drop(s.parts_, [&](const Part& p) { return out(p.placement.pos.x); });
    drop(s.wires_, [&](const Wire& w) { return out(w.points.front().x); });
    drop(s.labels_, [&](const NetLabel& l) { return out(l.pos.x); });
    drop(s.notes_, [&](const Note& n) { return out(n.x); });
    drop(s.probes_, [&](const Probe& p) { return out(p.pos.x); });
    s.pages_.clear();
    for (const auto& p : pages_)
        if (slots.count(p.slot)) {
            s.pages_.push_back(p);
            s.pages_.back().sheet = sheet(p.slot); // "2/3" stays 2/3
        }
    if (s.pages_.empty()) s.pages_.push_back(pages_.front());
    return s;
}

Schematic Schematic::linkedWith(int slot) const {
    std::set<int> slots;
    for (const auto& p : pages_)
        if (linked(slot, p.slot)) slots.insert(p.slot);
    return only(slots);
}

std::string Schematic::netName(const NetLabel& l) const {
    if (pages_.size() < 2) return l.text;
    // The first sheet that has the name keeps it, with the ones linked to it.
    const std::string name = sanitizeNodeName(l.text);
    const int slot = slotOf(l.pos.x);
    if (name == "0") return l.text; // the ground is the same everywhere
    for (const auto& p : pages_) {
        if (linked(p.slot, slot)) return l.text;
        for (const auto& other : labels_)
            if (slotOf(other.pos.x) == p.slot && sanitizeNodeName(other.text) == name) {
                int first = slot;
                for (const auto& q : pages_)
                    if (linked(q.slot, slot)) first = std::min(first, q.slot);
                return l.text + "_f" + std::to_string(first + 1);
            }
    }
    return l.text;
}

DrawingSheet Schematic::sheet(int slot) const {
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        if (slot >= 0 && pages_[i].slot != slot) continue;
        DrawingSheet s = pages_[i].sheet;
        if (!s.total) {
            s.place = int(i) + 1;
            s.total = int(pages_.size());
        }
        return s;
    }
    return {};
}

void Schematic::setSheet(DrawingSheet s, int slot) {
    s.place = s.total = 0;
    for (auto& p : pages_)
        if (slot < 0 || p.slot == slot) {
            if (p.sheet.total) { // a copy with some of the sheets keeps its numbers
                s.place = p.sheet.place;
                s.total = p.sheet.total;
            }
            p.sheet = std::move(s);
            return;
        }
}

Part* Schematic::part(int id) { return findId(parts_, id); }
const Part* Schematic::part(int id) const { return const_cast<Schematic*>(this)->part(id); }
Wire* Schematic::wire(int id) { return findId(wires_, id); }
NetLabel* Schematic::label(int id) { return findId(labels_, id); }
Probe* Schematic::probe(int id) { return findId(probes_, id); }
Note* Schematic::note(int id) { return findId(notes_, id); }
const Note* Schematic::note(int id) const { return const_cast<Schematic*>(this)->note(id); }

const Part* Schematic::partByReference(const std::string& ref) const {
    for (const auto& p : parts_)
        if (p.component->reference() == ref) return &p;
    return nullptr;
}

bool Schematic::contains(ItemRef item) const {
    auto* self = const_cast<Schematic*>(this);
    switch (item.type) {
    case ItemType::Part: return self->part(item.id);
    case ItemType::Wire: return self->wire(item.id);
    case ItemType::Label: return self->label(item.id);
    case ItemType::Probe: return self->probe(item.id);
    case ItemType::Note: return self->note(item.id);
    }
    return false;
}

std::vector<GridPoint> Schematic::pinPositions(const Part& p) const {
    std::vector<GridPoint> out;
    for (const auto& local : symbolShape(*p.component).pins) out.push_back(p.placement.toWorld(local));
    return out;
}

std::string Schematic::nextReference(const std::string& prefix) const {
    std::set<std::string> used;
    for (const auto& p : parts_) used.insert(p.component->reference());
    for (int n = 1;; ++n) {
        std::string candidate = prefix + std::to_string(n);
        if (!used.count(candidate)) return candidate;
    }
}

void Schematic::relocatePins(const std::map<GridPoint, GridPoint>& moved, const std::set<int>& skipWires) {
    for (auto& w : wires_) {
        if (skipWires.count(w.id)) continue;
        auto& pts = w.points;
        for (int end : {0, static_cast<int>(pts.size()) - 1}) {
            auto it = moved.find(pts[end]);
            if (it == moved.end()) continue;
            const GridPoint from = pts[end], to = it->second;
            const int next = end == 0 ? 1 : static_cast<int>(pts.size()) - 2;
            if (pts.size() == 2) {
                // Single segment: add an elbow so the wire stays orthogonal.
                const GridPoint other = pts[next];
                pts[end] = to;
                if (to.x != other.x && to.y != other.y) {
                    const GridPoint elbow = from.y == other.y ? GridPoint{to.x, other.y}
                                                             : GridPoint{other.x, to.y};
                    pts.insert(pts.begin() + 1, elbow);
                }
            } else {
                GridPoint& n = pts[next];
                if (n.y == from.y) n.y = to.y;      // horizontal first segment
                else if (n.x == from.x) n.x = to.x; // vertical first segment
                pts[end] = to;
            }
        }
        // Remove repeated points created by the adjustment.
        pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
        if (pts.size() == 1) pts.push_back(pts.front());
    }
}

void Schematic::move(const std::set<ItemRef>& items, GridPoint d) {
    std::map<GridPoint, GridPoint> movedPins;
    std::set<int> movedWires;
    for (const auto& it : items) {
        switch (it.type) {
        case ItemType::Part:
            if (Part* p = part(it.id)) {
                for (const auto& pin : pinPositions(*p)) movedPins[pin] = pin + d;
                p->placement.pos = p->placement.pos + d;
            }
            break;
        case ItemType::Wire:
            if (Wire* w = wire(it.id)) {
                for (auto& pt : w->points) pt = pt + d;
                movedWires.insert(w->id);
            }
            break;
        case ItemType::Label:
            if (NetLabel* l = label(it.id)) l->pos = l->pos + d;
            break;
        case ItemType::Probe:
            if (Probe* p = probe(it.id)) p->pos = p->pos + d;
            break;
        case ItemType::Note:
            if (Note* n = note(it.id)) {
                n->x += d.x;
                n->y += d.y;
            }
            break;
        }
    }
    relocatePins(movedPins, movedWires);
    // Current probes follow their part.
    for (auto& pr : probes_)
        if (pr.kind == ProbeKind::Current)
            if (const Part* p = partByReference(pr.partReference); p && items.count({ItemType::Part, p->id}) &&
                                                               !items.count({ItemType::Probe, pr.id}))
                pr.pos = pr.pos + d;
}

namespace {
void transformParts(Schematic& s, const std::set<ItemRef>& items,
                    const std::function<void(Placement&)>& fn,
                    std::map<GridPoint, GridPoint>& moved) {
    for (const auto& it : items) {
        if (it.type != ItemType::Part) continue;
        Part* p = s.part(it.id);
        if (!p) continue;
        const auto before = s.pinPositions(*p);
        fn(p->placement);
        const auto after = s.pinPositions(*p);
        for (size_t i = 0; i < before.size(); ++i)
            if (before[i] != after[i]) moved[before[i]] = after[i];
    }
}
} // namespace

void Schematic::rotate(const std::set<ItemRef>& items) {
    std::map<GridPoint, GridPoint> moved;
    transformParts(*this, items, [](Placement& p) { p.rotation = (p.rotation + 1) % 4; }, moved);
    // Labels on their own turn the other way: the first turn stands them up.
    const bool onlyLabels = std::all_of(items.begin(), items.end(), [](const ItemRef& i) { return i.type == ItemType::Label; });
    for (const auto& it : items)
        if (NetLabel* l = it.type == ItemType::Label ? label(it.id) : nullptr) l->rotation = (l->rotation + (onlyLabels ? 3 : 1)) % 4;
    for (const auto& it : items)
        if (Note* n = it.type == ItemType::Note ? note(it.id) : nullptr) {
            if (n->kind == Note::Kind::Text) {
                n->rotation = (n->rotation + 3) % 4; // the first turn reads from the bottom up
            } else {
                n->x += (n->width - n->height) / 2;
                n->y -= (n->width - n->height) / 2;
                std::swap(n->width, n->height);
            }
        }
    relocatePins(moved, {});
}

void Schematic::mirror(const std::set<ItemRef>& items) {
    std::map<GridPoint, GridPoint> moved;
    transformParts(*this, items, [](Placement& p) { p.mirrored = !p.mirrored; }, moved);
    for (const auto& it : items)
        if (NetLabel* l = it.type == ItemType::Label ? label(it.id) : nullptr; l && l->rotation % 2 == 0) l->rotation = 2 - l->rotation;
    relocatePins(moved, {});
}

// --- connectivity -------------------------------------------------------

Connectivity Schematic::connectivity() const {
    // Nodes: every pin, then every wire. Union-find over them.
    struct PinNode { int part; int pin; GridPoint pos; };
    std::vector<PinNode> pins;
    for (const auto& p : parts_) {
        const auto pos = pinPositions(p);
        for (size_t i = 0; i < pos.size(); ++i) pins.push_back({p.id, static_cast<int>(i), pos[i]});
    }
    const size_t nPins = pins.size();
    std::vector<size_t> parent(nPins + wires_.size());
    std::iota(parent.begin(), parent.end(), 0);
    std::function<size_t(size_t)> root = [&](size_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    auto unite = [&](size_t a, size_t b) { parent[root(a)] = root(b); };

    // Connection points: pins and wire ends. A connection point joins every
    // other connection point at the same place and every wire passing over it.
    std::multimap<GridPoint, size_t> at;
    for (size_t i = 0; i < nPins; ++i) at.insert({pins[i].pos, i});
    for (size_t w = 0; w < wires_.size(); ++w) {
        at.insert({wires_[w].points.front(), nPins + w});
        at.insert({wires_[w].points.back(), nPins + w});
    }
    for (auto it = at.begin(); it != at.end();) {
        auto range = at.equal_range(it->first);
        for (auto j = std::next(range.first); j != range.second; ++j) unite(range.first->second, j->second);
        it = range.second;
    }
    std::map<GridPoint, int> degree; // for junction dots
    for (const auto& [pt, node] : at) {
        ++degree[pt];
        for (size_t w = 0; w < wires_.size(); ++w) {
            const auto& pts = wires_[w].points;
            for (size_t k = 0; k + 1 < pts.size(); ++k) {
                if (!onSegment(pt, pts[k], pts[k + 1])) continue;
                const bool isEnd = (k == 0 && pts[k] == pt) || (k + 2 == pts.size() && pts[k + 1] == pt);
                if (isEnd) continue;
                unite(node, nPins + w);
                // Counted once per wire passing through (two branches).
                if (node == at.find(pt)->second) degree[pt] += 2;
                break;
            }
        }
    }

    // Dense group numbers.
    std::map<size_t, int> groupOf;
    auto group = [&](size_t node) {
        const size_t r = root(node);
        auto it = groupOf.find(r);
        if (it != groupOf.end()) return it->second;
        const int g = static_cast<int>(groupOf.size());
        groupOf[r] = g;
        return g;
    };

    Connectivity c;
    std::map<int, int> pinsInGroup;
    for (size_t i = 0; i < nPins; ++i) {
        const int g = group(i);
        c.pinGroup[{pins[i].part, pins[i].pin}] = g;
        c.pointGroup[pins[i].pos] = g;
        ++pinsInGroup[g];
    }
    for (size_t w = 0; w < wires_.size(); ++w) {
        const int g = group(nPins + w);
        c.wireGroup[wires_[w].id] = g;
        const auto& pts = wires_[w].points;
        for (const auto& pt : pts) c.pointGroup.emplace(pt, g);
    }
    for (const auto& [pt, d] : degree)
        if (d >= 3) c.junctions.push_back(pt);

    // A pin is unconnected when nothing else electrical shares its net:
    // no other pin and no label.
    std::set<int> labelled;
    for (const auto& l : labels_)
        if (auto g = groupAt(c, l.pos)) labelled.insert(*g);
    const auto wired = [&](size_t i) {
        const int g = c.pinGroup[{pins[i].part, pins[i].pin}];
        return pinsInGroup[g] >= 2 || labelled.count(g) > 0;
    };
    for (size_t i = 0; i < nPins; ++i) {
        if (wired(i)) continue;
        const Part* owner = part(pins[i].part);
        if (owner && owner->component->pins()[pins[i].pin].optional) continue;
        // Tied inside the part to a pin that is wired: nothing is missing.
        const std::string tied = owner ? owner->component->tiedPins(pins[i].pin) : std::string();
        bool other = false;
        for (size_t j = 0; j < nPins && !tied.empty() && !other; ++j)
            other = pins[j].part == pins[i].part && wired(j) && owner->component->tiedPins(pins[j].pin) == tied;
        if (other) continue;
        c.unconnectedPins.push_back({pins[i].part, pins[i].pin});
    }
    return c;
}

Schematic::Built Schematic::buildCircuit() const {
    Built b;
    b.circuit = std::make_unique<Circuit>();
    for (const auto& p : parts_) {
        Component& comp = b.circuit->adopt(p.component->clone());
        b.partToComponent[p.id] = comp.id();
    }
    const Connectivity c = connectivity();

    // Chain every pin of a group to the group's first pin.
    std::map<int, PinRef> first;
    for (const auto& [key, g] : c.pinGroup) {
        const PinRef pin{b.partToComponent.at(key.first), key.second};
        auto it = first.find(g);
        if (it == first.end()) first[g] = pin;
        else b.circuit->connect(it->second, pin);
    }
    // Labels name their net; a label can also stand alone on a pin.
    std::map<int, std::vector<PinRef>> pinsOf;
    for (const auto& [key, g] : c.pinGroup) pinsOf[g].push_back({b.partToComponent.at(key.first), key.second});
    std::map<int, size_t> used;
    for (const auto& l : labels_) {
        auto g = groupAt(c, l.pos);
        if (!g || !pinsOf.count(*g)) continue;
        const auto& list = pinsOf[*g];
        b.circuit->addNetLabel(list[std::min(used[*g]++, list.size() - 1)], netName(l));
    }
    for (const auto& pr : probes_) {
        if (!onNet(pr.kind)) continue;
        auto g = groupAt(c, pr.pos);
        if (g && first.count(*g)) b.voltageProbePin[pr.id] = first[*g];
    }
    return b;
}

std::optional<int> Schematic::groupAt(const Connectivity& c, GridPoint p) const {
    if (auto g = c.groupAt(p)) return g;
    for (const auto& w : wires_)
        for (size_t k = 0; k + 1 < w.points.size(); ++k)
            if (onSegment(p, w.points[k], w.points[k + 1])) return c.wireGroup.at(w.id);
    return std::nullopt;
}

} // namespace simc

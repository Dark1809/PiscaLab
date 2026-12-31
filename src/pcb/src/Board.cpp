// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/Board.h"

#include "simc/pcb/BoardShape.h"
#include "simc/pcb/CurrentWidth.h"

#include "simc/pcb/CopperFill.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <mutex>
#include <numeric>

namespace simc::pcb {

const Footprint& footprintOf(const BoardPart& p) {
    // The router works in another thread.
    static std::mutex mutex;
    static std::map<std::string, Footprint> cache;
    const std::lock_guard<std::mutex> lock(mutex);
    auto it = cache.find(p.footprint);
    if (it == cache.end()) {
        static const Footprint none;
        auto made = makeFootprint(p.footprint);
        if (!made) return none; // not known yet: it may be registered later
        it = cache.emplace(p.footprint, std::move(*made)).first;
    }
    return it->second;
}

Pt BoardPart::toBoard(Pt q) const {
    if (side == Side::Bottom) q.x = -q.x; // seen through the board
    for (int i = 0; i < (rotation & 3); ++i) q = {-q.y, q.x};
    return q + pos;
}

Shape BoardPart::toBoard(const Shape& s) const {
    Shape out = s;
    out.a = toBoard(s.a);
    out.b = toBoard(s.b);
    if (s.kind == Shape::Kind::Rect) {
        const Pt a = out.a, b = out.b;
        out.a = {std::min(a.x, b.x), std::min(a.y, b.y)};
        out.b = {std::max(a.x, b.x), std::max(a.y, b.y)};
    }
    return out;
}

Box BoardPart::toBoard(const Box& b) const {
    const Shape s = toBoard(Shape{Shape::Kind::Rect, {b.x0, b.y0}, {b.x1, b.y1}, 0});
    return {s.a.x, s.a.y, s.b.x, s.b.y};
}

int Board::newId() {
    int top = 0;
    for (const auto& p : parts) top = std::max(top, p.id);
    for (const auto& t : tracks) top = std::max(top, t.id);
    for (const auto& v : vias) top = std::max(top, v.id);
    for (const auto& t : texts) top = std::max(top, t.id);
    return top + 1;
}

namespace {
template <class V> auto* findId(V& v, int id) {
    const auto it = std::find_if(v.begin(), v.end(), [id](const auto& x) { return x.id == id; });
    return it == v.end() ? nullptr : &*it;
}
template <class V> bool eraseId(V& v, int id) {
    const auto it = std::find_if(v.begin(), v.end(), [id](const auto& x) { return x.id == id; });
    if (it == v.end()) return false;
    v.erase(it);
    return true;
}
} // namespace

BoardPart* Board::part(int id) { return findId(parts, id); }
const BoardPart* Board::part(int id) const { return findId(parts, id); }
Track* Board::track(int id) { return findId(tracks, id); }
Via* Board::via(int id) { return findId(vias, id); }
BoardText* Board::text(int id) { return findId(texts, id); }

BoardPart* Board::partByReference(const std::string& ref) {
    for (auto& p : parts)
        if (p.reference == ref) return &p;
    return nullptr;
}

bool Board::contains(BoardRef r) const {
    Board& self = const_cast<Board&>(*this);
    switch (r.type) {
    case BoardItem::Part: return part(r.id);
    case BoardItem::Track: return self.track(r.id);
    case BoardItem::Via: return self.via(r.id);
    case BoardItem::Text: return self.text(r.id);
    }
    return false;
}

int Board::addTrack(Side side, Pt a, Pt b, Coord width, const std::string& net) {
    if (a == b) return 0;
    const int id = newId();
    tracks.push_back({id, side, a, b, width, net, false});
    return id;
}

int Board::addVia(Pt pos, const std::string& net) {
    const int id = newId();
    vias.push_back({id, pos, rules.viaSize, rules.viaDrill, net, false});
    return id;
}

bool Board::remove(BoardRef r) {
    switch (r.type) {
    case BoardItem::Part: return eraseId(parts, r.id);
    case BoardItem::Track: return eraseId(tracks, r.id);
    case BoardItem::Via: return eraseId(vias, r.id);
    case BoardItem::Text: return eraseId(texts, r.id);
    }
    return false;
}

void Board::clearRouting(bool lockedToo) {
    auto gone = [lockedToo](const auto& x) { return lockedToo || !x.locked; };
    tracks.erase(std::remove_if(tracks.begin(), tracks.end(), gone), tracks.end());
    vias.erase(std::remove_if(vias.begin(), vias.end(), gone), vias.end());
}

int Board::wireCount() const {
    std::vector<Pt> open;
    int count = 0;
    std::vector<const Track*> left;
    for (const Track& t : tracks)
        if (!rules.hasCopper(t.side)) left.push_back(&t);
    while (!left.empty()) {
        ++count;
        open = {left.back()->a, left.back()->b};
        left.pop_back();
        while (!open.empty()) {
            const Pt at = open.back();
            open.pop_back();
            for (std::size_t i = left.size(); i-- > 0;) {
                if (!(left[i]->a == at) && !(left[i]->b == at)) continue;
                open.push_back(left[i]->a == at ? left[i]->b : left[i]->a);
                left.erase(left.begin() + std::ptrdiff_t(i));
            }
        }
    }
    return count;
}

std::string Board::nextReference(const std::string& prefix) const {
    for (int n = 1;; ++n) {
        const std::string ref = prefix + std::to_string(n);
        if (std::none_of(parts.begin(), parts.end(), [&](const BoardPart& p) { return p.reference == ref; })) return ref;
    }
}

void Board::rotatePart(int id, int quarters) {
    place(id, [quarters](BoardPart& p) {
        p.rotation = (p.rotation + quarters + 4) & 3;
        for (int i = 0; p.labelAt && i < ((quarters + 4) & 3); ++i) p.labelAt = Pt{-p.labelAt->y, p.labelAt->x};
    });
}

void Board::flipPart(int id) {
    place(id, [](BoardPart& p) {
        p.side = otherSide(p.side);
        // Turned over its vertical axis, as one does by hand.
        p.rotation = (4 - p.rotation) & 3;
        if (p.labelAt) p.labelAt->x = -p.labelAt->x;
    });
}

std::vector<Pt> Board::padCenters(const BoardPart& p) const {
    std::vector<Pt> out;
    for (const Pad& pad : footprintOf(p).pads) out.push_back(p.toBoard(pad.pos));
    return out;
}

void Board::followPads(const std::vector<Pt>& before, const std::vector<Pt>& after) {
    if (before.size() != after.size()) return; // another footprint: tracks stay
    auto follow = [&](Pt& p) {
        for (std::size_t i = 0; i < before.size(); ++i)
            if (p == before[i]) {
                p = after[i];
                return;
            }
    };
    for (Track& t : tracks) {
        follow(t.a);
        follow(t.b);
    }
    tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [](const Track& t) { return t.a == t.b; }), tracks.end());
}

std::vector<Copper> Board::padCopper(const BoardPart& p) const {
    std::vector<Copper> out;
    const Footprint& f = footprintOf(p);
    for (std::size_t i = 0; i < f.pads.size(); ++i) {
        const Pad& pad = f.pads[i];
        Copper c;
        c.kind = Copper::Kind::Pad;
        c.id = p.id;
        c.pad = int(i);
        c.shape = p.toBoard(pad.shape());
        c.sides = pad.drill ? kBothSides : maskOf(p.side);
        const auto net = p.padNet.find(pad.number);
        if (net != p.padNet.end()) c.net = net->second;
        c.drill = pad.drill;
        c.plated = pad.plated;
        c.at = p.toBoard(pad.pos);
        c.slot = p.toBoard(pad.pos + pad.slot) - c.at;
        out.push_back(std::move(c));
    }
    return out;
}

std::vector<Copper> Board::copper() const {
    std::vector<Copper> out;
    for (const auto& p : parts) {
        auto pads = padCopper(p);
        out.insert(out.end(), std::make_move_iterator(pads.begin()), std::make_move_iterator(pads.end()));
    }
    for (const auto& t : tracks) out.push_back({Copper::Kind::Track, t.id, 0, t.shape(), maskOf(t.side), t.net, 0, true, t.a, {}});
    for (const auto& v : vias) out.push_back({Copper::Kind::Via, v.id, 0, Shape::dot(v.pos, v.size), kBothSides, v.net, v.drill, true, v.pos, {}});
    return out;
}

double Board::currentOf(const std::string& net) const {
    const auto it = currents.find(net);
    if (it == currents.end()) return 0;
    return it->second.typed ? *it->second.typed : it->second.simulated * currentRules.factor;
}

Coord Board::currentWidth(const std::string& net) const {
    const Coord w = widthForCurrent(currentOf(net), currentRules.heating, currentRules.copper);
    const Coord step = w <= 1000 ? 50 : w <= 3000 ? 100 : 250; // up to a round number
    return (w + step - 1) / step * step;
}

std::string Board::netName(const std::string& net) const {
    const auto it = netNames.find(net);
    return it != netNames.end() ? it->second : net == "0" ? "GND" : net;
}

Pt BoardPart::outwards() const { return toBoard(footprintOf(*this).opening) - toBoard(Pt{0, 0}); }

Box Board::partsBounds() const {
    Box all;
    bool first = true;
    auto join = [&](const Box& b) {
        all = first ? b : all.united(b);
        first = false;
    };
    for (const auto& p : parts)
        if (!p.footprint.empty()) join(p.toBoard(footprintOf(p).courtyard));
    for (const auto& t : tracks) join(t.shape().bounds());
    for (const auto& v : vias) join(Shape::dot(v.pos, v.size).bounds());
    return first ? outline : all;
}

void Board::fitOutline(Coord margin) {
    std::optional<Box> all;
    std::vector<Box> rooms;
    auto join = [&](const Box& x) {
        all = all ? all->united(x) : x;
        rooms.push_back(x);
    };
    for (const auto& p : parts) {
        if (p.footprint.empty()) continue;
        const Footprint& f = footprintOf(p);
        Box room = p.toBoard(f.courtyard).grown(margin);
        // The board ends where a jack opens, or the plug would hit it.
        const Box body = p.toBoard(f.body);
        const Pt out = p.outwards();
        if (out.x > 0) room.x1 = body.x1;
        if (out.x < 0) room.x0 = body.x0;
        if (out.y > 0) room.y1 = body.y1;
        if (out.y < 0) room.y0 = body.y0;
        join(room);
    }
    for (const auto& t : tracks) join(t.shape().bounds().grown(margin));
    for (const auto& v : vias) join(Shape::dot(v.pos, v.size).bounds().grown(margin));
    const Box b = all.value_or(outline.grown(margin));
    // Whole millimetres are easier to order and to cut.
    auto down = [](Coord v) { return Coord(std::floor(v / 1000.0)) * 1000; };
    auto up = [](Coord v) { return Coord(std::ceil(v / 1000.0)) * 1000; };
    Box fit{down(b.x0), down(b.y0), up(b.x1), up(b.y1)};
    if (corners.empty()) {
        outline = fit;
        return;
    }
    if (rooms.empty()) return;
    if (formOf(*this) == BoardForm::Round && outline.width() == outline.height()) { // a circle stays one
        const Coord side = std::max(fit.width(), fit.height());
        fit.x1 = fit.x0 + side;
        fit.y1 = fit.y0 + side;
        const Pt off = Pt{b.x0 + b.x1, b.y0 + b.y1} - Pt{fit.x0 + fit.x1, fit.y0 + fit.y1};
        fit = {fit.x0 + down(off.x / 2.0), fit.y0 + down(off.y / 2.0), fit.x1 + down(off.x / 2.0), fit.y1 + down(off.y / 2.0)};
    }
    // Larger and larger until its corners and curves leave everything inside.
    const Board before = *this;
    for (int step = 0; step <= 400; ++step) {
        stretchBoard(*this, fit.grown(step * 500));
        const BoardEdge edge(*this);
        if (std::all_of(rooms.begin(), rooms.end(), [&](const Box& k) { return edge.room(k) >= 0; })) return;
    }
    corners = before.corners;
    outline = before.outline;
}

void Board::refreshNets() {
    // From the pads outwards, through every track and via that touches.
    const auto items = copper();
    std::vector<std::string> net(items.size());
    std::vector<char> known(items.size(), 0);
    std::vector<std::size_t> queue;
    std::set<std::string> alive;
    for (std::size_t i = 0; i < items.size(); ++i)
        if (items[i].kind == Copper::Kind::Pad) {
            alive.insert(items[i].net);
            net[i] = items[i].net;
            known[i] = 1;
            if (!items[i].net.empty()) queue.push_back(i);
        }
    for (std::size_t q = 0; q < queue.size(); ++q) {
        const std::size_t i = queue[q];
        const Box near = items[i].shape.bounds().grown(1);
        for (std::size_t j = 0; j < items.size(); ++j) {
            if (known[j] || !(items[i].sides & items[j].sides) || !near.overlaps(items[j].shape.bounds().grown(1))) continue;
            if (gap(items[i].shape, items[j].shape) > 0) continue;
            known[j] = 1;
            net[j] = net[i];
            queue.push_back(j);
        }
    }
    for (std::size_t i = 0; i < items.size(); ++i) {
        // Loose copper keeps its net while the circuit still has it.
        const std::string value = known[i] ? net[i] : alive.count(items[i].net) ? items[i].net : std::string();
        if (items[i].kind == Copper::Kind::Track) track(items[i].id)->net = value;
        else if (items[i].kind == Copper::Kind::Via) via(items[i].id)->net = value;
    }
}

BoardLinks findLinks(const Board& b, const std::vector<Copper>& items, const std::vector<FillArea>& fill) {
    BoardLinks out;
    std::vector<int> parent(items.size());
    std::iota(parent.begin(), parent.end(), 0);
    std::function<int(int)> root = [&](int i) { return parent[i] == i ? i : parent[i] = root(parent[i]); };
    auto join = [&](int i, int j) { parent[root(i)] = root(j); };

    std::map<std::string, std::vector<int>> byNet;
    for (int i = 0; i < int(items.size()); ++i)
        if (!items[i].net.empty()) byNet[items[i].net].push_back(i);
    std::vector<Box> bounds;
    for (const auto& c : items) bounds.push_back(c.shape.bounds().grown(1));
    for (const auto& [net, list] : byNet)
        for (std::size_t x = 0; x < list.size(); ++x)
            for (std::size_t y = x + 1; y < list.size(); ++y) {
                const int i = list[x], j = list[y];
                const Copper &p = items[i], &q = items[j];
                // Legs with the same number are one piece of metal in the part.
                if (p.kind == Copper::Kind::Pad && q.kind == Copper::Kind::Pad && p.id == q.id) {
                    const auto& pads = footprintOf(*b.part(p.id)).pads;
                    if (pads[p.pad].number == pads[q.pad].number) join(i, j);
                }
                if ((p.sides & q.sides) && bounds[i].overlaps(bounds[j]) && gap(p.shape, q.shape) <= 0) join(i, j);
            }
    for (const auto& area : fill)
        for (const auto& island : area.islands)
            for (std::size_t k = 1; k < island.joined.size(); ++k) join(island.joined[0], island.joined[k]);

    out.group.resize(items.size());
    for (int i = 0; i < int(items.size()); ++i) out.group[i] = root(i);

    for (const auto& [net, list] : byNet) {
        // Only groups with a pad count: a loose bit of track has nowhere to go.
        std::map<int, int> index;
        int pads = 0;
        std::set<std::pair<int, std::string>> legs;
        for (int i : list)
            if (items[i].kind == Copper::Kind::Pad) {
                index.emplace(out.group[i], int(index.size()));
                if (legs.insert({items[i].id, footprintOf(*b.part(items[i].id)).pads[items[i].pad].number}).second) ++pads;
            }
        out.total += std::max(0, pads - 1);
        const int n = int(index.size());
        if (n < 2) continue;
        struct Spot { Pt at; int group; };
        std::vector<Spot> spots;
        for (int i : list) {
            const auto it = index.find(out.group[i]);
            if (it == index.end()) continue;
            spots.push_back({items[i].at, it->second});
            if (items[i].kind == Copper::Kind::Track) spots.push_back({items[i].shape.b, it->second});
        }
        // Prim over the groups, with the closest pair of spots of each two.
        std::vector<double> best(n * n, 1e18);
        std::vector<std::pair<Pt, Pt>> line(n * n);
        for (std::size_t x = 0; x < spots.size(); ++x)
            for (std::size_t y = x + 1; y < spots.size(); ++y) {
                const int g = spots[x].group, h = spots[y].group;
                if (g == h) continue;
                const double d = distance(spots[x].at, spots[y].at);
                if (d >= best[g * n + h]) continue;
                best[g * n + h] = best[h * n + g] = d;
                line[g * n + h] = {spots[x].at, spots[y].at};
                line[h * n + g] = {spots[y].at, spots[x].at};
            }
        std::vector<char> in(n, 0);
        in[0] = 1;
        for (int step = 1; step < n; ++step) {
            int bg = -1, bh = -1;
            for (int g = 0; g < n; ++g)
                for (int h = 0; in[g] && h < n; ++h)
                    if (!in[h] && (bg < 0 || best[g * n + h] < best[bg * n + bh])) bg = g, bh = h;
            in[bh] = 1;
            out.missing.push_back({net, line[bg * n + bh].first, line[bg * n + bh].second});
        }
    }
    return out;
}

} // namespace simc::pcb

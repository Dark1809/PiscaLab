// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/Placement.h"

#include "simc/pcb/AutoRouter.h"
#include "simc/pcb/BoardShape.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <random>

namespace simc::pcb {

namespace {

constexpr Coord kGrid = 1270; // half of the usual pin distance

// Free space between parts: a track fits there.
Coord spacing(const Board& b) { return std::clamp(b.rules.track + 2 * b.rules.clearance, 1000, 2500); }

Coord snap(double v, Coord g = kGrid) { return Coord(std::lround(v / g)) * g; }

Box room(const BoardPart& p, Coord space) { return p.toBoard(footprintOf(p).courtyard).grown(space / 2); }

bool collides(const Board& b, const BoardPart& p) {
    const Coord space = spacing(b);
    const Box me = room(p, space);
    return std::any_of(b.parts.begin(), b.parts.end(), [&](const BoardPart& q) {
        return q.id != p.id && !q.footprint.empty() && me.overlaps(room(q, space));
    });
}

// How much of a box is on a board of any shape, looked up in no time.
class Ground {
public:
    explicit Ground(const Board& b) : o_(b.outline), nx_(o_.width() / kCell + 1), ny_(o_.height() / kCell + 1), sum_(std::size_t(nx_ + 1) * (ny_ + 1), 0) {
        const BoardEdge edge(b);
        for (int y = 0; y < ny_; ++y)
            for (int x = 0; x < nx_; ++x)
                at(x + 1, y + 1) = at(x, y + 1) + at(x + 1, y) - at(x, y) + (edge.contains({o_.x0 + x * kCell + kCell / 2, o_.y0 + y * kCell + kCell / 2}) ? 1 : 0);
    }
    double inside(const Box& k) const {
        const int x0 = cell(k.x0 - o_.x0, nx_), x1 = cell(k.x1 - o_.x0, nx_), y0 = cell(k.y0 - o_.y0, ny_), y1 = cell(k.y1 - o_.y0, ny_);
        if (x1 <= x0 || y1 <= y0) return 0;
        const double share = double(at(x1, y1) - at(x0, y1) - at(x1, y0) + at(x0, y0)) / (double(x1 - x0) * (y1 - y0));
        // The cells do not end where the box does: only the share is theirs.
        const double w = std::min(k.x1, o_.x1) - double(std::max(k.x0, o_.x0)), h = std::min(k.y1, o_.y1) - double(std::max(k.y0, o_.y0));
        return w > 0 && h > 0 ? share * w * h : 0;
    }

private:
    static constexpr Coord kCell = 500;
    int cell(Coord d, int most) const { return std::clamp(int(std::lround(double(d) / kCell)), 0, most); }
    int& at(int x, int y) { return sum_[std::size_t(y) * (nx_ + 1) + x]; }
    int at(int x, int y) const { return sum_[std::size_t(y) * (nx_ + 1) + x]; }
    Box o_;
    int nx_, ny_;
    std::vector<int> sum_;
};

// Closest free place on the board; false when there is none.
bool settleInside(Board& b, BoardPart& p, Pt at, const BoardEdge& edge) {
    const Pt before = p.pos;
    const int most = std::max(b.outline.width(), b.outline.height()) / kGrid + 1;
    for (int ring = 0; ring <= most; ++ring)
        for (int i = -ring; i <= ring; ++i)
            for (Pt d : {Pt{i, -ring}, Pt{i, ring}, Pt{-ring, i}, Pt{ring, i}}) {
                p.pos = {snap(at.x) + d.x * kGrid, snap(at.y) + d.y * kGrid};
                const Box yard = room(p, 0);
                if (b.outline.contains(yard) && edge.room(yard) >= 0 && !collides(b, p)) return true;
            }
    p.pos = before;
    return false;
}

// Closest free place around `at`, in growing squares.
void settle(Board& b, BoardPart& p, Pt at) {
    for (int ring = 0; ring < 400; ++ring)
        for (int i = -ring; i <= ring; ++i)
            for (Pt d : {Pt{i, -ring}, Pt{i, ring}, Pt{-ring, i}, Pt{ring, i}}) {
                p.pos = {snap(at.x) + d.x * kGrid, snap(at.y) + d.y * kGrid};
                if (!collides(b, p)) return;
            }
}

} // namespace

void placeNewParts(Board& b, const std::vector<int>& ids, const std::map<int, Pt>& schematicPos, bool newBoard) {
    std::vector<BoardPart*> list;
    for (int id : ids)
        if (auto* p = b.part(id); p && !p->footprint.empty()) list.push_back(p);
    if (list.empty()) return;
    // Out of the way until their turn comes.
    for (auto* p : list) p->pos = {mm(100000), mm(100000)};
    auto area = [](const BoardPart* p) {
        const Box c = footprintOf(*p).courtyard;
        return double(c.width()) * c.height();
    };
    matchSides(b);
    if (!newBoard) {
        std::vector<int> order = ids;
        double y = b.outline.y0;
        for (auto* p : list) {
            const Box c = footprintOf(*p).courtyard;
            const double x = b.outline.x1 + mm(4) + c.width() / 2.0;
            settle(b, *p, {Coord(x), Coord(y + c.height() / 2.0)});
            // Never on the board: one step right until it is outside.
            while (room(*p, spacing(b)).overlaps(b.outline) || collides(b, *p)) p->pos.x += kGrid;
            y = room(*p, spacing(b)).y1;
        }
        return;
    }
    std::stable_sort(list.begin(), list.end(), [&](auto* p, auto* q) { return area(p) > area(q); });
    for (auto* p : list) {
        const auto h = schematicPos.find(p->id);
        // One step of the drawing takes about a millimetre and a half.
        const Pt at = h == schematicPos.end() ? Pt{0, 0} : Pt{h->second.x * 1500, h->second.y * 1500};
        settle(b, *p, b.corners.empty() ? at : b.outline.center() + at);
    }
    if (!b.corners.empty()) return;
    b.fitOutline();
    // The board starts at the origin, on the grid.
    const Pt shift{-snap(b.outline.x0), -snap(b.outline.y0)};
    for (auto& p : b.parts) p.pos = p.pos + shift;
    b.fitOutline();
}

namespace {

struct Pin {
    int part;
    Pt local;
};

double netSpan(const std::vector<Pin>& pins, const std::vector<BoardPart*>& parts) {
    double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18;
    for (const Pin& p : pins) {
        const Pt q = parts[p.part]->toBoard(p.local);
        x0 = std::min<double>(x0, q.x), x1 = std::max<double>(x1, q.x);
        y0 = std::min<double>(y0, q.y), y1 = std::max<double>(y1, q.y);
    }
    // Long nets have a detour; a little weight on the number of pins.
    return ((x1 - x0) + (y1 - y0)) * (1.0 + 0.05 * double(pins.size() - 2));
}

double shared(const Box& a, const Box& b) {
    const double w = std::min(a.x1, b.x1) - double(std::max(a.x0, b.x0)), h = std::min(a.y1, b.y1) - double(std::max(a.y0, b.y0));
    return w > 0 && h > 0 ? w * h : 0;
}

} // namespace

void matchSides(Board& b) {
    if (b.rules.layers > 1) return;
    for (auto& p : b.parts)
        if (!p.footprint.empty() && footprintOf(p).surfaceMount() && !b.rules.hasCopper(p.side)) b.flipPart(p.id);
}

int buildBoard(Board& b, const std::function<bool(double)>& progress) {
    b.bare = false; // a whole board has an edge: the one its parts need
    constexpr int kTries = 10, kForWires = 1;
    int complete = 0;
    Board best;
    int fewest = -1;
    std::array<int, 3> least{};
    for (int i = 0; i < kTries; ++i) {
        Board attempt = b;
        bool go = true;
        auto tell = [&](double from, double share) {
            return [&, from, share](double f) { return go = !progress || progress((i + from + share * f) / kTries); };
        };
        ArrangeOptions options;
        options.seed = unsigned(i + 1);
        options.space = 1.0 + 0.5 * (i % 5) + 0.25 * (i / 5);
        arrangeParts(attempt, options, tell(0, 0.2));
        if (!go && fewest >= 0) break;
        const auto route = tell(0.2, 0.8);
        const auto report = autoRoute(attempt, {{}, true}, [&](const RouteProgress& p) { return route(p.fraction); });
        // All connected first, then the size asked for, then the fewest wires.
        const std::array<int, 3> score{report.missing, attempt.tooLarge() ? 1 : 0, attempt.wireCount()};
        if (fewest < 0 || score < least) {
            best = std::move(attempt);
            least = score;
            fewest = report.missing;
        }
        // Once everything is connected, one more try to save wires.
        complete += least[0] == 0 && least[1] == 0;
        if (least == std::array<int, 3>{} || complete > kForWires || !go) break;
    }
    b = std::move(best);
    if (progress) progress(1.0);
    return fewest;
}

double wiringLength(const Board& b) {
    double sum = 0;
    for (const auto& m : findLinks(b, b.copper()).missing) sum += distance(m.a, m.b) / 1000.0;
    return sum;
}

namespace {

// Jacks end exactly at the edge, so that the plug goes all the way in.
void toTheEdge(Board& b) {
    const BoardEdge border(b);
    for (BoardPart& p : b.parts) {
        const Pt out = p.outwards(), before = p.pos;
        if (p.locked || p.footprint.empty() || out == Pt{}) continue;
        const auto d = border.ahead(p.toBoard(footprintOf(p).body), out);
        if (!d) continue;
        if (out.x) p.pos.x += out.x > 0 ? *d : -*d;
        if (out.y) p.pos.y += out.y > 0 ? *d : -*d;
        // A small part in the way makes room; if it cannot, the jack goes back.
        std::vector<std::pair<BoardPart*, Pt>> moved;
        bool free = true;
        for (BoardPart& q : b.parts) {
            if (q.id == p.id || q.footprint.empty() || !room(p, spacing(b)).overlaps(room(q, spacing(b)))) continue;
            moved.push_back({&q, q.pos});
            if (q.locked || q.outwards() != Pt{} || !settleInside(b, q, q.pos, border)) {
                free = false;
                break;
            }
        }
        if (free) continue;
        for (const auto& [q, pos] : moved) q->pos = pos;
        p.pos = before;
    }
}

} // namespace

std::vector<CloseTo> steadyingCapacitors(const Board& b) {
    const auto on = [](const BoardPart& p, const std::string& net) {
        return std::any_of(p.padNet.begin(), p.padNet.end(), [&](const auto& n) { return n.second == net; });
    };
    std::vector<CloseTo> out;
    std::map<std::string, std::size_t> given; // shared out among the chips of a net
    for (const auto& c : b.parts) {
        if ((c.kind != "capacitor" && c.kind != "ecap") || c.footprint.empty() || !on(c, "0")) continue;
        std::string net;
        for (const auto& [pad, n] : c.padNet)
            if (!n.empty() && n != "0") net = n;
        if (net.empty()) continue;
        std::vector<int> chips;
        for (const auto& p : b.parts)
            if (p.id != c.id && !p.boardOnly && !p.footprint.empty() && p.kind.rfind("conn-", 0) != 0 && p.padNet.size() >= 3 && on(p, net) && on(p, "0")) chips.push_back(p.id);
        if (!chips.empty()) out.push_back({c.id, chips[given[net]++ % chips.size()], net});
    }
    return out;
}

void arrangeParts(Board& b, const ArrangeOptions& options, const std::function<bool(double)>& progress) {
    if (!options.only.empty()) {
        // The rest is held still meanwhile.
        std::map<int, bool> locked;
        std::set<std::string> nets;
        for (auto& p : b.parts) {
            locked[p.id] = p.locked;
            if (!options.only.count(p.id)) p.locked = true;
            else if (!p.locked)
                for (const auto& [pad, n] : p.padNet) nets.insert(n);
        }
        const auto tracks = b.tracks;
        const auto vias = b.vias;
        ArrangeOptions rest = options;
        rest.only.clear();
        rest.fitBoard = false;
        arrangeParts(b, rest, progress);
        for (auto& p : b.parts) p.locked = locked[p.id];
        // Back come the tracks of the others, but for those now under a pad.
        const auto pads = b.copper();
        const auto free = [&](const Shape& s, unsigned sides, const std::string& net) {
            return !nets.count(net) && std::none_of(pads.begin(), pads.end(), [&](const Copper& c) {
                return ((c.sides & sides) || c.drill) && c.net != net && gap(c.shape, s) < b.rules.clearance;
            });
        };
        for (const auto& t : tracks)
            if (free(t.shape(), maskOf(t.side), t.net)) b.tracks.push_back(t);
        for (const auto& v : vias)
            if (free(Shape::dot(v.pos, v.size), kBothSides, v.net)) b.vias.push_back(v);
        b.refreshNets();
        return;
    }
    if (options.fitBoard && formOf(b) == BoardForm::Rounded) {
        // As a rectangle, which follows the parts; then the corners again.
        const Coord radius = b.corners[0].radius;
        setForm(b, BoardForm::Rectangle);
        arrangeParts(b, options, progress);
        setForm(b, BoardForm::Rounded, radius);
        b.fitOutline(mm(2));
        toTheEdge(b);
        return;
    }
    std::vector<BoardPart*> parts;
    for (auto& p : b.parts)
        if (!p.footprint.empty()) parts.push_back(&p);
    std::vector<int> movable;
    for (int i = 0; i < int(parts.size()); ++i)
        if (!parts[i]->locked) movable.push_back(i);
    if (movable.empty()) return;
    matchSides(b);
    b.clearRouting(true);

    std::map<std::string, std::vector<Pin>> byNet;
    std::vector<std::vector<int>> netsOf(parts.size());
    const Coord space = Coord(spacing(b) * options.space);
    double needed = 0, biggest = 0;
    for (int i = 0; i < int(parts.size()); ++i) {
        const Footprint& f = footprintOf(*parts[i]);
        for (const Pad& pad : f.pads) {
            const auto n = parts[i]->padNet.find(pad.number);
            if (n != parts[i]->padNet.end() && !n->second.empty()) byNet[n->second].push_back({i, pad.pos});
        }
        const Box c = f.courtyard.grown(space / 2);
        needed += double(c.width()) * c.height();
        biggest = std::max<double>({biggest, double(c.width()), double(c.height())});
    }
    std::vector<std::vector<Pin>> nets;
    for (auto& [name, pins] : byNet)
        if (pins.size() > 1) {
            for (const Pin& p : pins)
                if (netsOf[p.part].empty() || netsOf[p.part].back() != int(nets.size())) netsOf[p.part].push_back(int(nets.size()));
            nets.push_back(std::move(pins));
        }

    const bool anyLocked = movable.size() < parts.size();
    // A shape chosen by the user stays as it is, and the parts go inside.
    const bool shaped = !b.corners.empty(), fit = options.fitBoard && !shaped;
    const BoardEdge border(b);
    std::optional<Ground> ground;
    if (shaped) ground.emplace(b);
    Box frame = b.outline;
    if (fit && !anyLocked) {
        // A sheet 4:3 with room for the tracks.
        const double h = std::max(std::sqrt(needed * 1.7 / (4.0 / 3.0)), biggest * 0.8), w = std::max(needed * 1.7 / h, biggest);
        frame = {0, 0, snap(w), snap(h)};
        // Within the size asked for; the other side makes up for it.
        const auto most = [](Coord limit) { return std::max(mm(5), limit - mm(2)); };
        const double area = double(frame.width()) * frame.height();
        if (b.limits.width && frame.x1 > most(b.limits.width)) {
            frame.x1 = most(b.limits.width);
            frame.y1 = Coord(area / frame.x1);
        }
        if (b.limits.height && frame.y1 > most(b.limits.height)) {
            frame.y1 = most(b.limits.height);
            frame.x1 = Coord(area / frame.y1);
            if (b.limits.width) frame.x1 = std::min(frame.x1, most(b.limits.width));
        }
    }

    // What a designer keeps close: (part, pad) of the capacitor, and the pads
    // of its chip.
    struct Close {
        Pin pad;
        std::vector<Pin> chip;
    };
    std::vector<Close> closes;
    std::vector<std::vector<int>> closesOf(parts.size());
    std::vector<char> hot(parts.size(), 0);
    if (b.limits.practice) {
        const auto indexOf = [&](int id) {
            for (int i = 0; i < int(parts.size()); ++i)
                if (parts[i]->id == id) return i;
            return -1;
        };
        const auto padsOn = [&](int i, const std::string& net) {
            std::vector<Pin> out;
            for (const Pad& pad : footprintOf(*parts[i]).pads)
                if (const auto n = parts[i]->padNet.find(pad.number); n != parts[i]->padNet.end() && n->second == net) out.push_back({i, pad.pos});
            return out;
        };
        for (const auto& c : steadyingCapacitors(b)) {
            const int i = indexOf(c.part), j = indexOf(c.chip);
            const auto mine = i < 0 ? std::vector<Pin>{} : padsOn(i, c.net), its = j < 0 ? std::vector<Pin>{} : padsOn(j, c.net);
            if (mine.empty() || its.empty()) continue;
            closesOf[i].push_back(int(closes.size()));
            closesOf[j].push_back(int(closes.size()));
            closes.push_back({mine.front(), its});
        }
        for (int i = 0; i < int(parts.size()); ++i) hot[i] = parts[i]->footprint.rfind("TO-220", 0) == 0;
    }
    const auto away = [&](const Close& c) {
        const Pt at = parts[c.pad.part]->toBoard(c.pad.local);
        double least = 1e18;
        for (const Pin& p : c.chip) least = std::min(least, distance(at, parts[p.part]->toBoard(p.local)));
        return least;
    };

    std::mt19937 rng(options.seed);
    auto random = [&](double from, double to) { return std::uniform_real_distribution<double>(from, to)(rng); };
    auto pick = [&](int n) { return std::uniform_int_distribution<int>(0, n - 1)(rng); };

    std::vector<double> span(nets.size());
    for (std::size_t n = 0; n < nets.size(); ++n) span[n] = netSpan(nets[n], parts);
    double weight = 2e-3; // of the overlaps; grows as the search cools down
    auto trouble = [&](int i) {
        const Box me = room(*parts[i], space);
        double t = 0;
        for (int j = 0; j < int(parts.size()); ++j)
            if (j != i) t += shared(me, room(*parts[j], space));
        const double inside = ground ? ground->inside(me) : shared(me, frame);
        t += 2 * (double(me.width()) * me.height() - inside);
        // Connectors belong at the edge, with the wires coming from outside.
        double edge = 0;
        if (shaped) {
            const bool jack = parts[i]->outwards() != Pt{};
            if (jack || (parts[i]->boardOnly && parts[i]->footprint.rfind("HEADER", 0) == 0) || parts[i]->kind == "conn-header" || parts[i]->kind == "conn-jst") {
                double least = 1e18;
                for (Pt way : jack ? std::vector<Pt>{parts[i]->outwards()} : std::vector<Pt>{{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
                    if (const auto d = border.ahead(jack ? parts[i]->toBoard(footprintOf(*parts[i]).body) : me, way)) least = std::min(least, std::fabs(double(*d)));
                edge = least < 1e17 ? least : frame.width() + frame.height();
            }
        } else if (const Pt out = parts[i]->outwards(); out != Pt{})
            edge = std::max(0, out.x > 0 ? frame.x1 - me.x1 : out.x < 0 ? me.x0 - frame.x0 : out.y > 0 ? frame.y1 - me.y1 : me.y0 - frame.y0);
        else if ((parts[i]->boardOnly && parts[i]->footprint.rfind("HEADER", 0) == 0) || parts[i]->kind == "conn-header" || parts[i]->kind == "conn-jst")
            edge = std::max(0, std::min({me.x0 - frame.x0, frame.x1 - me.x1, me.y0 - frame.y0, frame.y1 - me.y1}));
        if (hot[i] && edge == 0) {
            if (!shaped) edge = std::max(0, std::min({me.x0 - frame.x0, frame.x1 - me.x1, me.y0 - frame.y0, frame.y1 - me.y1}));
            else {
                double least = 1e18;
                for (Pt way : {Pt{1, 0}, Pt{-1, 0}, Pt{0, 1}, Pt{0, -1}})
                    if (const auto d = border.ahead(me, way)) least = std::min(least, std::fabs(double(*d)));
                if (least < 1e17) edge = least;
            }
            edge /= 3; // less than the connectors
        }
        return t * weight + edge * 3;
    };
    auto local = [&](const std::vector<int>& who) {
        double c = 0;
        for (int i : who) c += trouble(i);
        std::set<int> touched;
        for (int i : who) touched.insert(netsOf[i].begin(), netsOf[i].end());
        for (int n : touched) c += netSpan(nets[n], parts);
        touched.clear();
        for (int i : who) touched.insert(closesOf[i].begin(), closesOf[i].end());
        for (int n : touched) c += 2 * away(closes[n]);
        return c;
    };

    if (shaped && options.fitBoard && !anyLocked)
        for (int i : movable) {
            for (int t = 0; t < 50; ++t) {
                parts[i]->pos = {snap(random(frame.x0, frame.x1)), snap(random(frame.y0, frame.y1))};
                if (border.contains(parts[i]->pos)) break;
            }
            parts[i]->labelAt.reset();
        }
    if (fit && !anyLocked)
        for (int i : movable) {
            parts[i]->pos = {snap(random(frame.x0, frame.x1)), snap(random(frame.y0, frame.y1))};
            parts[i]->labelAt.reset();
        }
    const long steps = std::clamp<long>(long(movable.size()) * 6000, 20000, 400000);
    double heat = std::max(frame.width(), frame.height()) * 0.6;
    const double cooling = std::pow(150.0 / heat, 1.0 / double(steps));
    const double heavier = std::pow(100.0, 1.0 / double(steps));
    for (long s = 0; s < steps; ++s, heat *= cooling, weight *= heavier) {
        if (progress && s % 2000 == 0 && !progress(double(s) / double(steps))) break;
        const int i = movable[pick(int(movable.size()))];
        std::vector<int> who{i};
        BoardPart& p = *parts[i];
        const Pt oldPos = p.pos;
        const int oldTurn = p.rotation;
        int other = -1;
        Pt otherPos;
        const double what = random(0, 1);
        if (what < 0.15 && movable.size() > 1) {
            other = movable[pick(int(movable.size()))];
            if (other == i) continue;
            who.push_back(other);
        }
        const double before = local(who);
        if (other >= 0) {
            otherPos = parts[other]->pos;
            std::swap(p.pos, parts[other]->pos);
        } else if (what < 0.4) {
            p.rotation = (p.rotation + 1 + pick(3)) & 3;
        } else {
            const double reach = std::max(heat * 1.5, 3.0 * kGrid);
            p.pos = {snap(p.pos.x + random(-reach, reach)), snap(p.pos.y + random(-reach, reach))};
        }
        const double delta = local(who) - before;
        if (delta <= 0 || random(0, 1) < std::exp(-delta / heat)) continue;
        p.pos = oldPos;
        p.rotation = oldTurn;
        if (other >= 0) parts[other]->pos = otherPos;
    }
    // What still touches goes to the closest free place.
    std::vector<int> order = movable;
    std::stable_sort(order.begin(), order.end(), [&](int x, int y) {
        const Box a = footprintOf(*parts[x]).courtyard, c = footprintOf(*parts[y]).courtyard;
        return double(a.width()) * a.height() > double(c.width()) * c.height();
    });
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        BoardPart& p = *parts[*it];
        const bool stay = shaped || !options.fitBoard; // the board does not follow
        const bool out = stay && p.outwards() == Pt{} && border.room(room(p, 0)) < 0;
        if (!out && !collides(b, p)) continue;
        if (!stay || !settleInside(b, p, p.pos, border)) settle(b, p, p.pos);
    }
    if (fit && !anyLocked) {
        b.fitOutline(mm(2));
        const Pt shift{-snap(b.outline.x0), -snap(b.outline.y0)};
        for (auto& p : b.parts) p.pos = p.pos + shift;
        for (auto& t : b.texts) t.pos = t.pos + shift;
        // Less margin when that is what it takes to be within the limits.
        for (Coord margin : {2000, 1500, 1000, 500}) {
            b.fitOutline(margin);
            if (!b.tooLarge()) break;
        }
    } else if (fit) {
        b.fitOutline(mm(2));
    }
    toTheEdge(b);
    if (progress) progress(1.0);
}

} // namespace simc::pcb

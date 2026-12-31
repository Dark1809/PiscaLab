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

#include "simc/pcb/BoardShape.h"
#include "simc/pcb/CopperFill.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace simc::pcb {

namespace {

// What occupies a cell of the grid: tracks of the widths of the rules, vias,
// and then the widths that the currents ask for.
enum Class { kSignal, kPower, kFine, kVia, kUsual };
constexpr int kMostClasses = kUsual + 8;

constexpr int kFree = -1, kBlocked = -2;

struct Step { // a cell of a path, on one side of the board
    int cell;
    bool narrow; // squeezed beside a small pad
};
using Path = std::vector<Step>;

struct Anchor { // where a path may start or end
    int cell;
    Pt at;
};

struct Net {
    std::string name;
    int cls = kSignal;
    int neck = kFine; // beside a small pad
    std::vector<std::vector<Anchor>> groups; // copper already joined
    std::vector<Box> smallPads[2];           // where the track may get narrower
    double span = 0;

    std::vector<Path> paths;
    std::vector<int> stamped[kMostClasses];
    int missing = 0;
};

class Router {
public:
    Router(Board& b, const RouteOptions& o, const std::function<bool(const RouteProgress&)>& progress)
        : b_(b), options_(o), progress_(progress) {}

    RouteReport run() {
        RouteReport report;
        const std::size_t oldVias = b_.vias.size();
        const int before = pending();
        // The filled nets come last: most of their pads touch the fill, and
        // the tracks of the others decide where it reaches.
        for (int pass = 0; pass < 4 && !stopped_; ++pass) {
            if (pass > 0 && pending() == 0) break;
            const bool filledToo = pass > 0 || (b_.fill[0].empty() && b_.fill[1].empty());
            pass_ = pass;
            base_ = pass * 0.25;
            share_ = pass == 0 ? 0.85 : 0.05;
            if (pass > 0) base_ = 0.85 + (pass - 1) * 0.05;
            if (!prepare(filledToo)) {
                if (filledToo) break;
                continue;
            }
            const int made = negotiate();
            emitTracks();
            if (made == 0 && filledToo) break;
        }
        report.missing = pending();
        report.made = std::max(0, before - report.missing);
        report.vias = int(b_.vias.size() - oldVias);
        report.lengthMm = length_ / 1000.0;
        report.stopped = stopped_;
        return report;
    }

private:
    bool wanted(const std::string& net) const { return options_.nets.empty() || options_.nets.count(net); }

    int pending() const {
        const auto copper = b_.copper();
        const auto links = findLinks(b_, copper, computeFill(b_, copper));
        return int(std::count_if(links.missing.begin(), links.missing.end(), [this](const Missing& m) { return wanted(m.net); }));
    }

    Pt point(int cell) const {
        const int c = cell % plane_;
        return {origin_.x + (c % nx_) * pitch_, origin_.y + (c / nx_) * pitch_};
    }
    int side(int cell) const { return cell / plane_; }
    int cellAt(Pt p, int layer) const {
        const int x = std::clamp(int(std::lround(double(p.x - origin_.x) / pitch_)), 0, nx_ - 1);
        const int y = std::clamp(int(std::lround(double(p.y - origin_.y) / pitch_)), 0, ny_ - 1);
        return layer * plane_ + y * nx_ + x;
    }
    // Distance to keep between middle lines, with what a track loses
    // between two points of the grid.
    double reach(double r) const { return pitch_ <= 130 ? r : std::hypot(r, pitch_ / 2.0); }

    // Calls f(cell) for each cell of a side closer to the shape than d.
    // Both sides of a board that is not a rectangle: only what is at least
    // `room` from the edge is free.
    void blockOutside(int c, double room) {
        // A step across an inside corner passes closer than its two ends.
        const auto pieces = boardInset(b_, room + pitch_ * 0.3);
        std::vector<double> cuts;
        for (int y = 0; y < ny_; ++y) {
            const double at = origin_.y + double(y) * pitch_ + 0.5;
            cuts.clear();
            for (const auto& line : pieces)
                for (std::size_t i = 0, j = line.size() - 1; i < line.size(); j = i++)
                    if ((line[i].y > at) != (line[j].y > at))
                        cuts.push_back(line[i].x + (double(line[j].x) - line[i].x) * (at - line[i].y) / (double(line[j].y) - line[i].y));
            std::sort(cuts.begin(), cuts.end());
            std::size_t next = 0;
            for (int x = 0; x < nx_; ++x) {
                while (next < cuts.size() && cuts[next] < origin_.x + double(x) * pitch_) ++next;
                if (next % 2) continue; // an odd number behind: inside
                owner_[c][y * nx_ + x] = owner_[c][plane_ + y * nx_ + x] = kBlocked;
            }
        }
    }
    template <class F> void near(const Shape& s, int layer, double d, F f) const {
        const Box box = s.bounds().grown(Coord(d) + 1);
        const int x0 = std::max(0, int(std::floor(double(box.x0 - origin_.x) / pitch_)));
        const int y0 = std::max(0, int(std::floor(double(box.y0 - origin_.y) / pitch_)));
        const int x1 = std::min(nx_ - 1, int(std::ceil(double(box.x1 - origin_.x) / pitch_)));
        const int y1 = std::min(ny_ - 1, int(std::ceil(double(box.y1 - origin_.y) / pitch_)));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const Pt p{origin_.x + x * pitch_, origin_.y + y * pitch_};
                if (gap(s, p) < d - 0.5) f(layer * plane_ + y * nx_ + x);
            }
    }

    // Class of the tracks of a width; past the last one, the closest wider
    // (or else the widest).
    int classOf(Coord width) {
        for (int c = kUsual; c < classes_; ++c)
            if (Coord(2 * half_[c]) == width) return c;
        if (classes_ < kMostClasses) {
            half_[classes_] = width / 2.0;
            return classes_++;
        }
        int best = -1;
        for (int c = kUsual; c < classes_; ++c) {
            const bool fits = 2 * half_[c] >= width;
            if (best < 0 || (fits ? 2 * half_[best] < width || half_[c] < half_[best] : 2 * half_[best] < width && half_[c] > half_[best])) best = c;
        }
        return best;
    }

    // Builds the grid with what cannot move, and the nets to route. False
    // when there is nothing to do.
    bool prepare(bool filledToo) {
        const auto copper = b_.copper();
        const auto links = findLinks(b_, copper, computeFill(b_, copper));
        nets_.clear();
        std::map<std::string, int> index;
        for (const auto& m : links.missing) {
            if (!wanted(m.net) || index.count(m.net)) continue;
            if (!filledToo && (b_.fill[0] == m.net || b_.fill[1] == m.net)) continue;
            index[m.net] = int(nets_.size());
            Net n;
            n.name = m.net;
            n.cls = b_.powerNets.count(m.net) ? kPower : kSignal;
            nets_.push_back(std::move(n));
        }
        if (nets_.empty()) return false;

        const Rules& r = b_.rules;
        half_[kSignal] = r.track / 2.0;
        half_[kPower] = r.power / 2.0;
        half_[kFine] = std::min(r.track, std::max(150, r.preset == Rules::Preset::HomeMade ? 500 : 200)) / 2.0;
        half_[kVia] = r.viaSize / 2.0;
        classes_ = kUsual;
        for (Net& n : nets_) {
            const Coord wanted = b_.currentWidth(n.name);
            if (wanted <= 2 * half_[n.cls]) continue;
            n.cls = classOf(wanted);
            // A track as wide as the pad keeps away from what the pad keeps
            // away from. If even so there is no room, the next pass goes
            // finer.
            if (pass_ > 0) continue;
            Coord pad = wanted;
            for (const auto& c : copper)
                if (c.kind == Copper::Kind::Pad && c.net == n.name) {
                    const Box box = c.shape.bounds();
                    pad = std::min({pad, box.width(), box.height()});
                }
            pad = pad / 100 * 100;
            if (pad > 2 * half_[kFine] && pad < wanted) n.neck = classOf(pad);
        }

        // Pins closer than 0.9 mm need a finer grid.
        bool fine = false;
        std::map<int, int> phaseX, phaseY;
        for (const auto& p : b_.parts) {
            const auto pads = b_.padCopper(p);
            for (std::size_t i = 0; i < pads.size(); ++i) {
                if (i && distance(pads[i].at, pads[i - 1].at) < 900 && footprintOf(p).pads[i].number != footprintOf(p).pads[i - 1].number)
                    fine = true;
                const Coord g = 254;
                ++phaseX[((pads[i].at.x % g) + g) % g];
                ++phaseY[((pads[i].at.y % g) + g) % g];
            }
        }
        const Box o = b_.outline;
        pitch_ = fine ? 100 : 254;
        while (double(o.width()) / pitch_ * o.height() / pitch_ > 1.6e6) pitch_ = pitch_ * 5 / 4;
        auto most = [](const std::map<int, int>& m) {
            int best = 0, count = 0;
            for (auto [v, n] : m)
                if (n > count) best = v, count = n;
            return best;
        };
        // Most pads fall on the grid, so most tracks end straight on them.
        auto start = [this](Coord from, int phase) {
            const Coord s = from + (((phase - from) % pitch_) + pitch_) % pitch_;
            return s;
        };
        origin_ = {start(o.x0, most(phaseX)), start(o.y0, most(phaseY))};
        nx_ = std::max(1, (o.x1 - origin_.x) / pitch_ + 1);
        ny_ = std::max(1, (o.y1 - origin_.y) / pitch_ + 1);
        plane_ = nx_ * ny_;
        const std::size_t cells = std::size_t(plane_) * 2;
        for (int c = 0; c < classes_; ++c) {
            owner_[c].assign(cells, kFree);
            count_[c].assign(cells, 0);
            mark_[c].assign(cells, 0);
        }
        history_.assign(cells, 0.f);
        cost_.assign(cells, 0.f);
        from_.assign(cells, -1);
        seen_.assign(cells, 0);
        goal_.assign(cells, 0);
        ownPad_.assign(cells, 0);
        neck_.assign(cells, 0);
        search_ = markId_ = netRun_ = 0;

        const double clearance = r.clearance;
        for (int c = 0; c < classes_; ++c) {
            const double e = r.edge + half_[c];
            if (!b_.corners.empty()) {
                blockOutside(c, e);
                continue;
            }
            for (int y = 0; y < ny_; ++y)
                for (int x = 0; x < nx_; ++x) {
                    const Pt p{origin_.x + x * pitch_, origin_.y + y * pitch_};
                    if (p.x - o.x0 >= e && o.x1 - p.x >= e && p.y - o.y0 >= e && o.y1 - p.y >= e) continue;
                    owner_[c][y * nx_ + x] = owner_[c][plane_ + y * nx_ + x] = kBlocked;
                }
        }
        auto take = [this](int c, int cell, int who) {
            int& w = owner_[c][cell];
            w = w == kFree || w == who ? who : kBlocked;
        };
        for (const auto& item : copper) {
            const auto it = index.find(item.net);
            const int who = it == index.end() || !item.plated ? kBlocked : it->second;
            for (int layer = 0; layer < 2; ++layer) {
                if (!(item.sides & (1u << layer))) continue;
                for (int c = 0; c < classes_; ++c)
                    near(item.shape, layer, reach(half_[c] + clearance), [&](int cell) { take(c, cell, who); });
            }
            // No via on a pad, not even of its own net: solder would run in.
            if (item.kind == Copper::Kind::Pad)
                for (int layer = 0; layer < 2; ++layer)
                    if (item.sides & (1u << layer))
                        near(item.shape, layer, half_[kVia] + 50, [&](int cell) { owner_[kVia][cell] = kBlocked; });
        }
        for (const auto& p : b_.parts)
            if (const auto& f = footprintOf(p); f.hasAntenna()) {
                const Box k = p.toBoard(f.antenna);
                const Shape s{Shape::Kind::Rect, {k.x0, k.y0}, {k.x1, k.y1}, 0};
                for (int c = 0; c < classes_; ++c)
                    for (int layer = 0; layer < 2; ++layer) near(s, layer, half_[c], [&](int cell) { owner_[c][cell] = kBlocked; });
            }

        // Copper of each net, by what is already joined.
        for (std::size_t n = 0; n < nets_.size(); ++n) {
            Net& net = nets_[n];
            std::map<int, std::vector<Anchor>> groups;
            std::set<int> withPad;
            Box around{};
            bool first = true;
            for (std::size_t i = 0; i < copper.size(); ++i) {
                const Copper& c = copper[i];
                if (c.net != net.name || !c.plated) continue;
                auto& g = groups[links.group[i]];
                if (c.kind == Copper::Kind::Pad) {
                    withPad.insert(links.group[i]);
                    const Box pb = c.shape.bounds();
                    around = first ? pb : around.united(pb);
                    first = false;
                    if (std::min(pb.width(), pb.height()) < 2 * half_[net.cls])
                        for (int layer = 0; layer < 2; ++layer)
                            if (c.sides & (1u << layer)) net.smallPads[layer].push_back(pb);
                }
                for (int layer = 0; layer < 2; ++layer) {
                    if (!(c.sides & (1u << layer)) || !routable(layer)) continue;
                    if (c.kind != Copper::Kind::Track) {
                        g.push_back({cellAt(c.at, layer), c.at});
                        continue;
                    }
                    const double len = distance(c.shape.a, c.shape.b);
                    const int steps = std::max(1, int(len / (4 * pitch_)));
                    for (int s = 0; s <= steps; ++s) {
                        const Pt p{Coord(c.shape.a.x + (double(c.shape.b.x) - c.shape.a.x) * s / steps),
                                   Coord(c.shape.a.y + (double(c.shape.b.y) - c.shape.a.y) * s / steps)};
                        g.push_back({cellAt(p, layer), p});
                    }
                }
            }
            for (auto& [id, g] : groups)
                if (withPad.count(id)) net.groups.push_back(std::move(g));
            net.span = double(around.width()) + around.height();
        }
        return true;
    }

    // Sides where a leg can be soldered to a track.
    bool routable(int layer) const { return b_.rules.hasCopper(Side(layer)); }
    bool twoSides() const { return b_.rules.layers > 1 || b_.rules.jumpers; }

    bool open(int c, int cell, int net) const { return owner_[c][cell] == kFree || owner_[c][cell] == net; }

    // Puts the room a net takes on the grid (sign +1), or takes it off (-1).
    void stamp(Net& net, int sign) {
        if (sign < 0) {
            for (int c = 0; c < classes_; ++c) {
                for (int cell : net.stamped[c]) --count_[c][cell];
                net.stamped[c].clear();
            }
            return;
        }
        ++markId_;
        auto disc = [&](int cell, double r) {
            const Shape dot = Shape::dot(point(cell), 0);
            for (int c = 0; c < classes_; ++c)
                near(dot, side(cell), reach(r + b_.rules.clearance + half_[c]), [&](int q) {
                    if (mark_[c][q] == markId_) return;
                    mark_[c][q] = markId_;
                    ++count_[c][q];
                    net.stamped[c].push_back(q);
                });
        };
        for (const Path& p : net.paths)
            for (std::size_t i = 0; i < p.size(); ++i) {
                const bool via = (i && side(p[i - 1].cell) != side(p[i].cell)) || (i + 1 < p.size() && side(p[i + 1].cell) != side(p[i].cell));
                disc(p[i].cell, via ? half_[kVia] : half_[p[i].narrow ? net.neck : net.cls]);
            }
    }

    // Shortest way from any of `sources` to a cell of `targets`.
    bool search(int n, const std::vector<int>& sources, const std::vector<int>& targets, Path& path, bool hard) {
        const Net& net = nets_[n];
        ++search_;
        int tx0 = nx_, ty0 = ny_, tx1 = 0, ty1 = 0;
        for (int t : targets) {
            goal_[t] = search_;
            const int c = t % plane_;
            tx0 = std::min(tx0, c % nx_), tx1 = std::max(tx1, c % nx_);
            ty0 = std::min(ty0, c / nx_), ty1 = std::max(ty1, c / nx_);
        }
        auto guess = [&](int cell) {
            const int c = cell % plane_, x = c % nx_, y = c / nx_;
            const float dx = float(std::max({tx0 - x, x - tx1, 0})), dy = float(std::max({ty0 - y, y - ty1, 0}));
            return std::max(dx, dy) + 0.4142f * std::min(dx, dy);
        };
        using Entry = std::pair<float, int>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> queue;
        for (int s : sources) {
            seen_[s] = search_;
            cost_[s] = 0;
            from_[s] = -1;
            queue.push({guess(s), s});
        }
        const float viaCost = float((b_.rules.layers > 1 ? 3500.0 : 15000.0) / pitch_);
        static const int dx[8] = {1, 1, 0, -1, -1, -1, 0, 1}, dy[8] = {0, 1, 1, 1, 0, -1, -1, -1};
        while (!queue.empty()) {
            const auto [f, cell] = queue.top();
            queue.pop();
            if (f > cost_[cell] + guess(cell) + 1e-3f) continue;
            if (goal_[cell] == search_) {
                path.clear();
                for (int c = cell; c >= 0; c = from_[c]) path.push_back({c, !wide(n, c, hard)});
                std::reverse(path.begin(), path.end());
                return true;
            }
            const int layer = side(cell), c = cell % plane_, x = c % nx_, y = c / nx_;
            int came = -1;
            if (from_[cell] >= 0 && side(from_[cell]) == layer) {
                const int q = from_[cell] % plane_;
                for (int d = 0; d < 8; ++d)
                    if (q + dy[d] * nx_ + dx[d] == c) came = d;
            }
            auto relax = [&](int next, float cost) {
                const float total = cost_[cell] + cost;
                if (seen_[next] == search_ && cost_[next] <= total) return;
                seen_[next] = search_;
                cost_[next] = total;
                from_[next] = cell;
                queue.push({total + guess(next), next});
            };
            for (int d = 0; d < 8; ++d) {
                const int qx = x + dx[d], qy = y + dy[d];
                if (qx < 0 || qy < 0 || qx >= nx_ || qy >= ny_) continue;
                const int next = layer * plane_ + qy * nx_ + qx;
                const float price = enter(n, next, hard);
                if (price < 0) continue;
                float len = d % 2 ? 1.4142f : 1.f;
                // On two sides, most tracks run across on one and up and
                // down on the other, so they get past each other.
                if (!routable(layer)) len *= 2.f; // wires are the last way out
                if (b_.rules.layers > 1 && (d == 0 || d == 4) != (layer == 0) && d % 2 == 0) len *= 1.15f;
                if (!b_.fill[layer].empty() && b_.fill[layer] != net.name) len *= 1.4f; // keeps the fill whole
                // Corners cost a little, and sharp ones a lot.
                float turn = 0;
                if (came >= 0 && came != d) {
                    const int by = std::min((came - d + 8) % 8, (d - came + 8) % 8);
                    turn = by == 1 ? 0.6f : by == 2 ? 3.f : 12.f;
                }
                relax(next, len * price + turn);
            }
            if (twoSides()) {
                const int next = (1 - layer) * plane_ + c;
                const int here = layer * plane_ + c;
                if (open(kVia, here, n) && open(kVia, next, n)) {
                    const int busy = count_[kVia][here] + count_[kVia][next];
                    if (!hard || busy == 0)
                        if (const float price = enter(n, next, hard); price >= 0)
                            relax(next, viaCost * (1 + float(present_) * float(busy)) * (1 + history_[here] + history_[next]) + price);
                }
            }
        }
        return false;
    }

    bool wide(int n, int cell, bool hard) const {
        const int c = nets_[n].cls;
        return neck_[cell] != netRun_ || (open(c, cell, n) && (!hard || count_[c][cell] == 0));
    }

    // Price of a step into a cell, or -1 when it is not allowed.
    float enter(int n, int cell, bool hard) const {
        const int c = wide(n, cell, hard) ? nets_[n].cls : nets_[n].neck;
        const int busy = count_[c][cell];
        if (ownPad_[cell] != netRun_ && (!open(c, cell, n) || (hard && busy > 0))) return -1;
        return (1 + history_[cell]) * (1 + float(present_) * float(busy));
    }

    void route(int n, bool hard) {
        Net& net = nets_[n];
        net.paths.clear();
        net.missing = 0;
        ++netRun_;
        for (int layer = 0; layer < 2; ++layer)
            for (const Box& p : net.smallPads[layer]) {
                const Shape s{Shape::Kind::Rect, {p.x0, p.y0}, {p.x1, p.y1}, 0};
                near(s, layer, 1500, [&](int cell) { neck_[cell] = netRun_; });
                near(s, layer, 1, [&](int cell) { ownPad_[cell] = netRun_; });
            }
        for (const auto& g : net.groups)
            for (const Anchor& a : g) ownPad_[a.cell] = netRun_;

        std::vector<int> left(net.groups.size() - 1);
        for (std::size_t i = 0; i < left.size(); ++i) left[i] = int(i + 1);
        std::vector<int> tree;
        for (const Anchor& a : net.groups[0]) tree.push_back(a.cell);
        while (!left.empty()) {
            std::vector<int> targets;
            for (int g : left)
                for (const Anchor& a : net.groups[g]) targets.push_back(a.cell);
            Path path;
            if (tree.empty() || targets.empty() || !search(n, tree, targets, path, hard)) {
                // Walled in: go on from another group.
                ++net.missing;
                tree.clear();
                for (const Anchor& a : net.groups[left.front()]) tree.push_back(a.cell);
                left.erase(left.begin());
                continue;
            }
            const int end = path.back().cell;
            for (auto it = left.begin(); it != left.end(); ++it) {
                const auto& g = net.groups[*it];
                if (std::none_of(g.begin(), g.end(), [end](const Anchor& a) { return a.cell == end; })) continue;
                for (const Anchor& a : g) tree.push_back(a.cell);
                left.erase(it);
                break;
            }
            for (const Step& s : path) tree.push_back(s.cell);
            if (path.size() > 1) net.paths.push_back(std::move(path));
        }
    }

    // Cells where the net crosses another.
    int conflicts(int n, bool remember) {
        Net& net = nets_[n];
        int found = 0;
        for (const Path& p : net.paths)
            for (std::size_t i = 0; i < p.size(); ++i) {
                const bool via = i && side(p[i - 1].cell) != side(p[i].cell);
                const int c = p[i].narrow ? net.neck : net.cls;
                bool bad = count_[c][p[i].cell] > 1;
                if (via) bad |= count_[kVia][p[i].cell] > 1 || count_[kVia][p[i - 1].cell] > 1;
                if (!bad) continue;
                ++found;
                if (remember) history_[p[i].cell] += 0.6f;
            }
        return found;
    }

    bool tell(double part, int round, int left) {
        if (progress_ && !progress_({std::min(1.0, base_ + share_ * part), round, left})) stopped_ = true;
        return !stopped_;
    }

    // Returns how many connections were made.
    int negotiate() {
        std::vector<int> order(nets_.size());
        int wantedLinks = 0;
        for (std::size_t i = 0; i < order.size(); ++i) {
            order[i] = int(i);
            wantedLinks += int(nets_[i].groups.size()) - 1;
        }
        std::stable_sort(order.begin(), order.end(), [this](int x, int y) { return nets_[x].span < nets_[y].span; });
        constexpr int kRounds = 60;
        present_ = 0.6;
        std::vector<char> again(nets_.size(), 1);
        int fewest = std::numeric_limits<int>::max(), stuck = 0;
        for (int round = 0; round < kRounds; ++round) {
            int done = 0, left = 0;
            for (int n : order) {
                if (!again[n]) continue;
                stamp(nets_[n], -1);
                route(n, false);
                stamp(nets_[n], +1);
                ++done;
                const double within = round == 0 ? 0.3 * done / double(order.size()) : 0.3 + 0.7 * round / kRounds;
                if (!tell(within, round + 1, std::max(1, int(order.size()) - (round == 0 ? done : 0)))) break;
            }
            if (stopped_) break;
            for (int n : order) {
                again[n] = conflicts(n, true) > 0;
                left += again[n];
            }
            if (left == 0) break;
            stuck = left < fewest ? 0 : stuck + 1;
            fewest = std::min(fewest, left);
            if (stuck > 18) break; // there is no room for all of them
            present_ = std::min(present_ * 1.5, 1e5);
        }
        // Whatever still crosses (or was stopped half way) leaves, the worst
        // first, and gets one more try around the others.
        std::vector<int> removed;
        for (;;) {
            int worst = -1, most = 0;
            for (int n : order)
                if (const int c = conflicts(n, false); c > most) worst = n, most = c;
            if (worst < 0) break;
            stamp(nets_[worst], -1);
            nets_[worst].paths.clear();
            nets_[worst].missing = int(nets_[worst].groups.size()) - 1;
            removed.push_back(worst);
        }
        if (!stopped_)
            for (int n : removed) {
                std::fill(history_.begin(), history_.end(), 0.f);
                route(n, true);
                stamp(nets_[n], +1);
                if (!tell(1, kRounds, int(removed.size()))) break;
            }
        int missing = 0;
        for (const Net& n : nets_) missing += n.missing;
        return wantedLinks - missing;
    }

    void emitTracks() {
        int id = b_.newId();
        for (const Net& net : nets_) {
            std::map<int, Pt> exact;
            for (const auto& g : net.groups)
                for (const Anchor& a : g) exact.emplace(a.cell, a.at);
            std::set<int> viasMade;
            auto track = [&](int layer, Pt a, Pt b, Coord width) {
                if (a == b) return;
                length_ += distance(a, b);
                b_.tracks.push_back({id++, Side(layer), a, b, width, net.name, false});
            };
            const Coord normal = Coord(2 * half_[net.cls]), narrow = Coord(2 * half_[net.neck]);
            for (const Path& p : net.paths) {
                // From the middle of the pad to the grid.
                for (const Step& end : {p.front(), p.back()})
                    if (const auto it = exact.find(end.cell); it != exact.end())
                        track(side(end.cell), it->second, point(end.cell), end.narrow ? narrow : normal);
                std::size_t from = 0;
                for (std::size_t i = 1; i < p.size(); ++i) {
                    const int layer = side(p[i].cell);
                    if (layer != side(p[i - 1].cell)) {
                        track(side(p[from].cell), point(p[from].cell), point(p[i - 1].cell), p[i - 1].narrow ? narrow : normal);
                        // On a pad with a hole the sides are already joined.
                        if (viasMade.insert(p[i].cell % plane_).second)
                            b_.vias.push_back({id++, point(p[i].cell), b_.rules.viaSize, b_.rules.viaDrill, net.name, false});
                        from = i;
                        continue;
                    }
                    const Pt a = point(p[i - 1].cell), b = point(p[i].cell);
                    const bool last = i + 1 == p.size() || side(p[i + 1].cell) != layer;
                    const bool straight = !last && point(p[i + 1].cell) - b == b - a;
                    const bool sameWidth = !last && p[i + 1].narrow == p[i].narrow;
                    if (straight && sameWidth) continue;
                    track(layer, point(p[from].cell), b, p[i].narrow ? narrow : normal);
                    from = i;
                }
            }
        }
    }

    Board& b_;
    const RouteOptions& options_;
    const std::function<bool(const RouteProgress&)>& progress_;
    std::vector<Net> nets_;
    double half_[kMostClasses]{};
    int classes_ = kUsual;
    int pass_ = 0;
    Coord pitch_ = 254;
    Pt origin_;
    int nx_ = 0, ny_ = 0, plane_ = 0;
    std::vector<int> owner_[kMostClasses];           // net that may use the cell, kFree or kBlocked
    std::vector<unsigned short> count_[kMostClasses]; // nets routed now whose room covers the cell
    std::vector<int> mark_[kMostClasses];
    std::vector<float> history_, cost_;
    std::vector<int> from_, seen_, goal_, ownPad_, neck_;
    int search_ = 0, markId_ = 0, netRun_ = 0;
    double present_ = 0.6;
    double length_ = 0;
    double base_ = 0, share_ = 1;
    bool stopped_ = false;
};

} // namespace

RouteReport autoRoute(Board& b, const RouteOptions& options, const std::function<bool(const RouteProgress&)>& progress) {
    if (options.restart) {
        auto gone = [&](const auto& x) { return !x.locked && (options.nets.empty() || options.nets.count(x.net)); };
        b.tracks.erase(std::remove_if(b.tracks.begin(), b.tracks.end(), gone), b.tracks.end());
        b.vias.erase(std::remove_if(b.vias.begin(), b.vias.end(), gone), b.vias.end());
    }
    if (b.rules.layers > 1 || !b.rules.jumpers) return Router(b, options, progress).run();

    // One side: every wire over it is one more thing to solder. A second way
    // of doing it: everything that fits without wires, then the rest.
    const auto half = [&](double from) {
        return std::function<bool(const RouteProgress&)>([&progress, from](RouteProgress p) {
            p.fraction = from + p.fraction / 2;
            return !progress || progress(p);
        });
    };
    const Board clean = b;
    const RouteReport direct = Router(b, options, half(0)).run();
    if (direct.stopped || direct.missing || b.wireCount() <= clean.wireCount()) return direct;
    Board other = clean;
    other.rules.jumpers = false;
    RouteReport report = Router(other, options, half(0.5)).run();
    other.rules.jumpers = true;
    if (report.stopped) return direct;
    if (report.missing) {
        const RouteReport rest = Router(other, options, half(0.75)).run();
        report.made += rest.made;
        report.vias += rest.vias;
        report.lengthMm += rest.lengthMm;
        report.missing = rest.missing;
        if (rest.stopped) return direct;
    }
    if (std::pair(report.missing, other.wireCount()) >= std::pair(direct.missing, b.wireCount())) return direct;
    b = std::move(other);
    return report;
}

} // namespace simc::pcb

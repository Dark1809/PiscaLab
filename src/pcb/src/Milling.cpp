// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/Milling.h"

#include "simc/pcb/BoardShape.h"
#include "simc/pcb/CopperFill.h"

#include <polyclipping/clipper.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace simc::pcb {

namespace cl = ClipperLib;

namespace {

using Point = MachinePoint;
using Line = std::vector<Point>;

double apart(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }

cl::Path toPath(const std::vector<Pt>& pts, bool hole = false) {
    cl::Path p;
    for (Pt q : pts) p.push_back({q.x, q.y});
    if (cl::Orientation(p) == hole) cl::ReversePath(p);
    return p;
}

cl::Paths united(const cl::Paths& paths) {
    cl::Clipper c;
    c.AddPaths(paths, cl::ptSubject, true);
    cl::Paths out;
    c.Execute(cl::ctUnion, out, cl::pftNonZero, cl::pftNonZero);
    return out;
}

cl::Paths grown(const cl::Paths& paths, double d) {
    cl::ClipperOffset o(2.0, 5.0);
    o.AddPaths(paths, cl::jtRound, cl::etClosedPolygon);
    cl::Paths out;
    o.Execute(out, d);
    return out;
}

bool boxesTouch(const cl::IntRect& a, const cl::IntRect& b) { return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom; }

// Writes the moves of one tool.
class Tool {
public:
    Tool(MillJob& job, const MillSettings& s) : job_(job), s_(s) {}

    // Goes there by the air and down to z.
    void enter(Point p, double z, double feed) {
        if (job_.moves.empty() || job_.moves.back().z < s_.travel) lift();
        job_.moves.push_back({p.x, p.y, s_.travel, 0});
        job_.moves.push_back({p.x, p.y, z, feed});
    }
    void go(Point p, double z, double feed) { job_.moves.push_back({p.x, p.y, z, feed}); }
    void lift() {
        const MillMove at = job_.moves.empty() ? MillMove{} : job_.moves.back();
        job_.moves.push_back({at.x, at.y, s_.travel, 0});
    }

    // Around a closed line, once.
    void ring(const Line& line, double z, double feed) {
        enter(line.front(), z, s_.plungeFeed);
        for (std::size_t i = 1; i <= line.size(); ++i) go(line[i % line.size()], z, feed);
        lift();
    }

    // Down in small steps, out of the hole each time to bring the dust up.
    void drill(Point p, double deep) {
        const double bite = std::max(0.5, s_.thickness / 2);
        double z = 0;
        enter(p, std::min(0.3, s_.travel), 0);
        while (z > -deep + 1e-6) {
            z = std::max(-deep, z - bite);
            go(p, z, s_.drillFeed);
            go(p, std::min(0.3, s_.travel), 0);
        }
        lift();
        ++job_.holes;
    }

    // Around and around, deeper each time, down to `deep`; the bridges are
    // left standing from `tabZ` down.
    struct Tab { double from = 0, to = 0; }; // along the line
    void cut(const Line& line, double deep, const std::vector<Tab>& tabs, double tabZ) {
        enter(line.front(), 0, s_.plungeFeed);
        const int turns = std::max(1, int(std::ceil(deep / std::max(0.05, s_.stepDown) - 1e-9)));
        for (int turn = 1; turn <= turns; ++turn) {
            const double z = -deep * turn / turns;
            go(line.front(), z, s_.plungeFeed);
            double walked = 0;
            for (std::size_t i = 0; i < line.size(); ++i) {
                const Point a = line[i], b = line[(i + 1) % line.size()];
                const double length = apart(a, b);
                const auto along = [&](double d) { return Point{a.x + (b.x - a.x) * d / length, a.y + (b.y - a.y) * d / length}; };
                if (length > 0 && z < tabZ)
                    for (const Tab& t : tabs) {
                        const double from = std::max(0.0, t.from - walked), to = std::min(length, t.to - walked);
                        if (from >= to) continue;
                        go(along(from), z, s_.cutFeed);
                        go(along(from), tabZ, s_.plungeFeed);
                        go(along(to), tabZ, s_.cutFeed);
                        go(along(to), z, s_.plungeFeed);
                    }
                go(b, z, s_.cutFeed);
                walked += length;
            }
        }
        lift();
    }

private:
    MillJob& job_;
    const MillSettings& s_;
};

// Shorter way through the air: always the closest line not done yet, begun
// at its closest point.
std::vector<Line> closestFirst(std::vector<Line> lines) {
    std::vector<Line> out;
    Point at{};
    while (!lines.empty()) {
        std::size_t best = 0, start = 0;
        double least = 1e18;
        for (std::size_t i = 0; i < lines.size(); ++i)
            for (std::size_t k = 0; k < lines[i].size(); ++k)
                if (const double d = apart(lines[i][k], at); d < least) least = d, best = i, start = k;
        Line line = std::move(lines[best]);
        lines[best] = std::move(lines.back());
        lines.pop_back();
        std::rotate(line.begin(), line.begin() + std::ptrdiff_t(start), line.end());
        at = line.front(); // a closed line ends where it began
        out.push_back(std::move(line));
    }
    return out;
}

// Copper of each net on a side; what belongs to no net is on its own.
std::map<std::string, cl::Paths> copperByNet(const std::vector<Copper>& copper, const std::vector<FillArea>& fill, Side side) {
    std::map<std::string, cl::Paths> nets;
    int alone = 0;
    for (const auto& c : copper) {
        if (!(c.sides & maskOf(side)) || !c.plated) continue;
        // Never the name of a net: those have no space.
        nets[c.net.empty() ? "alone " + std::to_string(alone++) : c.net].push_back(toPath(c.shape.polygon()));
    }
    for (const auto& a : fill)
        if (a.side == side)
            for (const auto& island : a.islands) {
                auto& to = nets[a.net];
                to.push_back(toPath(island.outer));
                for (const auto& h : island.holes) to.push_back(toPath(h, true));
            }
    for (auto& [name, paths] : nets) paths = united(paths);
    return nets;
}

MillJob isolate(const Board& b, const MillSettings& s, const std::vector<Copper>& copper, const std::vector<FillArea>& fill, Side side,
                std::vector<MillIssue>& tight) {
    MillJob job{MillJob::Kind::Isolate, side, s.isolationWidth(), 0, {}};
    const auto nets = copperByNet(copper, fill, side);
    const double r = job.tool * 1000 / 2;

    // Where the tool would eat one net to go around the other. A few
    // micrometres of rounding are no reason to complain.
    struct Around {
        std::string net;
        cl::Paths area;
        cl::IntRect box;
    };
    std::vector<Around> around;
    cl::Paths all;
    for (const auto& [name, paths] : nets) {
        all.insert(all.end(), paths.begin(), paths.end());
        cl::Paths area = grown(paths, r - 8);
        if (area.empty()) continue;
        cl::Clipper box;
        box.AddPaths(area, cl::ptSubject, true);
        around.push_back({name.rfind("alone ", 0) == 0 ? std::string() : name, area, box.GetBounds()});
    }
    for (std::size_t i = 0; i < around.size(); ++i)
        for (std::size_t k = i + 1; k < around.size(); ++k) {
            if (!boxesTouch(around[i].box, around[k].box)) continue;
            cl::Clipper c;
            c.AddPaths(around[i].area, cl::ptSubject, true);
            c.AddPaths(around[k].area, cl::ptClip, true);
            cl::Paths both;
            c.Execute(cl::ctIntersection, both, cl::pftNonZero, cl::pftNonZero);
            if (both.empty()) continue;
            // The worst place of the pair.
            const auto& worst = *std::max_element(both.begin(), both.end(), [](const cl::Path& x, const cl::Path& y) { return std::fabs(cl::Area(x)) < std::fabs(cl::Area(y)); });
            double x = 0, y = 0;
            for (const auto& q : worst) x += double(q.X), y += double(q.Y);
            tight.push_back({around[i].net, around[k].net, side, {Coord(x / double(worst.size())), Coord(y / double(worst.size()))}});
        }

    all = united(all);
    std::vector<Line> lines;
    const double step = std::max(0.02, job.tool * 0.6) * 1000;
    for (int pass = 0; pass < std::max(1, s.passes); ++pass) {
        cl::Paths paths = grown(all, r + pass * step);
        cl::CleanPolygons(paths, 3);
        for (const auto& p : paths) {
            if (p.size() < 3) continue;
            Line line;
            for (const auto& q : p) line.push_back(toMachine(b, side, {Coord(q.X), Coord(q.Y)}));
            lines.push_back(std::move(line));
        }
    }
    Tool tool(job, s);
    for (const auto& line : closestFirst(std::move(lines))) tool.ring(line, -s.depth, s.isolateFeed);
    return job;
}

struct Hole {
    Point a, b; // the ends of a long one
    double size = 0;
};

// Circle or long hole as a line for the middle of the cutter.
Line insideOf(const Hole& h, double cutter) {
    const double r = (h.size - cutter) / 2, turn = std::atan2(h.b.y - h.a.y, h.b.x - h.a.x);
    Line out;
    for (int i = 0; i < 48; ++i) {
        const double t = turn + M_PI / 2 + 2 * M_PI * i / 48;
        const Point m = i <= 24 ? h.a : h.b;
        out.push_back({m.x + r * std::cos(t), m.y + r * std::sin(t)});
    }
    return out;
}

double around(const Line& line) {
    double sum = 0;
    for (std::size_t i = 0; i < line.size(); ++i) sum += apart(line[i], line[(i + 1) % line.size()]);
    return sum;
}

// The middle of each bridge, along the line.
std::vector<double> bridges(const Line& line, int count, bool rectangle) {
    std::vector<double> out;
    if (!rectangle) {
        const double all = around(line);
        for (int i = 0; i < count; ++i) out.push_back(all * (i + 0.5) / count);
        return out;
    }
    // Each one goes to the side with most room for it.
    std::vector<int> on(line.size(), 0);
    const auto length = [&](std::size_t i) { return apart(line[i], line[(i + 1) % line.size()]); };
    for (int t = 0; t < count; ++t) {
        std::size_t best = 0;
        for (std::size_t i = 1; i < line.size(); ++i)
            if (length(i) / (on[i] + 1) > length(best) / (on[best] + 1) + 1e-9) best = i;
        ++on[best];
    }
    double walked = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        for (int k = 0; k < on[i]; ++k) out.push_back(walked + length(i) * (k + 1) / (on[i] + 1));
        walked += length(i);
    }
    return out;
}

// The edge of the board, for the middle of the cutter, and its bridges.
void cutOut(const Board& b, const MillSettings& s, Side up, Tool& tool, std::vector<Pt>& closed) {
    const double r = s.cutter / 2;
    std::vector<Line> lines;
    if (b.corners.empty()) {
        const double w = toMm(b.outline.width()), h = toMm(b.outline.height());
        lines.push_back({{-r, -r}, {w + r, -r}, {w + r, h + r}, {-r, h + r}});
    } else {
        const auto out = boardInset(b, -mm(r));
        for (const auto& piece : out) {
            lines.emplace_back();
            for (Pt p : piece) lines.back().push_back(toMachine(b, up, p));
        }
        // What the cutter cannot reach stays on the board: the inside of a
        // corner always, a little; a narrow notch, all of it.
        cl::Paths far, edge;
        for (const auto& piece : out) {
            far.emplace_back();
            for (Pt p : piece) far.back().push_back({p.x, p.y});
        }
        for (const auto& piece : boardInset(b, 0)) {
            edge.emplace_back();
            for (Pt p : piece) edge.back().push_back({p.x, p.y});
        }
        cl::Clipper c;
        c.AddPaths(grown(far, -mm(r)), cl::ptSubject, true);
        c.AddPaths(grown(edge, 20), cl::ptClip, true);
        cl::Paths left;
        c.Execute(cl::ctDifference, left, cl::pftNonZero, cl::pftNonZero);
        for (const auto& piece : left) {
            if (std::fabs(cl::Area(piece)) < 0.6 * mm(r) * double(mm(r))) continue;
            double x = 0, y = 0;
            for (const auto& q : piece) x += double(q.X), y += double(q.Y);
            closed.push_back({Coord(x / double(piece.size())), Coord(y / double(piece.size()))});
        }
    }
    // Small pieces first: the board stays held until the end.
    std::sort(lines.begin(), lines.end(), [](const Line& x, const Line& y) { return around(x) < around(y); });
    const double half = (s.tabWidth + s.cutter) / 2;
    for (const Line& line : lines) {
        std::vector<Tool::Tab> tabs;
        if (&line == &lines.back())
            for (double middle : bridges(line, s.tabs, b.corners.empty())) tabs.push_back({middle - half, middle + half});
        tool.cut(line, s.thickness + s.through, tabs, -std::max(0.0, s.thickness - s.tabHeight));
    }
}

std::string number(double v, int decimals) {
    char out[32];
    std::snprintf(out, sizeof out, "%.*f", decimals, v);
    for (char& c : out)
        if (c == ',') c = '.'; // the locale of the interface
    std::string t = out;
    if (t.find('.') != std::string::npos) {
        while (t.back() == '0') t.pop_back();
        if (t.back() == '.') t.pop_back();
    }
    return t == "-0" ? "0" : t;
}

} // namespace

double MillSettings::isolationWidth() const { return vBit ? tip + 2 * depth * std::tan(angle * M_PI / 360) : flat; }

double MillJob::minutes() const {
    double t = 0;
    for (std::size_t i = 1; i < moves.size(); ++i) {
        const auto &a = moves[i - 1], &b = moves[i];
        const double d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
        t += d / (b.feed > 0 ? b.feed : 800); // small machines are slow in the air too
    }
    return t;
}

MachinePoint toMachine(const Board& b, Side up, Pt p) {
    const Box& o = b.outline;
    return {toMm(up == Side::Top ? p.x - o.x0 : o.x1 - p.x), toMm(o.y1 - p.y)};
}

Pt fromMachine(const Board& b, Side up, double x, double y) {
    const Box& o = b.outline;
    return {up == Side::Top ? o.x0 + mm(x) : o.x1 - mm(x), o.y1 - mm(y)};
}

MillPlan planMilling(const Board& b, const MillSettings& s) {
    MillPlan plan;
    const auto copper = b.copper();
    const auto fill = computeFill(b, copper);
    const bool two = b.rules.layers > 1;
    const Side first = two ? Side::Bottom : b.rules.copper, last = two ? Side::Top : first;
    const double deep = s.thickness + s.through;

    if (two) {
        MillJob align{MillJob::Kind::Align, first, s.cutter, 0, {}};
        Tool tool(align, s);
        // On the line around which nothing moves when the sheet is turned.
        const double out = 4 + s.cutter, middle = toMm(b.outline.height()) / 2;
        tool.drill({-out, middle}, deep + 3); // into the table, for the pin
        tool.drill({toMm(b.outline.width()) + out, middle}, deep + 3);
        plan.jobs.push_back(std::move(align));
    }
    plan.jobs.push_back(isolate(b, s, copper, fill, first, plan.tight));

    std::map<int, std::vector<Hole>> drills; // by the drill used, in micrometres
    std::vector<Hole> large;
    std::map<int, double> asked;
    for (const auto& c : copper) {
        if (!c.drill) continue;
        const Hole h{toMachine(b, first, c.at - c.slot), toMachine(b, first, c.at + c.slot), toMm(c.drill)};
        if (h.size >= 1.5 && h.size >= s.cutter + 0.05) {
            large.push_back(h);
            continue;
        }
        double use = std::ceil(h.size * 10 - 0.01) / 10;
        if (!s.bits.empty()) {
            // The first that the leg still enters (holes have room to spare), or else the largest there is.
            use = *std::max_element(s.bits.begin(), s.bits.end());
            for (double bit : s.bits)
                if (bit >= h.size - 0.11 && bit < use) use = bit;
            if (std::fabs(use - h.size) > 0.21) asked[int(std::lround(h.size * 1000))] = use;
        }
        drills[int(std::lround(use * 1000))].push_back(h);
    }
    for (const auto& [hole, used] : asked) plan.wrongBits.push_back({hole / 1000.0, used});
    for (const auto& [size, holes] : drills) {
        MillJob job{MillJob::Kind::Drill, first, size / 1000.0, 0, {}};
        // The point of the drill is a cone: what is behind it cuts later.
        const double down = deep + 0.3 * job.tool;
        std::vector<Line> spots;
        for (const Hole& h : holes) {
            // A long hole is a row of holes; the ends first, so that the
            // drill does not slide into the one beside.
            const double length = apart(h.a, h.b);
            const int parts = length > 0.05 ? std::max(1, int(std::ceil(length / (job.tool * 0.55)))) : 0;
            Line row{h.a};
            if (parts) row.push_back(h.b);
            for (int i = 1; i < parts; ++i) row.push_back({h.a.x + (h.b.x - h.a.x) * i / parts, h.a.y + (h.b.y - h.a.y) * i / parts});
            spots.push_back(std::move(row));
        }
        Tool tool(job, s);
        Point at{};
        while (!spots.empty()) {
            const auto next = std::min_element(spots.begin(), spots.end(), [&](const Line& x, const Line& y) { return apart(x.front(), at) < apart(y.front(), at); });
            for (Point p : *next) tool.drill(p, down);
            at = next->back();
            spots.erase(next);
        }
        job.holes = int(holes.size());
        plan.jobs.push_back(std::move(job));
    }

    if (two) plan.jobs.push_back(isolate(b, s, copper, fill, Side::Top, plan.tight));

    MillJob cut{MillJob::Kind::Cut, last, s.cutter, 0, {}};
    Tool tool(cut, s);
    for (Hole h : large) {
        if (two) {
            const double w = toMm(b.outline.width());
            h.a.x = w - h.a.x;
            h.b.x = w - h.b.x;
        }
        tool.cut(insideOf(h, s.cutter), deep, {}, 0);
        ++cut.holes;
    }
    if (!b.bare) cutOut(b, s, last, tool, plan.closed); // after it, nothing holds the board as well
    plan.jobs.push_back(std::move(cut));
    return plan;
}

const std::vector<MillController>& millControllers() {
    static const std::vector<MillController> all{
        {"grbl", "GRBL", ".nc",
         [](const std::string& text) { return "(" + text + ")"; },
         [](const MillSettings& s) {
             return "G21\nG90\nG17\nG94\nG0 Z" + number(s.travel, 3) + "\nM3 S" + std::to_string(s.spindle) + "\nG4 P3\n";
         },
         [](const MillSettings& s) { return "G0 Z" + number(std::max(s.travel, 10.0), 3) + "\nM5\nG0 X0 Y0\nM2\n"; }},
    };
    return all;
}

std::string millFile(const MillController& c, const MillJob& job, const MillSettings& s, const std::vector<std::string>& notes) {
    std::string out;
    for (const auto& note : notes) {
        // Plain letters, no brackets, and lines that the machine can hold.
        std::string line;
        for (char ch : note)
            if (ch >= ' ' && ch <= '~' && ch != '(' && ch != ')' && ch != ';' && ch != '%' && ch != '!' && ch != '?') line += ch;
        out += c.comment(line.substr(0, 70)) + "\n";
    }
    out += c.begin(s);
    std::string x, y, z, feed;
    bool rapid = false, first = true;
    for (const auto& m : job.moves) {
        const std::string nx = number(m.x, 3), ny = number(m.y, 3), nz = number(m.z, 3), nf = number(m.feed, 1);
        std::string line;
        if (nx != x) line += " X" + (x = nx);
        if (ny != y) line += " Y" + (y = ny);
        if (nz != z) line += " Z" + (z = nz);
        if (line.empty()) continue;
        const bool air = m.feed <= 0;
        if (!air && nf != feed) line += " F" + (feed = nf);
        if (first || air != rapid) line = (air ? "G0" : "G1") + line;
        else line = line.substr(1);
        rapid = air;
        first = false;
        out += line + "\n";
    }
    return out + c.end(s);
}

} // namespace simc::pcb

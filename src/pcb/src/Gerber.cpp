// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/Gerber.h"

#include "simc/pcb/BoardShape.h"
#include "simc/pcb/StrokeFont.h"

#include <cstdio>
#include <map>

namespace simc::pcb {

namespace {

constexpr Coord kMaskMargin = 50; // the opening is this much larger than the pad

std::string millimetres(Coord v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%s%d.%03d", v < 0 ? "-" : "", std::abs(v) / 1000, std::abs(v) % 1000);
    return buf;
}

// One Gerber file. Its y axis points up; the origin is the bottom left
// corner of the board.
class GerberFile {
public:
    GerberFile(const Board& b, const std::string& function, bool negative = false) : o_(b.outline) {
        head_ = "%TF.GenerationSoftware,PiscaLab,PiscaLab,*%\n%TF.FileFunction," + function + "*%\n%TF.FilePolarity," +
                (negative ? "Negative" : "Positive") + "*%\n%FSLAX46Y46*%\n%MOMM*%\nG01*\n%LPD*%\n";
    }
    void shape(const Shape& s) {
        if (s.kind == Shape::Kind::Rect) {
            const Coord w = s.b.x - s.a.x, h = s.b.y - s.a.y;
            use("R," + millimetres(w) + "X" + millimetres(h));
            flash({(s.a.x + s.b.x) / 2, (s.a.y + s.b.y) / 2});
        } else {
            use("C," + millimetres(s.r * 2));
            if (s.a == s.b) flash(s.a);
            else line({s.a, s.b});
        }
    }
    void line(const std::vector<Pt>& p, Coord width) {
        use("C," + millimetres(width));
        line(p);
    }
    void area(const FillArea::Island& island) {
        region(island.outer);
        if (island.holes.empty()) return;
        body_ += "%LPC*%\n";
        for (const auto& h : island.holes) region(h);
        body_ += "%LPD*%\n";
    }
    std::string text() const {
        std::string out = head_;
        for (const auto& [shape, code] : apertures_) out += "%ADD" + std::to_string(code) + shape + "*%\n";
        return out + body_ + "M02*\n";
    }

private:
    std::string at(Pt p) const {
        return "X" + std::to_string((long long)(p.x - o_.x0) * 1000) + "Y" + std::to_string((long long)(o_.y1 - p.y) * 1000);
    }
    void use(const std::string& aperture) {
        const auto it = apertures_.emplace(aperture, 10 + int(apertures_.size())).first;
        if (it->second != current_) body_ += "D" + std::to_string(current_ = it->second) + "*\n";
    }
    void flash(Pt p) { body_ += at(p) + "D03*\n"; }
    void line(const std::vector<Pt>& p) {
        for (std::size_t i = 0; i < p.size(); ++i) body_ += at(p[i]) + (i ? "D01*\n" : "D02*\n");
    }
    void region(const std::vector<Pt>& p) {
        if (p.size() < 3) return;
        body_ += "G36*\n";
        line(p);
        body_ += at(p.front()) + "D01*\nG37*\n";
    }
    Box o_;
    std::string head_, body_;
    std::map<std::string, int> apertures_;
    int current_ = 0;
};

Shape grown(Shape s, Coord d) {
    if (s.kind == Shape::Kind::Rect) {
        s.a = {s.a.x - d, s.a.y - d};
        s.b = {s.b.x + d, s.b.y + d};
    } else {
        s.r += d;
    }
    return s;
}

std::string drillFile(const Board& b, const std::vector<Copper>& copper, bool plated) {
    std::map<Coord, std::vector<Copper>> tools;
    for (const auto& c : copper)
        if (c.drill && c.plated == plated) tools[c.drill].push_back(c);
    std::string out = "M48\n; #@! TF.GenerationSoftware,PiscaLab,PiscaLab,\n; #@! TF.FileFunction," +
                      std::string(plated ? "Plated,1,2,PTH" : "NonPlated,1,2,NPTH") + "\nFMAT,2\nMETRIC\n";
    int n = 1;
    for (const auto& [size, holes] : tools) out += "T" + std::to_string(n++) + "C" + millimetres(size) + "\n";
    out += "%\nG90\nG05\n";
    n = 1;
    for (const auto& [size, holes] : tools) {
        out += "T" + std::to_string(n++) + "\n";
        auto at = [&](Pt p) { return "X" + millimetres(p.x - b.outline.x0) + "Y" + millimetres(b.outline.y1 - p.y); };
        for (const Copper& c : holes) out += (c.slot == Pt{} ? at(c.at) : at(c.at - c.slot) + "G85" + at(c.at + c.slot)) + "\n";
    }
    return out + "M30\n";
}

} // namespace

Pt labelPosition(const BoardPart& p) {
    if (p.labelAt) return p.pos + *p.labelAt;
    const Box c = p.toBoard(footprintOf(p).courtyard);
    return {(c.x0 + c.x1) / 2, c.y0 - kLabelHeight / 2 - 100};
}

std::vector<SilkLine> silkLines(const Board& b, Side side) {
    std::vector<SilkLine> out;
    for (const auto& p : b.parts) {
        if (p.side != side) continue;
        for (const auto& line : footprintOf(p).silk) {
            SilkLine s;
            s.part = p.id;
            for (Pt q : line) s.points.push_back(p.toBoard(q));
            out.push_back(std::move(s));
        }
        if (p.showReference && !p.footprint.empty())
            for (auto& line : strokeText(p.reference, labelPosition(p), kLabelHeight, 0, side == Side::Bottom))
                out.push_back({std::move(line), strokePen(kLabelHeight), true, p.id});
    }
    for (const auto& t : b.texts)
        if (t.side == side)
            for (auto& line : strokeText(t.text, t.pos, t.height, t.rotation, side == Side::Bottom))
                out.push_back({std::move(line), strokePen(t.height), false, 0});
    return out;
}

std::vector<std::pair<std::string, std::string>> fabricationFiles(const Board& b, const std::string& name) {
    std::vector<std::pair<std::string, std::string>> out;
    const auto copper = b.copper();
    const auto fill = computeFill(b, copper);
    for (Side side : {Side::Top, Side::Bottom}) {
        const bool top = side == Side::Top;
        GerberFile f(b, top ? "Copper,L1,Top" : "Copper,L2,Bot");
        for (const auto& a : fill)
            if (a.side == side)
                for (const auto& island : a.islands) f.area(island);
        GerberFile mask(b, top ? "Soldermask,Top" : "Soldermask,Bot", true);
        for (const auto& c : copper) {
            if (!(c.sides & maskOf(side))) continue;
            if (c.plated) f.shape(c.shape);
            if (c.kind == Copper::Kind::Pad) mask.shape(grown(c.shape, kMaskMargin)); // vias stay covered
        }
        GerberFile silk(b, top ? "Legend,Top" : "Legend,Bot");
        for (const auto& l : silkLines(b, side)) silk.line(l.points, l.width);
        const std::string prefix = name + (top ? "-F_" : "-B_");
        out.push_back({prefix + "Cu.gbr", f.text()});
        out.push_back({prefix + "Mask.gbr", mask.text()});
        out.push_back({prefix + "Silkscreen.gbr", silk.text()});
    }
    if (!b.bare) { // without an edge there is none to send
        GerberFile edge(b, "Profile,NP");
        auto around = boardEdge(b);
        around.push_back(around.front());
        edge.line(around, 100);
        out.push_back({name + "-Edge_Cuts.gbr", edge.text()});
    }
    out.push_back({name + "-PTH.drl", drillFile(b, copper, true)});
    out.push_back({name + "-NPTH.drl", drillFile(b, copper, false)});
    return out;
}

std::string partsList(const Board& b, const std::vector<std::string>& header) {
    std::map<std::pair<std::string, std::string>, std::vector<std::string>> rows;
    for (const auto& p : b.parts)
        if (p.footprint != "HOLE-3.2") rows[{p.value, p.footprint}].push_back(p.reference);
    auto quote = [](const std::string& s) {
        std::string q = "\"";
        for (char c : s) q += c == '"' ? std::string("\"\"") : std::string(1, c);
        return q + "\"";
    };
    std::string out;
    for (std::size_t i = 0; i < header.size(); ++i) out += (i ? ";" : "") + quote(header[i]);
    out += "\n";
    for (const auto& [key, refs] : rows) {
        std::string list;
        for (const auto& r : refs) list += (list.empty() ? "" : ", ") + r;
        out += quote(list) + ";" + std::to_string(refs.size()) + ";" + quote(key.first) + ";" + quote(key.second) + "\n";
    }
    return out;
}

} // namespace simc::pcb

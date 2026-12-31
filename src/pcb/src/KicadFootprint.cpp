// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/KicadFootprint.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>

namespace simc::pcb {

namespace {

// The file is a tree of lists: (pad "1" smd rect (at 0 0) (size 1 1)).
struct Node {
    std::string text; // of an atom
    bool list = false;
    std::vector<Node> items;

    std::string name() const { return !items.empty() && !items[0].list ? items[0].text : std::string(); }
    const Node* child(const char* key) const {
        for (const Node& n : items)
            if (n.list && n.name() == key) return &n;
        return nullptr;
    }
    std::string atom(std::size_t i) const { return i < items.size() && !items[i].list ? items[i].text : std::string(); }
    // Not strtod: it follows the language of the system.
    double number(std::size_t i, double other = 0) const {
        const std::string t = atom(i);
        double v = other;
        const char* from = t.c_str() + (!t.empty() && t[0] == '+');
        const auto r = std::from_chars(from, t.c_str() + t.size(), v);
        return r.ec == std::errc() && std::isfinite(v) && std::abs(v) < 1000 ? v : other;
    }
    Pt point(std::size_t from = 1) const { return {mm(number(from)), mm(number(from + 1))}; }
};

constexpr std::size_t kMaxFile = 4 << 20;
constexpr int kMaxDepth = 60;
constexpr std::size_t kMaxPads = 3000, kMaxLines = 20000;

bool parse(const std::string& s, std::size_t& i, Node& out, int depth) {
    auto skip = [&] {
        while (i < s.size() && (unsigned char)s[i] <= ' ') ++i;
    };
    skip();
    if (i >= s.size() || depth > kMaxDepth) return false;
    if (s[i] == '(') {
        ++i;
        out.list = true;
        for (skip(); i < s.size() && s[i] != ')'; skip()) {
            out.items.emplace_back();
            if (!parse(s, i, out.items.back(), depth + 1)) return false;
        }
        return i < s.size() && s[i++] == ')';
    }
    if (s[i] == ')') return false;
    if (s[i] == '"') {
        for (++i; i < s.size() && s[i] != '"'; ++i) {
            if (s[i] == '\\' && i + 1 < s.size()) ++i;
            out.text += s[i];
        }
        return i < s.size() && s[i++] == '"';
    }
    while (i < s.size() && (unsigned char)s[i] > ' ' && s[i] != '(' && s[i] != ')') out.text += s[i++];
    return true;
}

Box around(const std::vector<std::vector<Pt>>& lines) {
    Box b;
    bool any = false;
    for (const auto& l : lines)
        for (Pt p : l) {
            const Box here{p.x, p.y, p.x, p.y};
            b = any ? b.united(here) : here;
            any = true;
        }
    return b;
}

void arc(std::vector<Pt>& out, Pt c, double r, double from, double sweep) {
    const int n = std::clamp(int(std::ceil(std::abs(sweep) / (M_PI / 16))), 2, 64);
    for (int i = 0; i <= n; ++i) {
        const double a = from + sweep * i / n;
        out.push_back({Coord(std::lround(c.x + r * std::cos(a))), Coord(std::lround(c.y + r * std::sin(a)))});
    }
}

// Lines of a drawing item (fp_line, fp_rect, fp_circle, fp_arc, fp_poly).
std::vector<std::vector<Pt>> drawing(const Node& n) {
    const std::string kind = n.name();
    const Node *start = n.child("start"), *end = n.child("end"), *center = n.child("center"), *mid = n.child("mid");
    std::vector<Pt> l;
    if (kind == "fp_line" && start && end) {
        l = {start->point(), end->point()};
    } else if (kind == "fp_rect" && start && end) {
        const Pt a = start->point(), b = end->point();
        l = {a, {b.x, a.y}, b, {a.x, b.y}, a};
    } else if (kind == "fp_circle" && center && end) {
        arc(l, center->point(), distance(center->point(), end->point()), 0, 2 * M_PI);
    } else if (kind == "fp_poly" && n.child("pts")) {
        for (const Node& p : n.child("pts")->items)
            if (p.name() == "xy") l.push_back(p.point());
        if (!l.empty()) l.push_back(l.front());
    } else if (kind == "fp_arc" && start && end && mid) {
        // Through three points.
        const Pt a = start->point(), m = mid->point(), b = end->point();
        const double ax = a.x, ay = a.y, bx = m.x, by = m.y, cx = b.x, cy = b.y;
        const double d = 2 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by));
        if (std::abs(d) < 1) {
            l = {a, b};
        } else {
            const double ux = ((ax * ax + ay * ay) * (by - cy) + (bx * bx + by * by) * (cy - ay) + (cx * cx + cy * cy) * (ay - by)) / d;
            const double uy = ((ax * ax + ay * ay) * (cx - bx) + (bx * bx + by * by) * (ax - cx) + (cx * cx + cy * cy) * (bx - ax)) / d;
            const double from = std::atan2(ay - uy, ax - ux);
            auto turn = [&](double x, double y) {
                double t = std::atan2(y - uy, x - ux) - from;
                return t < 0 ? t + 2 * M_PI : t;
            };
            const double to = turn(cx, cy);
            const bool forward = turn(bx, by) <= to;
            if (std::hypot(ux, uy) < 1e6) arc(l, {Coord(ux), Coord(uy)}, std::hypot(ax - ux, ay - uy), from, forward ? to : to - 2 * M_PI);
        }
    } else if (kind == "fp_arc" && start && end && n.child("angle")) {
        // Before KiCad 6: "start" is the center.
        const Pt c = start->point(), a = end->point();
        const Node* angle = n.child("angle");
        double degrees = angle->number(1);
        arc(l, c, distance(c, a), std::atan2(double(a.y) - c.y, double(a.x) - c.x), degrees * M_PI / 180);
    }
    if (l.size() < 2) return {};
    return {l};
}

std::string text(double v) {
    char buf[32];
    const auto r = std::to_chars(buf, buf + sizeof buf, v == 0 ? 0.0 : v, std::chars_format::fixed, 3);
    std::string s(buf, r.ptr);
    s.erase(s.find_last_not_of('0') + 1);
    if (s.back() == '.') s.pop_back();
    return s;
}
std::string at(Pt p) { return text(toMm(p.x)) + " " + text(toMm(p.y)); }
std::string quoted(const std::string& s) {
    std::string q = "\"";
    for (char c : s) {
        if ((unsigned char)c < ' ') continue;
        if (c == '"' || c == '\\') q += '\\';
        q += c;
    }
    return q + "\"";
}

} // namespace

std::optional<KicadFootprint> readKicadFootprint(const std::string& source) {
    if (source.size() > kMaxFile) return std::nullopt;
    Node root;
    std::size_t i = source.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0;
    if (!parse(source, i, root, 0) || !root.list || (root.name() != "footprint" && root.name() != "module")) return std::nullopt;
    KicadFootprint out;
    Footprint& f = out.footprint;
    f.name = root.atom(1);
    if (const auto colon = f.name.find(':'); colon != std::string::npos) f.name.erase(0, colon + 1);
    if (const Node* d = root.child("descr")) f.description = d->atom(1);
    std::set<FootprintNote> notes;
    std::vector<std::vector<Pt>> fab, yard;
    std::size_t lines = 0;
    for (const Node& n : root.items) {
        if (!n.list) continue;
        const std::string kind = n.name();
        if (kind == "pad") {
            Pad p;
            p.number = n.atom(1);
            const std::string type = n.atom(2), form = n.atom(3);
            const Node *place = n.child("at"), *size = n.child("size"), *drill = n.child("drill"), *layers = n.child("layers");
            if (!place || !size || f.pads.size() >= kMaxPads) continue;
            auto on = [&](const char* layer) {
                return !layers || std::any_of(layers->items.begin(), layers->items.end(), [&](const Node& l) { return l.text == layer; });
            };
            const bool through = type == "thru_hole" || type == "np_thru_hole";
            if (!through && !on("F.Cu") && !on("*.Cu") && !on("F&B.Cu")) {
                if (on("B.Cu")) notes.insert(FootprintNote::BottomPad);
                continue; // solder paste only
            }
            p.pos = place->point();
            double w = size->number(1), h = size->number(2, w);
            Pt slot;
            if (drill) {
                const bool oval = drill->atom(1) == "oval";
                const double dw = drill->number(oval ? 2 : 1), dh = oval ? drill->number(3, dw) : dw;
                p.drill = mm(std::min(dw, dh));
                slot = dw > dh ? Pt{mm((dw - dh) / 2), 0} : Pt{0, mm((dh - dw) / 2)};
            }
            if (through && p.drill <= 0) continue;
            if (!through) p.drill = 0, slot = {};
            // Clockwise or not is the same for these shapes.
            const double turn = std::fmod(std::abs(place->number(3)), 180.0);
            if (std::abs(turn - 90) < 0.01) {
                std::swap(w, h);
                std::swap(slot.x, slot.y);
            } else if (turn > 0.01 && turn < 179.99 && std::abs(w - h) + std::abs(slot.x) + std::abs(slot.y) > 0.001) {
                const double a = turn * M_PI / 180, c = std::abs(std::cos(a)), s = std::abs(std::sin(a));
                const double bw = w * c + h * s, bh = w * s + h * c;
                w = bw, h = bh, slot = {};
                notes.insert(FootprintNote::PadAngle);
            }
            p.w = mm(w), p.h = mm(h), p.slot = slot;
            if (p.w <= 0 || p.h <= 0) continue;
            p.form = form == "circle" || form == "oval" ? Pad::Form::Oval : Pad::Form::Rect;
            if (form == "custom") {
                // "size" is only the anchor: take the drawing too.
                Box all = p.shape().bounds();
                if (const Node* parts = n.child("primitives"))
                    for (const Node& g : parts->items)
                        if (const Node* pts = g.list ? g.child("pts") : nullptr)
                            for (const Node& q : pts->items)
                                if (q.name() == "xy") {
                                    const Pt at = p.pos + q.point();
                                    all = all.united({at.x, at.y, at.x, at.y});
                                }
                p.pos = p.drill ? p.pos : all.center();
                p.w = all.width(), p.h = all.height();
                notes.insert(FootprintNote::PadShape);
            } else if (form == "trapezoid") {
                notes.insert(FootprintNote::PadShape);
            }
            if (type == "np_thru_hole") {
                p.plated = false;
                p.number.clear();
                p.w = p.drill + 2 * std::abs(p.slot.x), p.h = p.drill + 2 * std::abs(p.slot.y);
                p.form = Pad::Form::Oval;
            }
            f.pads.push_back(std::move(p));
        } else if (kind.rfind("fp_", 0) == 0) {
            const Node* layer = n.child("layer");
            const std::string on = layer ? layer->atom(1) : std::string();
            auto* to = on == "F.SilkS" ? &f.silk : on == "F.Fab" ? &fab : on == "F.CrtYd" ? &yard : nullptr;
            if (!to) continue;
            for (auto& l : drawing(n))
                if (++lines <= kMaxLines) to->push_back(std::move(l));
        } else if (kind == "zone" && n.child("keepout")) {
            std::vector<Pt> l;
            if (const Node* poly = n.child("polygon"))
                if (const Node* pts = poly->child("pts"))
                    for (const Node& q : pts->items)
                        if (q.name() == "xy") l.push_back(q.point());
            const Node* tracks = n.child("keepout")->child("tracks");
            if (l.size() > 2 && tracks && tracks->atom(1) == "not_allowed") f.antenna = around({l});
        }
    }
    if (std::none_of(f.pads.begin(), f.pads.end(), [](const Pad& p) { return p.plated; })) return std::nullopt;

    Box copper = f.pads.front().shape().bounds();
    for (const Pad& p : f.pads) copper = copper.united(p.shape().bounds());
    f.body = !fab.empty() ? around(fab) : !f.silk.empty() ? around(f.silk) : copper;
    f.courtyard = !yard.empty() ? around(yard).united(copper) : f.body.united(copper).grown(250);
    // The origin goes to the middle of the pads, as in the others.
    centerFootprint(f);
    out.notes.assign(notes.begin(), notes.end());
    return out;
}

std::string footprintText(const std::string& id) {
    if (!isOwnFootprint(id)) return id;
    const auto f = makeFootprint(id);
    return f ? writeKicadFootprint(*f) : std::string();
}

std::string footprintId(const std::string& text) {
    if (text.empty() || text[0] != '(') return text;
    const auto f = readKicadFootprint(text);
    return f ? registerFootprint(f->footprint) : std::string();
}

std::string writeKicadFootprint(const Footprint& f) {
    std::string o = "(footprint " + quoted(f.name) + " (version 20211014) (generator piscalab)\n  (layer \"F.Cu\")\n";
    if (!f.description.empty()) o += "  (descr " + quoted(f.description) + ")\n";
    o += std::string("  (attr ") + (f.surfaceMount() ? "smd" : "through_hole") + ")\n";
    auto line = [&](Pt a, Pt b, const char* layer, const char* width) {
        o += "  (fp_line (start " + at(a) + ") (end " + at(b) + ") (layer \"" + layer + "\") (width " + width + "))\n";
    };
    auto box = [&](const Box& b, const char* layer, const char* width) {
        o += "  (fp_rect (start " + at({b.x0, b.y0}) + ") (end " + at({b.x1, b.y1}) + ") (layer \"" + layer + "\") (width " + width + ") (fill none))\n";
    };
    for (const auto& l : f.silk)
        if (l.size() == 2) line(l[0], l[1], "F.SilkS", "0.12");
        else if (l.size() > 2) {
            // An open line has to stay open: piece by piece.
            for (std::size_t i = 1; i < l.size(); ++i) line(l[i - 1], l[i], "F.SilkS", "0.12");
        }
    box(f.body, "F.Fab", "0.1");
    box(f.courtyard, "F.CrtYd", "0.05");
    for (const Pad& p : f.pads) {
        const bool round = p.form == Pad::Form::Oval;
        o += "  (pad " + quoted(p.number) + (!p.drill ? " smd" : p.plated ? " thru_hole" : " np_thru_hole") +
             (!round ? " rect" : p.w == p.h ? " circle" : " oval") + " (at " + at(p.pos) + ") (size " + text(toMm(p.w)) + " " + text(toMm(p.h)) + ")";
        if (p.drill && p.slot != Pt{})
            o += " (drill oval " + text(toMm(p.drill + 2 * std::abs(p.slot.x))) + " " + text(toMm(p.drill + 2 * std::abs(p.slot.y))) + ")";
        else if (p.drill) o += " (drill " + text(toMm(p.drill)) + ")";
        o += !p.drill ? " (layers \"F.Cu\" \"F.Paste\" \"F.Mask\"))\n" : " (layers \"*.Cu\" \"*.Mask\"))\n";
    }
    if (f.hasAntenna()) {
        const Box& a = f.antenna;
        o += "  (zone (net 0) (net_name \"\") (layers \"F&B.Cu\") (hatch edge 0.5) (connect_pads (clearance 0)) (min_thickness 0.25)\n"
             "    (keepout (tracks not_allowed) (vias not_allowed) (pads allowed) (copperpour not_allowed) (footprints allowed))\n"
             "    (fill (thermal_gap 0.5) (thermal_bridge_width 0.5))\n    (polygon (pts (xy " +
             at({a.x0, a.y0}) + ") (xy " + at({a.x1, a.y0}) + ") (xy " + at({a.x1, a.y1}) + ") (xy " + at({a.x0, a.y1}) + "))))\n";
    }
    return o + ")\n";
}

} // namespace simc::pcb

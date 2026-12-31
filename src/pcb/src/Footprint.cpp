// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/Footprint.h"

#include "simc/pcb/KicadFootprint.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <mutex>

namespace simc::pcb {

namespace {

constexpr double kGap = 0.25; // free room around body and pads (mm)

// Builds in millimetres.
struct Maker {
    Footprint f;
    double bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;

    explicit Maker(const std::string& id) { f.id = id; }

    // Through-hole pad. The first pin of a part is square, to tell it apart.
    void hole(const std::string& n, double x, double y, double size, double drill, bool first = false) {
        f.pads.push_back({n, {mm(x), mm(y)}, mm(size), mm(size), first ? Pad::Form::Rect : Pad::Form::Oval, mm(drill), true, {}});
    }
    void oval(const std::string& n, double x, double y, double w, double h, double drill, bool first = false) {
        f.pads.push_back({n, {mm(x), mm(y)}, mm(w), mm(h), first ? Pad::Form::Rect : Pad::Form::Oval, mm(drill), true, {}});
    }
    void smd(const std::string& n, double x, double y, double w, double h) {
        f.pads.push_back({n, {mm(x), mm(y)}, mm(w), mm(h), Pad::Form::Rect, 0, true, {}});
    }
    // Long hole of width `drill`: `sx`, `sy` from its middle to each end.
    void slot(const std::string& n, double x, double y, double w, double h, double drill, double sx, double sy, bool first = false) {
        f.pads.push_back({n, {mm(x), mm(y)}, mm(w), mm(h), first ? Pad::Form::Rect : Pad::Form::Oval, mm(drill), true, {mm(sx), mm(sy)}});
    }
    // Hole for a plastic peg.
    void peg(double x, double y, double drill) {
        f.pads.push_back({"", {mm(x), mm(y)}, mm(drill), mm(drill), Pad::Form::Oval, mm(drill), false, {}});
    }
    void line(std::vector<std::pair<double, double>> p) {
        std::vector<Pt> v;
        for (auto [x, y] : p) v.push_back({mm(x), mm(y)});
        f.silk.push_back(std::move(v));
    }
    void circle(double cx, double cy, double r, double from = 0, double to = 2 * M_PI) {
        std::vector<std::pair<double, double>> p;
        const int n = std::max(8, int(32 * (to - from) / (2 * M_PI)));
        for (int i = 0; i <= n; ++i) {
            const double a = from + (to - from) * i / n;
            p.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
        }
        line(p);
    }
    void body(double x0, double y0, double x1, double y1, bool draw = true) {
        bx0 = x0, by0 = y0, bx1 = x1, by1 = y1;
        if (draw) line({{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}});
    }
    Footprint done() {
        f.body = {mm(bx0), mm(by0), mm(bx1), mm(by1)};
        Box all = f.body;
        for (const Pad& p : f.pads)
            all = all.united({p.pos.x - p.w / 2, p.pos.y - p.h / 2, p.pos.x + p.w / 2, p.pos.y + p.h / 2});
        f.courtyard = all.grown(mm(kGap));
        return f;
    }
};

// Two legs `pitch` apart with the body between them (resistor, diode).
Footprint axial(const std::string& id, double pitch, double length, double thick, double pad, double drill, bool band) {
    Maker m(id);
    const double x = pitch / 2, l = length / 2, t = thick / 2;
    m.hole("1", -x, 0, pad, drill, band);
    m.hole("2", x, 0, pad, drill);
    m.body(-l, -t, l, t);
    if (x - pad / 2 - 0.2 > l) {
        m.line({{-x + pad / 2 + 0.2, 0}, {-l, 0}});
        m.line({{l, 0}, {x - pad / 2 - 0.2, 0}});
    }
    if (band) m.line({{-l + 0.6, -t}, {-l + 0.6, t}}); // cathode on pad 1
    return m.done();
}

// Round can seen from above; pad 1 is the "+" of an electrolytic capacitor.
Footprint can(const std::string& id, double diameter, double pitch, double pad, double drill, bool polar) {
    Maker m(id);
    const double r = diameter / 2;
    m.hole("1", -pitch / 2, 0, pad, drill, polar);
    m.hole("2", pitch / 2, 0, pad, drill);
    m.body(-r, -r, r, r, false);
    m.circle(0, 0, r);
    if (polar) {
        const double x = -r - 0.5, y = -r * 0.75;
        m.line({{x - 0.5, y}, {x + 0.5, y}});
        m.line({{x, y - 0.5}, {x, y + 0.5}});
    }
    return m.done();
}

// Aluminium can on a square base, "+" on pad 1.
Footprint smdCan(const std::string& id, double x, double w, double h, double side) {
    Maker m(id);
    m.smd("1", -x, 0, w, h);
    m.smd("2", x, 0, w, h);
    const double a = side / 2, y = h / 2 + 0.3;
    m.body(-a, -a, a, a, false);
    m.line({{-a, -y}, {-a, -a * 0.6}, {-a * 0.6, -a}, {a, -a}, {a, -y}});
    m.line({{-a, y}, {-a, a * 0.6}, {-a * 0.6, a}, {a, a}, {a, y}});
    m.line({{-a - 1.0, -y - 0.5}, {-a - 0.2, -y - 0.5}});
    m.line({{-a - 0.6, -y - 0.9}, {-a - 0.6, -y - 0.1}});
    return m.done();
}

Footprint chip2(const std::string& id, double x, double w, double h, double bodyW, double bodyH, bool band) {
    Maker m(id);
    m.smd("1", -x, 0, w, h);
    m.smd("2", x, 0, w, h);
    m.body(-bodyW / 2, -bodyH / 2, bodyW / 2, bodyH / 2, false);
    const double t = std::max(h, bodyH) / 2 + 0.25, e = x - w / 2 > 0.3 ? x - w / 2 : 0.3;
    m.line({{-e, -t}, {e, -t}});
    m.line({{-e, t}, {e, t}});
    if (band) m.line({{-x - w / 2 - 0.25, -t}, {-x - w / 2 - 0.25, t}});
    return m.done();
}

Footprint led(const std::string& id, double diameter) {
    Maker m(id);
    m.hole("1", -1.27, 0, 1.8, 0.9, true); // cathode, on the flat side
    m.hole("2", 1.27, 0, 1.8, 0.9);
    const double r = diameter / 2 + 0.4, flat = std::acos(-(diameter / 2) / r);
    m.body(-diameter / 2, -r, r, r, false);
    m.circle(0, 0, r, -flat, flat);
    m.line({{r * std::cos(flat), -r * std::sin(flat)}, {r * std::cos(flat), r * std::sin(flat)}});
    return m.done();
}

Footprint dip(const std::string& id, int n, double width) {
    Maker m(id);
    const int side = n / 2;
    const double top = -(side - 1) * 1.27;
    for (int i = 0; i < side; ++i) m.hole(std::to_string(i + 1), -width / 2, top + 2.54 * i, 1.6, 0.8, i == 0);
    for (int i = 0; i < side; ++i) m.hole(std::to_string(side + i + 1), width / 2, -top - 2.54 * i, 1.6, 0.8);
    const double w = width / 2 - 1.05, h = -top + 1.27;
    m.body(-w, -h, w, h, false);
    // Outline with the notch at pin 1.
    m.line({{-1, -h}, {-w, -h}, {-w, h}, {w, h}, {w, -h}, {1, -h}});
    m.circle(0, -h, 1, 0, M_PI);
    return m.done();
}

// `wide`: 7.5 mm, or 5.3 mm with 8 legs.
Footprint soic(const std::string& id, int n, bool wide) {
    Maker m(id);
    const int side = n / 2;
    const double top = -(side - 1) * 0.635;
    const double column = !wide ? 2.475 : n == 8 ? 3.5875 : 4.65, w = !wide ? 1.95 : n == 8 ? 1.625 : 2.05;
    const double half = !wide ? 1.95 : n == 8 ? 2.65 : 3.75;
    for (int i = 0; i < side; ++i) m.smd(std::to_string(i + 1), -column, top + 1.27 * i, w, 0.6);
    for (int i = 0; i < side; ++i) m.smd(std::to_string(side + i + 1), column, -top - 1.27 * i, w, 0.6);
    const double h = -top + (wide ? 0.7 : 0.55);
    m.body(-half, -h, half, h, false);
    m.line({{-half, -h - 0.1}, {half, -h - 0.1}});
    m.line({{-half, h + 0.1}, {half, h + 0.1}});
    m.circle(-column - 0.525, top - 0.75, 0.15);
    return m.done();
}

// A chip on a socket: the holes of the chip, and more room around it.
Footprint socketed(const std::string& id, Footprint chip) {
    chip.id = id;
    const Coord out = mm(1.27) + std::max_element(chip.pads.begin(), chip.pads.end(), [](const Pad& a, const Pad& b) { return a.pos.x < b.pos.x; })->pos.x;
    chip.body.x0 = -out, chip.body.x1 = out;
    chip.courtyard = chip.body.grown(mm(kGap));
    return chip;
}

// Pins or sockets 2.54 mm apart. Two rows count across: 1 2, 3 4, 5 6...
Footprint header(const std::string& id, int n, int rows, bool socket) {
    Maker m(id);
    const double top = -(n / rows - 1) * 1.27, x = (rows - 1) * 1.27, side = x + 1.27;
    for (int i = 0; i < n; ++i) m.hole(std::to_string(i + 1), i % rows ? x : -x, top + 2.54 * (i / rows), 1.7, 1.0, i == 0);
    m.body(-side, top - 1.27, side, -top + 1.27);
    if (socket) // a second line tells it from the pins
        m.line({{-side - 0.3, top + 1.27}, {-side - 0.3, top - 1.57}, {side + 0.3, top - 1.57}, {side + 0.3, top + 1.27}});
    return m.done();
}

// Pins that leave sideways, for a plug at the edge of the board.
Footprint angled(const std::string& id, int n) {
    Maker m(id);
    const double top = -(n - 1) * 1.27;
    for (int i = 0; i < n; ++i) m.hole(std::to_string(i + 1), 0, top + 2.54 * i, 1.7, 1.0, i == 0);
    m.body(-0.4, top - 1.27, 4.1, -top + 1.27, false);
    m.line({{1.5, top - 1.27}, {4.1, top - 1.27}, {4.1, -top + 1.27}, {1.5, -top + 1.27}, {1.5, top - 1.27}});
    m.f.opening = {1, 0};
    return m.done();
}

// JST plugs with a key, seen from above: XH (2.5 mm) and PH (2 mm).
Footprint jst(const std::string& id, int n, bool small) {
    Maker m(id);
    const double pitch = small ? 2.0 : 2.5, left = -(n - 1) * pitch / 2, side = small ? 1.95 : 2.45;
    const double back = small ? -1.7 : -2.35, front = small ? 2.8 : 3.4;
    for (int i = 0; i < n; ++i)
        m.oval(std::to_string(i + 1), left + pitch * i, 0, small ? 1.2 : 1.7, small ? 1.75 : 1.95, small ? 0.75 : 0.95, i == 0);
    m.body(left - side, back, -left + side, front);
    // The openings of the wall where the key of the plug goes.
    const double in = front - 0.7;
    m.line({{left - side + 0.7, in}, {left + 0.5, in}});
    m.line({{-left - 0.5, in}, {-left + side - 0.7, in}});
    return m.done();
}

// DC jack for 5.5 mm plugs (the common DC-005): 1 = the pin in the middle,
// 2 = the sleeve, 3 = contact that opens when the plug goes in.
Footprint dcJack(const std::string& id) {
    Maker m(id);
    m.slot("1", 0, 0, 3.5, 3.5, 1.0, 0, 1.0, true);
    m.slot("2", -6, 0, 3.0, 3.5, 1.0, 0, 1.0);
    m.slot("3", -3, 4.7, 3.5, 3.5, 1.0, 1.0, 0);
    m.body(-13.7, -4.5, 0.8, 4.5, false);
    m.line({{0.8, -2.1}, {0.8, -4.5}, {-13.7, -4.5}, {-13.7, 4.5}, {-5.1, 4.5}});
    m.line({{-0.9, 4.5}, {0.8, 4.5}, {0.8, 2.1}});
    m.line({{-10.2, -4.5}, {-10.2, 4.5}});
    m.f.opening = {-1, 0};
    return m.done();
}

// USB-C with only the power pins (6 contacts). SH: the metal shell.
Footprint usbC(const std::string& id) {
    Maker m(id);
    m.smd("B12", -2.75, -3.18, 0.9, 1.6);
    m.smd("B9", -1.52, -3.18, 0.8, 1.6);
    m.smd("A5", -0.5, -3.18, 0.7, 1.6);
    m.smd("B5", 0.5, -3.18, 0.7, 1.6);
    m.smd("A9", 1.52, -3.18, 0.8, 1.6);
    m.smd("A12", 2.75, -3.18, 0.9, 1.6);
    for (double x : {-4.32, 4.32})
        for (double y : {-3.0, 0.8}) m.slot("SH", x, y, 1.0, 1.7, 0.5, 0, 0.35);
    m.body(-4.47, -3.4, 4.47, 3.4, false);
    m.line({{-4.47, 1.9}, {-4.47, 3.4}, {4.47, 3.4}, {4.47, 1.9}});
    for (double x : {-4.47, 4.47}) m.line({{x, -1.9}, {x, -0.3}});
    m.f.opening = {0, 1};
    return m.done();
}

// 3.5 mm audio jack: tip, ring and sleeve, and the holes of its pegs.
Footprint audioJack(const std::string& id) {
    Maker m(id);
    m.slot("T", 5, -5, 1.2, 2.2, 0.6, 0, 0.4, true);
    m.slot("R", -5, -5, 1.2, 2.2, 0.6, 0, 0.4);
    m.slot("S", 0, 0, 2.2, 1.2, 0.6, 0.4, 0);
    for (double x : {-5.0, 5.0})
        for (double y : {0.0, 2.5}) m.peg(x, y, 1.2);
    m.peg(0, -5, 1.2);
    m.body(-6, -7.7, 6, 6.3, false);
    m.line({{-6, -7.7}, {6, -7.7}, {6, 3.3}, {4.5, 3.3}, {4.5, 4.5}, {3, 4.5}, {3, 6.3}, {-3, 6.3}, {-3, 4.5}, {-4.5, 4.5}, {-4.5, 3.3}, {-6, 3.3}, {-6, -7.7}});
    m.f.opening = {0, 1};
    return m.done();
}

Footprint terminal(const std::string& id, int n) {
    Maker m(id);
    const double left = -(n - 1) * 2.54;
    for (int i = 0; i < n; ++i) m.hole(std::to_string(i + 1), left + 5.08 * i, 0, 2.6, 1.3, i == 0);
    m.body(left - 2.54, -5.2, -left + 2.54, 4.6);
    m.line({{left - 2.54, 3.2}, {-left + 2.54, 3.2}}); // the wires come in on this side
    m.f.opening = {0, 1};
    return m.done();
}

Footprint smallTerminal(const std::string& id, int n) {
    Maker m(id);
    const double left = -(n - 1) * 1.75;
    for (int i = 0; i < n; ++i) m.hole(std::to_string(i + 1), left + 3.5 * i, 0, 2.4, 1.2, i == 0);
    m.body(left - 1.75, -3.1, -left + 1.75, 4.5);
    m.line({{left - 1.75, 3.3}, {-left + 1.75, 3.3}});
    m.f.opening = {0, 1};
    return m.done();
}

// A ready-made board (or any part) with two rows of pins. Numbers go down
// the left row and then down the right one.
Footprint module(const std::string& id, int n, double width) {
    Maker m(id);
    const int side = n / 2;
    const double top = -(side - 1) * 1.27;
    for (int i = 0; i < n; ++i)
        m.hole(std::to_string(i + 1), i < side ? -width / 2 : width / 2, top + 2.54 * (i % side), 1.7, 1.0, i == 0);
    m.body(-width / 2 - 1.27, top - 1.27, width / 2 + 1.27, -top + 1.27);
    m.line({{-width / 2 + 1.27, top - 1.27}, {-width / 2 + 1.27, top + 1.27}, {-width / 2 - 1.27, top + 1.27}});
    return m.done();
}

// Transistor lying on its legs, seen from above: legs 1 and 3 on one side and
// the tab, which is leg 2, on the other.
Footprint powerSmd(const std::string& id, double x, double y, double w, double h, double tabX, double tabW, double tabH, double x0, double x1, double half) {
    Maker m(id);
    m.smd("1", -x, -y, w, h);
    m.smd("2", tabX, 0, tabW, tabH);
    m.smd("3", -x, y, w, h);
    m.body(x0, -half, x1, half, false);
    for (double side : {-1.0, 1.0}) m.line({{x0, side * (y + h / 2 + 0.3)}, {x0, side * (half + 0.15)}, {tabX - tabW / 2 - 0.4, side * (half + 0.15)}});
    return m.done();
}

// Three legs in a row.
Footprint row3(const std::string& id, double pitch, double w, double h, double drill, double x0, double y0, double x1, double y1) {
    Maker m(id);
    for (int i = 0; i < 3; ++i) m.oval(std::to_string(i + 1), (i - 1) * pitch, 0, w, h, drill, i == 0);
    m.body(x0, y0, x1, y1);
    return m.done();
}

// The common potentiometer, a round can of 17 mm with three terminals. Lying
// on the board with the shaft up, or standing with the shaft towards the edge.
Footprint pot16(const std::string& id, bool standing) {
    Maker m(id);
    for (int i = 0; i < 3; ++i) m.hole(std::to_string(i + 1), (i - 1) * 5.0, 0, 2.6, 1.2, i == 0);
    if (standing) {
        m.body(-8.5, -7.0, 8.5, 1.6);
        m.line({{-3.5, 1.6}, {-3.5, 2.6}, {3.5, 2.6}, {3.5, 1.6}});
        m.f.opening = {0, 1};
        return m.done();
    }
    const double cy = -12.5, r = 8.5, half = 1.0; // the terminals come out at the bottom
    m.body(-r, cy - r, r, 1.4, false);
    m.circle(0, cy, r, M_PI / 2 + half, 2.5 * M_PI - half);
    const double x = r * std::sin(half), y = cy + r * std::cos(half);
    m.line({{-x, y}, {-x, -1.8}, {x, -1.8}, {x, y}});
    m.circle(0, cy, 3);
    return m.done();
}

Footprint to92(const std::string& id) {
    // The middle leg is bent out so that the pads are easy to solder.
    Maker m(id);
    for (int i = 0; i < 3; ++i) m.hole(std::to_string(i + 1), (i - 1) * 2.54, 0, 1.6, 0.8, i == 0);
    const double r = 2.6, flat = 1.7; // flat face towards the bottom of the drawing
    const double a = std::asin(flat / r);
    m.body(-r, -r, r, flat, false);
    m.circle(0, 0, r, M_PI - a, 2 * M_PI + a);
    m.line({{-r * std::cos(a), flat}, {r * std::cos(a), flat}});
    return m.done();
}

// Digits: pins 1.. along the bottom, the rest back along the top.
Footprint digits(const std::string& id, int n, double w, double h) {
    Maker m(id);
    const int side = n / 2;
    const double left = -(side - 1) * 1.27;
    for (int i = 0; i < side; ++i) m.hole(std::to_string(i + 1), left + 2.54 * i, 7.62, 1.6, 0.8, i == 0);
    for (int i = 0; i < side; ++i) m.hole(std::to_string(side + i + 1), -left - 2.54 * i, -7.62, 1.6, 0.8);
    m.body(-w / 2, -h / 2, w / 2, h / 2);
    return m.done();
}

// Flat chips with legs `pitch` apart on the four sides of a square body.
Footprint quadFlat(const std::string& id, int count, double body, double pitch = 0.5) {
    Maker m(id);
    const int side = count / 4;
    const double edge = body / 2, thick = pitch > 0.6 ? 0.55 : 0.3;
    for (int i = 0; i < count; ++i) {
        const double along = -(side - 1) * pitch / 2 + pitch * (i % side), far = edge + 0.6625;
        const std::string n = std::to_string(i + 1);
        switch (i / side) {
        case 0: m.smd(n, -far, along, 1.475, thick); break;
        case 1: m.smd(n, along, far, thick, 1.475); break;
        case 2: m.smd(n, far, -along, 1.475, thick); break;
        default: m.smd(n, -along, -far, thick, 1.475); break;
        }
    }
    m.body(-edge, -edge, edge, edge, false);
    const double out = edge + 0.1, in = (side - 1) * pitch / 2 + 0.5;
    for (int sx : {-1, 1})
        for (int sy : {-1, 1}) m.line({{sx * out, sy * in}, {sx * out, sy * out}, {sx * in, sy * out}});
    m.circle(-edge - 1.2, -edge + 0.1, 0.2);
    return m.done();
}

// ESP32 modules: 1.5 x 0.9 mm pads on the edges and a ground pad under it.
// `antenna` is the part of the body above the pads: no copper there.
Footprint wroom(const std::string& id, int side, double top, double pitch, int bottom, double bottomY, double bodyTop,
                double bodyBottom, Pt heat, double heatSize) {
    Maker m(id);
    int n = 0;
    for (int i = 0; i < side; ++i) m.smd(std::to_string(++n), -8.75, top + pitch * i, 1.5, 0.9);
    for (int i = 0; i < bottom; ++i) m.smd(std::to_string(++n), (i - (bottom - 1) / 2.0) * pitch, bottomY, 0.9, 1.5);
    for (int i = side - 1; i >= 0; --i) m.smd(std::to_string(++n), 8.75, top + pitch * i, 1.5, 0.9);
    m.smd(std::to_string(n + 1), toMm(heat.x), toMm(heat.y), heatSize, heatSize);
    m.body(-9, bodyTop, 9, bodyBottom, false);
    m.line({{-9, top - 0.8}, {-9, bodyTop}, {9, bodyTop}, {9, top - 0.8}});
    m.line({{-9, top - 0.8}, {9, top - 0.8}}); // below the antenna
    m.f.antenna = {mm(-9), mm(bodyTop), mm(9), mm(top - 0.8)};
    return m.done();
}

Footprint crystalCan(const std::string& id) {
    Maker m(id);
    m.hole("1", -2.44, 0, 1.6, 0.8);
    m.hole("2", 2.44, 0, 1.6, 0.8);
    m.body(-5.55, -2.35, 5.55, 2.35);
    return m.done();
}

} // namespace

std::vector<std::string> Footprint::padNumbers() const {
    std::vector<std::string> out;
    for (const Pad& p : pads)
        if (!p.number.empty() && std::find(out.begin(), out.end(), p.number) == out.end()) out.push_back(p.number);
    return out;
}

namespace {
using Fixed = std::map<std::string, std::function<Footprint(const std::string&)>>;
const Fixed& fixed() {
    static const Fixed table{
        {"R-AXIAL", [](const std::string& id) { return axial(id, 10.16, 6.3, 2.5, 1.6, 0.8, false); }},
        {"R-AXIAL-S", [](const std::string& id) { return axial(id, 7.62, 3.6, 1.6, 1.4, 0.7, false); }},
        {"R-AXIAL-L", [](const std::string& id) { return axial(id, 15.24, 9.9, 3.6, 2.4, 1.2, false); }},
        {"R-POWER", [](const std::string& id) { return axial(id, 25.4, 20.0, 6.4, 2.4, 1.2, false); }},
        {"R-0603", [](const std::string& id) { return chip2(id, 0.825, 0.8, 0.95, 1.6, 0.8, false); }},
        {"R-2512", [](const std::string& id) { return chip2(id, 2.9625, 1.225, 3.35, 6.3, 3.2, false); }},
        {"C-DISC-L",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -2.5, 0, 2.0, 1.0);
             m.hole("2", 2.5, 0, 2.0, 1.0);
             m.body(-3.75, -2.0, 3.75, 2.0);
             return m.done();
         }},
        // Crystals in the can with two legs, 4.88 mm apart: the tall one and the low one.
        {"HC49", [](const std::string& id) { return crystalCan(id); }},
        {"HC49-S", [](const std::string& id) { return crystalCan(id); }},
        {"C-MLCC",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -1.27, 0, 1.4, 0.7);
             m.hole("2", 1.27, 0, 1.4, 0.7);
             m.body(-2.2, -1.3, 2.2, 1.3);
             return m.done();
         }},
        {"CP-13", [](const std::string& id) { return can(id, 13, 5, 2.4, 1.2, true); }},
        {"CP-16", [](const std::string& id) { return can(id, 16, 7.5, 2.4, 1.2, true); }},
        {"CP-SMD-6.3", [](const std::string& id) { return smdCan(id, 2.8, 3.5, 1.6, 6.6); }},
        {"CP-SMD-10", [](const std::string& id) { return smdCan(id, 4.0, 4.0, 2.5, 10.3); }},
        // Tantalum: a drop with legs and two sizes of box, "+" on pad 1.
        {"TANT-5", [](const std::string& id) { return can(id, 5, 2.5, 1.6, 0.8, true); }},
        {"TANT-A", [](const std::string& id) { return chip2(id, 1.3525, 1.415, 1.39, 3.2, 1.6, true); }},
        {"TANT-B", [](const std::string& id) { return chip2(id, 1.54, 1.34, 2.39, 3.5, 2.8, true); }},
        // Ring standing on its edge.
        {"L-TOROID",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -2.65, 0, 1.6, 0.8);
             m.hole("2", 2.65, 0, 1.6, 0.8);
             m.body(-2.8, -7, 2.8, 7);
             return m.done();
         }},
        {"L-SMD-7", [](const std::string& id) { return chip2(id, 3.2, 1.5, 2.2, 7.3, 7.3, false); }},
        {"L-SMD-12", [](const std::string& id) { return chip2(id, 4.95, 2.9, 5.4, 12.4, 12.4, false); }},
        {"DO-201", [](const std::string& id) { return axial(id, 15.24, 9.0, 5.2, 3.2, 1.6, true); }},
        {"SMA", [](const std::string& id) { return chip2(id, 2.0, 2.5, 1.8, 4.6, 2.7, true); }},
        {"SMB", [](const std::string& id) { return chip2(id, 2.15, 2.5, 2.3, 4.6, 3.7, true); }},
        {"MINIMELF", [](const std::string& id) { return chip2(id, 1.75, 1.3, 1.7, 3.4, 1.6, true); }},
        {"LED-8", [](const std::string& id) { return led(id, 8); }},
        {"LED-10", [](const std::string& id) { return led(id, 10); }},
        {"LED-RECT",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -1.27, 0, 1.8, 0.9, true);
             m.hole("2", 1.27, 0, 1.8, 0.9);
             m.body(-2.5, -1.1, 2.5, 1.1);
             m.line({{-2.8, -1.1}, {-2.8, 1.1}}); // cathode
             return m.done();
         }},
        {"LED-1206", [](const std::string& id) { return chip2(id, 1.4, 1.25, 1.75, 3.2, 1.6, true); }},
        {"LED-3020", [](const std::string& id) { return chip2(id, 1.425, 1.55, 2.2, 3.0, 2.0, true); }},
        // Metal back towards the top of the drawing.
        {"TO-126", [](const std::string& id) { return row3(id, 2.28, 1.71, 1.8, 1.0, -4.0, -2.0, 4.0, 1.25); }},
        {"TO-247", [](const std::string& id) { return row3(id, 5.45, 2.5, 4.5, 1.5, -7.95, -2.33, 7.95, 2.7); }},
        // Lying on its tab, with a hole for the screw.
        {"TO-220-H",
         [](const std::string& id) {
             Maker m(id);
             for (int i = 0; i < 3; ++i) m.oval(std::to_string(i + 1), (i - 1) * 2.54, 0, 1.905, 2.0, 1.1, i == 0);
             m.peg(0, -16.66, 3.5);
             m.body(-5, -19.46, 5, -3.8);
             m.line({{-5, -13.06}, {5, -13.06}});
             return m.done();
         }},
        // Metal can with two screws, which carry the third contact.
        {"TO-3",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -1.8, -5.46, 2.6, 1.3, true);
             m.hole("2", -1.8, 5.46, 2.6, 1.3);
             for (double x : {-15.1, 15.1}) m.hole("3", x, 0, 6.35, 4.0);
             m.body(-19.9, -12.9, 19.9, 12.9, false);
             m.circle(0, 0, 12.9, 0.95, M_PI - 0.95);
             m.circle(0, 0, 12.9, M_PI + 0.95, 2 * M_PI - 0.95);
             return m.done();
         }},
        {"TO-252", [](const std::string& id) { return powerSmd(id, 5.04, 2.28, 2.2, 1.2, 1.26, 6.4, 5.8, -3.0, 4.11, 3.3); }},
        {"TO-263", [](const std::string& id) { return powerSmd(id, 7.65, 2.54, 4.6, 1.1, 1.5, 9.4, 10.8, -4.1, 5.63, 5.15); }},
        {"SOT-89",
         [](const std::string& id) {
             Maker m(id);
             m.smd("1", -1.95, -1.5, 1.3, 0.9);
             m.smd("2", -0.6, 0, 4.0, 0.9);
             m.smd("3", -1.95, 1.5, 1.3, 0.9);
             m.body(-1.25, -2.25, 1.25, 2.25, false);
             m.line({{-1.25, -2.4}, {1.25, -2.4}, {1.25, -0.8}});
             m.line({{-1.25, 2.4}, {1.25, 2.4}, {1.25, 0.8}});
             return m.done();
         }},
        {"SOT-23-5",
         [](const std::string& id) {
             Maker m(id);
             for (int i = 0; i < 3; ++i) m.smd(std::to_string(i + 1), -1.1375, -0.95 + 0.95 * i, 1.325, 0.6);
             m.smd("4", 1.1375, 0.95, 1.325, 0.6);
             m.smd("5", 1.1375, -0.95, 1.325, 0.6);
             m.body(-0.8, -1.45, 0.8, 1.45, false);
             m.line({{-0.8, -1.6}, {0.8, -1.6}});
             m.line({{-0.8, 1.6}, {0.8, 1.6}});
             m.circle(-1.6, -1.6, 0.12);
             return m.done();
         }},
        // Rectifier bridges: "+" is pad 1 in all of them.
        {"GBU",
         [](const std::string& id) {
             Maker m(id);
             for (int i = 0; i < 4; ++i) m.hole(std::to_string(i + 1), -7.62 + 5.08 * i, 0, 3.2, 1.6, i == 0);
             m.body(-11.05, -1.2, 11.05, 2.3);
             return m.done();
         }},
        {"BR-ROUND",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -2.5, -2.5, 2.0, 1.0, true);
             m.hole("2", -2.5, 2.5, 2.0, 1.0);
             m.hole("3", 2.5, 2.5, 2.0, 1.0);
             m.hole("4", 2.5, -2.5, 2.0, 1.0);
             m.body(-4.6, -4.6, 4.6, 4.6, false);
             m.circle(0, 0, 4.6);
             return m.done();
         }},
        {"BR-DIP",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -3.81, -2.54, 1.6, 0.8, true);
             m.hole("2", -3.81, 2.54, 1.6, 0.8);
             m.hole("3", 3.81, 2.54, 1.6, 0.8);
             m.hole("4", 3.81, -2.54, 1.6, 0.8);
             m.body(-3.175, -4.2, 3.175, 4.2, false);
             m.line({{-2.7, -4.2}, {2.7, -4.2}, {2.7, 4.2}, {-2.7, 4.2}, {-2.7, -4.2}});
             return m.done();
         }},
        // The same holes as BUTTON-6, with a long stem.
        {"BUTTON-6L", [](const std::string& id) {
             Footprint f = *makeFootprint("BUTTON-6");
             f.id = id;
             return f;
         }},
        {"BUTTON-SMD",
         [](const std::string& id) {
             Maker m(id);
             for (int row = 0; row < 2; ++row)
                 for (double x : {-3.975, 3.975}) m.smd(row ? "2" : "1", x, row * 4.5 - 2.25, 1.55, 1.3);
             m.body(-3, -3.3, 3, 3.3, false);
             m.line({{-3.1, -3.45}, {3.1, -3.45}});
             m.line({{-3.1, 3.45}, {3.1, 3.45}});
             m.circle(0, 0, 1.7);
             return m.done();
         }},
        // One key of a DIP switch.
        {"SWITCH-DIP",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -3.81, 0, 1.6, 0.8, true);
             m.hole("2", 3.81, 0, 1.6, 0.8);
             m.body(-4.89, -2.36, 4.89, 2.36);
             return m.done();
         }},
        // Holders: "+" is pad 1.
        {"BAT-2032",
         [](const std::string& id) {
             Maker m(id);
             m.smd("1", -10.985, 0, 1.27, 5.08);
             m.smd("1", 10.985, 0, 1.27, 5.08);
             m.f.pads.push_back({"2", {0, 0}, mm(17.8), mm(17.8), Pad::Form::Oval, 0, true, {}});
             m.body(-10.63, -7.6, 10.63, 7.6, false);
             m.line({{-10.63, -3.0}, {-10.63, -7.6}, {10.63, -7.6}, {10.63, -3.0}});
             m.line({{-10.63, 3.0}, {-10.63, 7.6}, {10.63, 7.6}, {10.63, 3.0}});
             return m.done();
         }},
        {"BAT-AAA",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -22.35, 0, 2.0, 1.02, true);
             m.hole("2", 22.35, 0, 2.0, 1.02);
             m.body(-25, -6.5, 25, 6.5);
             return m.done();
         }},
        {"BAT-18650",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -36.45, 0, 3.0, 1.57, true);
             m.hole("2", 36.45, 0, 3.0, 1.57);
             for (double x : {-28.0, 27.61}) m.peg(x, 0, 3.2);
             m.body(-38.85, -10.45, 38.85, 10.45);
             return m.done();
         }},
        // Transformer in a box (EI30): mains on 1 and 5, output on 7 and 9.
        {"TRAFO-EI30",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -10, -10, 2.3, 1.3, true);
             m.hole("5", 10, -10, 2.3, 1.3);
             m.hole("7", 5, 10, 2.3, 1.3);
             m.hole("9", -5, 10, 2.3, 1.3);
             m.body(-16.3, -13.8, 16.3, 13.8);
             return m.done();
         }},
        {"TQFP-32", [](const std::string& id) { return quadFlat(id, 32, 7.0, 0.8); }},
        {"TQFP-44", [](const std::string& id) { return quadFlat(id, 44, 10.0, 0.8); }},
        {"R-0805", [](const std::string& id) { return chip2(id, 0.9125, 1.025, 1.4, 2.0, 1.25, false); }},
        {"R-1206", [](const std::string& id) { return chip2(id, 1.4625, 1.125, 1.75, 3.2, 1.6, false); }},
        {"C-DISC",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -2.5, 0, 1.6, 0.8);
             m.hole("2", 2.5, 0, 1.6, 0.8);
             m.body(-2.5, -1.25, 2.5, 1.25, false);
             m.line({{-1.5, -1.25}, {1.5, -1.25}});
             m.line({{-1.5, 1.25}, {1.5, 1.25}});
             return m.done();
         }},
        {"CP-5", [](const std::string& id) { return can(id, 5, 2, 1.6, 0.8, true); }},
        {"CP-6.3", [](const std::string& id) { return can(id, 6.3, 2.5, 1.6, 0.8, true); }},
        {"CP-8", [](const std::string& id) { return can(id, 8, 3.5, 1.6, 0.8, true); }},
        {"CP-10", [](const std::string& id) { return can(id, 10, 5, 2.0, 1.0, true); }},
        {"L-RADIAL", [](const std::string& id) { return can(id, 8.7, 5, 2.6, 1.3, false); }},
        {"DO-35", [](const std::string& id) { return axial(id, 7.62, 4.0, 2.0, 1.6, 0.8, true); }},
        {"DO-41", [](const std::string& id) { return axial(id, 10.16, 5.2, 2.7, 2.2, 1.1, true); }},
        {"SOD-123", [](const std::string& id) { return chip2(id, 1.65, 0.9, 1.2, 2.7, 1.6, true); }},
        {"LED-5", [](const std::string& id) { return led(id, 5); }},
        {"LED-3", [](const std::string& id) { return led(id, 3); }},
        {"LED-0805", [](const std::string& id) { return chip2(id, 0.9375, 0.975, 1.4, 2.0, 1.25, true); }},
        {"TO-92", to92},
        // Metal tab towards the top of the drawing.
        {"TO-220",
         [](const std::string& id) {
             Footprint f = row3(id, 2.54, 1.905, 2.0, 1.1, -5.0, -3.15, 5.0, 1.25);
             f.silk.push_back({{mm(-5), mm(-1.9)}, {mm(5), mm(-1.9)}});
             return f;
         }},
        {"SOT-23",
         [](const std::string& id) {
             Maker m(id);
             m.smd("1", -0.9375, -0.95, 1.475, 0.6);
             m.smd("2", -0.9375, 0.95, 1.475, 0.6);
             m.smd("3", 0.9375, 0, 1.475, 0.6);
             m.body(-0.65, -1.45, 0.65, 1.45, false);
             m.line({{-0.65, -1.6}, {0.65, -1.6}, {0.65, -0.6}});
             m.line({{-0.65, 1.6}, {0.65, 1.6}, {0.65, 0.6}});
             return m.done();
         }},
        {"SOT-223",
         [](const std::string& id) {
             Maker m(id);
             for (int i = 0; i < 3; ++i) m.smd(std::to_string(i + 1), -3.15, -2.3 + 2.3 * i, 2.0, 1.5);
             m.smd("2", 3.15, 0, 2.0, 3.8); // the tab is pin 2
             m.body(-1.75, -3.25, 1.75, 3.25, false);
             m.line({{-1.75, -3.35}, {1.75, -3.35}, {1.75, -2.2}});
             m.line({{-1.75, 3.35}, {1.75, 3.35}, {1.75, 2.2}});
             return m.done();
         }},
        {"KBP",
         [](const std::string& id) {
             Maker m(id);
             for (int i = 0; i < 4; ++i) m.hole(std::to_string(i + 1), -5.775 + 3.85 * i, 0, 2.2, 1.2, i == 0);
             m.body(-7.4, -2.2, 7.4, 2.2);
             return m.done();
         }},
        {"BUTTON-6",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -3.25, -2.25, 2.0, 1.1, true); // the legs of each row are one contact
             m.hole("1", 3.25, -2.25, 2.0, 1.1);
             m.hole("2", -3.25, 2.25, 2.0, 1.1);
             m.hole("2", 3.25, 2.25, 2.0, 1.1);
             m.body(-3, -3, 3, 3, false);
             m.line({{-1.9, -3.1}, {1.9, -3.1}});
             m.line({{-1.9, 3.1}, {1.9, 3.1}});
             m.circle(0, 0, 1.7);
             return m.done();
         }},
        {"SLIDE", [](const std::string& id) { return row3(id, 2.54, 1.7, 1.7, 1.0, -4.3, -2.15, 4.3, 2.15); }},
        {"POT-3296", [](const std::string& id) { return row3(id, 2.54, 1.5, 1.5, 0.8, -4.8, -2.4, 4.8, 2.4); }},
        {"POT-16", [](const std::string& id) { return pot16(id, false); }},
        {"POT-16H", [](const std::string& id) { return pot16(id, true); }},
        // Small one for boards, held by two metal tabs.
        {"POT-9",
         [](const std::string& id) {
             Maker m(id);
             for (int i = 0; i < 3; ++i) m.hole(std::to_string(i + 1), (i - 1) * 2.5, 0, 1.8, 1.0, i == 0);
             for (double x : {-4.4, 4.4}) m.slot("MP", x, -7, 3.0, 4.0, 1.8, 0, 0.15);
             m.body(-4.9, -13, 4.9, -1, false);
             m.line({{-4.9, -9.4}, {-4.9, -13}, {4.9, -13}, {4.9, -9.4}});
             m.line({{-4.9, -4.6}, {-4.9, -1.2}, {4.9, -1.2}, {4.9, -4.6}});
             m.circle(0, -7.5, 3);
             return m.done();
         }},
        // Slider with 45 mm of travel; pad 2 is the wiper.
        {"POT-SLIDE",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -29.25, 0, 1.75, 1.2, true);
             m.hole("2", -29.25, 3.5, 1.75, 1.2);
             m.hole("3", 29.25, 0, 1.75, 1.2);
             for (double x : {-1.0, 1.0}) m.hole("MP", x * 25.1, 5.95, 2.7, 1.7), m.hole("MP", x * 23.9, -2.45, 2.7, 1.7);
             m.body(-30.2, -2.75, 30.2, 6.25, false);
             m.line({{-30.4, -2.95}, {-25.6, -2.95}});
             m.line({{-22.2, -2.95}, {22.2, -2.95}});
             m.line({{25.6, -2.95}, {30.4, -2.95}, {30.4, 6.45}, {26.8, 6.45}});
             m.line({{23.4, 6.45}, {-23.4, 6.45}});
             m.line({{-26.8, 6.45}, {-30.4, 6.45}, {-30.4, -2.95}});
             m.line({{-23, 1.0}, {23, 1.0}, {23, 2.5}, {-23, 2.5}, {-23, 1.0}});
             return m.done();
         }},
        // Small round trimmer, set with a screwdriver from above.
        {"TRIM-6",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -2.5, -2.5, 1.6, 1.0, true);
             m.hole("2", 0, 2.5, 1.6, 1.0);
             m.hole("3", 2.5, -2.5, 1.6, 1.0);
             m.body(-3.3, -3.6, 3.3, 3.4, false);
             m.circle(0, 0, 3.3, -0.55, 1.2);
             m.circle(0, 0, 3.3, M_PI - 1.2, M_PI + 0.55);
             m.line({{-1.4, -3.6}, {1.4, -3.6}});
             return m.done();
         }},
        // Square trimmer of one turn (3386P).
        {"TRIM-3386",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -2.54, 0, 1.5, 0.8, true);
             m.hole("2", 0, -2.54, 1.5, 0.8);
             m.hole("3", 2.54, 0, 1.5, 0.8);
             m.body(-4.77, -4.77, 4.77, 4.77);
             return m.done();
         }},
        // Film capacitor in a plastic box.
        {"C-FILM",
         [](const std::string& id) {
             Maker m(id);
             m.hole("1", -2.5, 0, 1.6, 0.8);
             m.hole("2", 2.5, 0, 1.6, 0.8);
             m.body(-3.6, -1.25, 3.6, 1.25);
             return m.done();
         }},
        // Large push button with a coloured cap.
        {"BUTTON-12",
         [](const std::string& id) {
             Maker m(id);
             for (int row = 0; row < 2; ++row)
                 for (double x : {-6.25, 6.25}) m.oval(row ? "2" : "1", x, row * 5 - 2.5, 3.0, 1.9, 1.3, !row && x < 0);
             m.body(-6, -6, 6, 6, false);
             for (double y : {-1.0, 1.0}) m.line({{-6.1, y * 3.8}, {-6.1, y * 6.1}, {6.1, y * 6.1}, {6.1, y * 3.8}});
             m.circle(0, 0, 4.8);
             return m.done();
         }},
        // Lever switch (MTS-102), the common contact in the middle.
        {"TOGGLE", [](const std::string& id) { return row3(id, 4.7, 2.8, 2.8, 1.8, -6.6, -3.95, 6.6, 3.95); }},
        {"SEG7", [](const std::string& id) { return digits(id, 10, 12.7, 19.0); }},
        {"SEG7X4", [](const std::string& id) { return digits(id, 12, 50.3, 19.0); }},
        {"TQFP-100", [](const std::string& id) { return quadFlat(id, 100, 14.0); }},
        {"LQFP-48", [](const std::string& id) { return quadFlat(id, 48, 7.0); }},
        {"WROOM-32",
         [](const std::string& id) { return wroom(id, 14, -8.255, 1.27, 10, 9.51, -15.75, 9.75, {mm(-0.68), mm(-0.91)}, 4.2); }},
        {"WROOM-S3",
         [](const std::string& id) { return wroom(id, 14, -5.26, 1.27, 12, 12.5, -12.75, 12.75, {mm(-1.5), mm(2.46)}, 3.9); }},
        {"WROOM-C3",
         [](const std::string& id) { return wroom(id, 9, -6.0, 1.5, 0, 0, -13.1, 6.9, {mm(0.96), mm(0.2)}, 2.9); }},
        {"JACK-DC", dcJack},
        {"JACK-P2", audioJack},
        {"USB-C", usbC},
        {"HOLE-3.2",
         [](const std::string& id) {
             Maker m(id);
             m.f.pads.push_back({"", {0, 0}, mm(3.2), mm(3.2), Pad::Form::Oval, mm(3.2), false, {}});
             m.body(-3, -3, 3, 3, false); // room for the head of an M3 screw
             m.circle(0, 0, 3);
             return m.done();
         }},
    };
    return table;
}
} // namespace

const std::vector<std::string>& fixedFootprints() {
    static const std::vector<std::string> ids = [] {
        std::vector<std::string> v;
        for (const auto& [id, make] : fixed()) v.push_back(id);
        return v;
    }();
    return ids;
}

void centerFootprint(Footprint& f) {
    std::optional<Box> all;
    for (const Pad& p : f.pads)
        if (p.plated) {
            const Box here{p.pos.x, p.pos.y, p.pos.x, p.pos.y};
            all = all ? all->united(here) : here;
        }
    if (!all) return;
    const Pt c = all->center();
    auto box = [&](Box& b) { b = {b.x0 - c.x, b.y0 - c.y, b.x1 - c.x, b.y1 - c.y}; };
    for (Pad& p : f.pads) p.pos = p.pos - c;
    for (auto& l : f.silk)
        for (Pt& p : l) p = p - c;
    if (f.hasAntenna()) box(f.antenna);
    box(f.body);
    box(f.courtyard);
}

namespace {
std::mutex g_ownMutex;
std::map<std::string, Footprint>& own() {
    static std::map<std::string, Footprint> all;
    return all;
}
} // namespace

std::string registerFootprint(Footprint f) {
    centerFootprint(f);
    unsigned long long code = 14695981039346656037ull; // FNV-1a
    for (unsigned char c : writeKicadFootprint(f)) code = (code ^ c) * 1099511628211ull;
    char id[24];
    std::snprintf(id, sizeof id, "@%016llx", code);
    f.id = id;
    const std::lock_guard<std::mutex> lock(g_ownMutex);
    own().emplace(id, std::move(f));
    return id;
}

std::optional<Footprint> makeFootprint(const std::string& id) {
    if (isOwnFootprint(id)) {
        const std::lock_guard<std::mutex> lock(g_ownMutex);
        const auto it = own().find(id);
        return it == own().end() ? std::nullopt : std::optional(it->second);
    }
    if (const auto it = fixed().find(id); it != fixed().end()) return it->second(id);
    auto dash = id.find('-');
    if (dash == std::string::npos) return std::nullopt;
    std::string family = id.substr(0, dash);
    if (family == "JST") { // "JST-XH-4"
        dash = id.find('-', dash + 1);
        if (dash == std::string::npos) return std::nullopt;
        family = id.substr(0, dash);
    }
    char* end = nullptr;
    const long n = std::strtol(id.c_str() + dash + 1, &end, 10);
    const std::string rest = end;
    if (n < 1 || n > 100) return std::nullopt;
    if ((family == "HEADER" || family == "SOCKET") && rest.empty() && n <= 40) return header(id, int(n), 1, family == "SOCKET");
    if ((family == "HEADER2" || family == "SOCKET2") && rest.empty() && n >= 4 && n <= 80 && n % 2 == 0) return header(id, int(n), 2, family == "SOCKET2");
    if ((family == "JST-XH" || family == "JST-PH") && rest.empty() && n >= 2 && n <= 16) return jst(id, int(n), family == "JST-PH");
    if (family == "HEADERA" && rest.empty() && n <= 40) return angled(id, int(n));
    if (family == "TERMINAL35" && rest.empty() && n >= 2 && n <= 12) return smallTerminal(id, int(n));
    if (family == "TERMINAL" && rest.empty() && n >= 2 && n <= 12) return terminal(id, int(n));
    if (n % 2 || n < 4) return std::nullopt;
    if (family == "DIP" && n <= 64 && (rest.empty() || rest == "W")) return dip(id, int(n), n > 28 || rest == "W" ? 15.24 : 7.62);
    if (family == "DIP" && n >= 6 && n <= 40 && (rest == "S" || rest == "WS")) return socketed(id, *makeFootprint(id.substr(0, id.size() - 1)));
    if (family == "SOIC" && ((n <= 16 && rest.empty()) || (rest == "W" && n >= 8 && n <= 28))) return soic(id, int(n), rest == "W");
    if (family == "MODULE" && rest.size() > 1 && rest[0] == '-') {
        // Written by hand: strtod would follow the language of the system.
        const std::string text = rest.substr(1);
        double width = 0, scale = 0;
        for (char c : text) {
            if (c == '.' && scale == 0) scale = 0.1;
            else if (c < '0' || c > '9') return std::nullopt;
            else if (scale == 0) width = width * 10 + (c - '0');
            else width += (c - '0') * scale, scale /= 10;
        }
        if (width >= 5 && width <= 100) return module(id, int(n), width);
    }
    return std::nullopt;
}

} // namespace simc::pcb

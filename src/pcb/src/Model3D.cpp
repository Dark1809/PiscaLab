// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/Model3D.h"

#include "simc/pcb/BoardShape.h"

#include "Solid.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace simc::pcb {

namespace {

constexpr std::uint32_t kBlack = 0x26282b, kTin = 0xc9cdd2, kGold = 0xd9b04a, kPrint = 0xdfe3e6;
constexpr double kBelow = kBoardThickness + 1.3; // how far a leg goes, tip included

Vec3 v(double x, double y, double z) { return {float(x), float(y), float(z)}; }

std::string withPoint(double value, char point) { // 4.7 -> "4R7"
    const int tenths = int(std::lround(value * 10));
    return std::to_string(tenths / 10) + point + std::to_string(tenths % 10);
}

struct PartMaker {
    Solid s;
    const BoardPart& part;
    const Footprint& f;
    const PartLook& look;
    double x0, y0, x1, y1; // body
    std::string mark;

    PartMaker(const BoardPart& p, const PartLook& l)
        : part(p), f(footprintOf(p)), look(l), x0(toMm(f.body.x0)), y0(toMm(f.body.y0)), x1(toMm(f.body.x1)), y1(toMm(f.body.y1)),
          mark(l.mark.empty() ? p.reference : l.mark) {}

    double px(std::size_t i) const { return toMm(f.pads[i].pos.x); }
    double py(std::size_t i) const { return toMm(f.pads[i].pos.y); }
    static double legRadius(const Pad& p) { return std::max(0.2, toMm(p.drill) * 0.34); }

    // Straight legs from the holes up to `top`.
    void legs(double top, std::uint32_t colour = kTin) {
        s.paint(colour, Surface::Metal);
        for (const Pad& p : f.pads)
            if (p.drill && p.plated) s.wire({v(toMm(p.pos.x), toMm(p.pos.y), -kBelow), v(toMm(p.pos.x), toMm(p.pos.y), top)}, legRadius(p));
    }
    void printTop(double z, double height, bool alongY, std::uint32_t colour = kPrint) {
        s.paint(colour);
        const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        if (alongY) s.text(mark, v(cx, cy, z), {0, -1, 0}, {1, 0, 0}, height, (y1 - y0) * 0.8);
        else s.text(mark, v(cx, cy, z), {1, 0, 0}, {0, 1, 0}, height, (x1 - x0) * 0.85);
    }

    // --- two legs, lying down

    void lead(double z, double bodyHalf) {
        const double x = std::fabs(px(0)), r = legRadius(f.pads[0]);
        s.paint(kTin, Surface::Metal);
        for (int side : {-1, 1})
            s.wire({v(side * x, 0, -kBelow), v(side * x, 0, z - 0.6), v(side * (x - 0.18), 0, z - 0.18), v(side * (x - 0.6), 0, z), v(side * (bodyHalf - 0.2), 0, z)}, r);
    }
    void resistor() {
        const double l = x1, r = y1, z = r + 0.1, wide = l / 3.15, k = std::min(1.0, wide);
        lead(z, l);
        const bool coil = part.kind == "inductor";
        const std::uint32_t coat = coil ? 0x5f9c86 : 0xd9bd8b;
        const auto bands = coil || !look.value ? std::vector<std::uint32_t>{} : resistorBands(*look.value);
        const double waist = r * 0.82, cap = l * 0.36;
        s.paint(coat, Surface::Plastic);
        s.lathe(v(-l, 0, z), {1, 0, 0},
                {{0, 0}, {r * 0.6, 0.05}, {r * 0.93, 0.35 * k}, {r, 0.8 * k}, {r, cap * 0.8}, {waist, cap * 1.1}, {waist, 2 * l - cap * 1.1}, {r, 2 * l - cap * 0.8}, {r, 2 * l - 0.8 * k}, {r * 0.93, 2 * l - 0.35 * k}, {r * 0.6, 2 * l - 0.05}, {0, 2 * l}});
        for (std::size_t i = 0; i < bands.size(); ++i) {
            // The first on one cap, the tolerance on the other, the rest between.
            const bool first = i == 0, last = i + 1 == bands.size();
            const double from = cap * 1.15, room = 2 * l - 2 * from, step = room / double(bands.size() - 2);
            const double at = first ? 1.35 * wide : last ? 2 * l - 1.35 * wide : from + step * (double(i) - 0.5);
            const double br = (first || last ? r : waist) + 0.03;
            s.paint(bands[i], bands[i] == 0xc9a13b || bands[i] == 0xb9bec4 ? Surface::Metal : Surface::Plastic);
            s.lathe(v(-l + at - 0.27 * wide, 0, z), {1, 0, 0}, {{waist * 0.9, 0}, {br, 0}, {br, 0.54 * wide}, {waist * 0.9, 0.54 * wide}});
        }
    }
    void diode(bool glass) {
        const double l = x1, r = y1, z = r + 0.1;
        lead(z, l);
        s.paint(glass ? 0xc9692f : kBlack, Surface::Plastic);
        const double e = glass ? 0.45 : 0.12;
        s.lathe(v(-l, 0, z), {1, 0, 0}, {{0, 0}, {r - e, 0}, {r, e}, {r, 2 * l - e}, {r - e, 2 * l}, {0, 2 * l}});
        s.paint(glass ? 0x1d1d1f : 0xc4c8cc, Surface::Plastic); // cathode on pad 1
        s.lathe(v(-l + 0.55, 0, z), {1, 0, 0}, {{r * 0.9, 0}, {r + 0.02, 0}, {r + 0.02, 0.75}, {r * 0.9, 0.75}});
    }

    // --- round and standing

    void disc() {
        const bool large = x1 > 3; // the blue ones for high voltage
        const double r = large ? 3.7 : 2.6, half = large ? 1.8 : 1.15, z = 1.2 + r;
        s.paint(kTin, Surface::Metal);
        for (int side : {-1, 1}) s.wire({v(side * 2.5, 0, -kBelow), v(side * 2.5, 0, 0.7), v(side * (large ? 2.1 : 1.5), 0, 2.4)}, legRadius(f.pads[0]));
        s.paint(large ? 0x2f6fb8 : 0xc9813f, Surface::Plastic);
        std::vector<Solid::Ring> rings;
        for (int i = 0; i <= 8; ++i) {
            const double a = M_PI * i / 8;
            rings.push_back({i % 8 ? r - 0.6 + 0.6 * std::sin(a) : 0, half * (1 - std::cos(a))});
        }
        rings[1].r = rings[7].r = r * 0.72;
        s.lathe(v(0, -half, z), {0, 1, 0}, rings, 28);
        if (look.value) {
            s.paint(large ? 0xe8edf5 : 0x3a2412);
            s.text(capacitorCode(*look.value), v(0, large ? half + 0.03 : half * (1 + std::cos(M_PI / 8)) - half + 0.06, z), {1, 0, 0}, {0, 0, -1}, 1.4, 3);
        }
    }
    // The metal can of a crystal, on its wider base.
    void crystal(double high) {
        legs(0.4);
        s.paint(0xb8bdc2, Surface::Metal);
        const auto oval = [&](double half, double deep, double z0, double z1) {
            s.block(-half + deep, -deep, z0, half - deep, deep, z1, 0);
            for (int side : {-1, 1}) s.lathe(v(side * (half - deep), 0, z0), {0, 0, 1}, {{0, 0}, {deep, 0}, {deep, z1 - z0}, {0, z1 - z0}}, 24);
        };
        oval(5.5, 2.3, 0.3, 0.8);
        oval(5.05, 1.9, 0.8, 0.3 + high);
        if (look.value) {
            s.paint(0x3a4048);
            std::string text = std::to_string(*look.value / 1e6).substr(0, 6);
            s.text(text, v(0, 0, 0.33 + high), {1, 0, 0}, {0, 1, 0}, 1.5, 7);
        }
    }
    void electrolytic() {
        const double r = x1, h = r < 4 ? 11 : r < 4.5 ? 11.5 : r < 6 ? 12.5 : r < 7 ? 20 : 25, z = 0.2;
        legs(z);
        s.paint(0x23324f, Surface::Plastic);
        s.lathe(v(0, 0, z), {0, 0, 1}, {{0, 0}, {r - 0.2, 0}, {r, 0.2}, {r, 1.2}, {r - 0.25, 1.5}, {r, 1.8}, {r, h - 0.3}, {r - 0.4, h}, {r - 0.6, h}}, 32);
        s.paint(0xb9bec4, Surface::Metal);
        s.lathe(v(0, 0, z), {0, 0, 1}, {{r - 0.6, h - 0.02}, {0, h - 0.02}}, 32);
        s.paint(0x7b8087);
        for (double a : {0.0, M_PI / 3, 2 * M_PI / 3}) // the vent that opens before it bursts
            s.stroke(v(-std::cos(a) * r * 0.6, -std::sin(a) * r * 0.6, z + h), v(std::cos(a) * r * 0.6, std::sin(a) * r * 0.6, z + h), {0, 0, 1}, 0.15);
        // The light stripe marks the "-", on pad 2: towards +x.
        s.paint(0xc6cfdd, Surface::Plastic);
        stripe(r + 0.02, z + 1.9, z + h - 0.35, 0.16);
        s.paint(0x23324f);
        for (int i = 0; i < 3; ++i) {
            const double at = z + h * (0.32 + 0.2 * i);
            s.stroke(v(r + 0.05, 0, at - 0.45), v(r + 0.05, 0, at + 0.45), {1, 0, 0}, 0.35);
        }
    }
    // Piece of the wall of a cylinder around z, centred on +x.
    void stripe(double r, double low, double high, double turn) {
        const int n = 6;
        for (int i = 0; i < n; ++i) {
            auto at = [&](int k) { return 2 * M_PI * turn * (double(k) / n - 0.5); };
            const double a = at(i), b = at(i + 1);
            const Vec3 na = v(std::cos(a), std::sin(a), 0), nb = v(std::cos(b), std::sin(b), 0);
            const Vec3 p = na * float(r) + v(0, 0, low), q = nb * float(r) + v(0, 0, low), up = v(0, 0, high - low);
            s.mesh.push_back({{p, q, p + up}, {na, nb, na}, s.rgb, s.alpha, s.surface, 0});
            s.mesh.push_back({{q, q + up, p + up}, {nb, nb, na}, s.rgb, s.alpha, s.surface, 0});
        }
    }
    // Aluminium can on a square base.
    void smdCan() {
        const double r = x1 * 0.95, h = x1 < 4 ? 5.4 : 10.0, c = x1 * 0.4;
        s.paint(kTin, Surface::Metal);
        for (int side : {-1, 1}) s.block(side < 0 ? px(0) - 1 : px(1) - 0.6, -0.4, 0.02, side < 0 ? px(0) + 0.6 : px(1) + 1, 0.4, 0.3);
        s.paint(kBlack);
        s.prism({{x0, y0 + c}, {x0 + c, y0}, {x1, y0}, {x1, y1}, {x0 + c, y1}, {x0, y1 - c}}, 0.1, 1.2);
        s.paint(0xc3c7cb, Surface::Metal);
        s.lathe(v(0, 0, 1.2), {0, 0, 1}, {{r - 0.2, 0}, {r, 0.2}, {r, 0.7}, {r - 0.2, 0.95}, {r, 1.2}, {r, h - 1.6}, {r - 0.35, h - 1.2}, {0, h - 1.2}}, 32);
        // Black half at the "-", on pad 2.
        std::vector<Vec3> moon;
        const double in = r - 0.4;
        for (int i = 0; i <= 14; ++i) {
            const double a = -1.1 + 2.2 * i / 14;
            moon.push_back(v(in * std::cos(a), in * std::sin(a), h + 0.02));
        }
        s.paint(0x202226);
        s.face(moon, {0, 0, 1});
        s.paint(0x202226);
        s.text(microCode(), v(-r * 0.25, 0, h), {0, -1, 0}, {1, 0, 0}, r * 0.4, r * 1.2);
    }
    // Farads or henries in millionths: 100 µF = "100".
    std::string microCode() const {
        if (!look.value) return {};
        const double micro = *look.value * 1e6;
        if (micro >= 10) return std::to_string(std::lround(micro));
        return withPoint(micro, '.');
    }
    void drop() {
        legs(1.0);
        const double r = 2.4;
        s.paint(0xd39a2c, Surface::Plastic);
        s.lathe(v(0, 0, 0.9), {0, 0, 1}, {{0, 0}, {0.9, 0.05}, {1.7, 0.7}, {r, 2.2}, {r, 3.6}, {1.9, 5.0}, {1.0, 5.9}, {0, 6.2}}, 26);
        s.paint(0x3a2412);
        s.stroke(v(-1.25, -r - 0.02, 4.7), v(-0.35, -r - 0.02, 4.7), {0, -1, 0}, 0.2);
        s.text(microCode(), v(0, r - 0.02, 3.8), {1, 0, 0}, {0, 0, -1}, 1.1, 2.6);
        s.text("+", v(-0.9, r - 0.12, 2.3), {1, 0, 0}, {0, 0, -1}, 1.2, 1.4);
    }
    // Moulded box with a flat contact under each end: diodes and tantalum.
    void moulded(double high, std::uint32_t colour, std::uint32_t stripe) {
        s.paint(kTin, Surface::Metal);
        const double wide = (y1 - y0) * 0.3;
        for (int side : {-1, 1}) {
            const double out = side * (x1 + 0.12), in = side * (x1 - 0.9);
            s.block(std::min(out, in), -wide, 0.02, std::max(out, in), wide, high * 0.55);
        }
        s.paint(colour, Surface::Plastic);
        s.block(x0, y0, 0.12, x1, y1, high, 0.14);
        const double at = x0 + (x1 - x0) * 0.14;
        s.paint(stripe);
        s.stroke(v(at, y0 + 0.15, high + 0.015), v(at, y1 - 0.15, high + 0.015), {0, 0, 1}, (x1 - x0) * 0.11);
    }
    void glassSmd() {
        const double r = y1, cap = 0.45;
        s.paint(0xc9692f, Surface::Plastic);
        s.lathe(v(x0 + cap, 0, r), {1, 0, 0}, {{r * 0.94, 0}, {r * 0.94, x1 - x0 - 2 * cap}}, 22);
        s.paint(0x1d1d1f);
        s.lathe(v(x0 + cap + 0.1, 0, r), {1, 0, 0}, {{r * 0.96, 0}, {r * 0.96, 0.5}}, 22);
        s.paint(kTin, Surface::Metal);
        for (double x : {x0, x1 - cap}) s.lathe(v(x, 0, r), {1, 0, 0}, {{0, 0}, {r, 0}, {r, cap}, {0, cap}}, 22);
    }
    void toroid() {
        const double z = 7.1, out = 5.9, in = 3.0, half = 1.9;
        s.paint(kTin, Surface::Metal);
        for (int side : {-1, 1}) s.wire({v(side * 2.65, 0, -kBelow), v(side * 2.65, 0, 1.4)}, 0.35);
        s.paint(0x35658a, Surface::Plastic);
        s.lathe(v(0, 0, z), {1, 0, 0}, {{in, -half}, {in + 0.4, -half - 0.1}, {out - 0.4, -half - 0.1}, {out, -half}, {out, half}, {out - 0.4, half + 0.1}, {in + 0.4, half + 0.1}, {in, half}, {in, -half}}, 36);
        s.paint(0xb4632c, Surface::Metal);
        const int turns = 22;
        for (int i = 0; i < turns; ++i) { // a gap below, where the wire comes and goes
            const double a = -M_PI / 2 + 0.35 + (2 * M_PI - 0.7) * i / (turns - 1);
            auto at = [&](double x, double r) { return v(x, r * std::cos(a), z + r * std::sin(a)); };
            const double w = half + 0.42, o = out + 0.35, n = in - 0.35;
            const Vec3 loop[] = {at(-w, n), at(-w, o), at(w, o), at(w, n)};
            for (int k = 0; k < 4; ++k) {
                const Vec3 along = (loop[(k + 1) % 4] - loop[k]).unit() * 0.25f; // the corners close
                s.wire({loop[k] - along, loop[(k + 1) % 4] + along}, 0.33, 6);
            }
        }
        for (int side : {-1, 1}) s.wire({v(side * 2.65, 0, 1.2), v(side * 2.35, side * -1.6, 1.7)}, 0.33);
    }
    void shieldedCoil() {
        const double high = x1 < 4 ? 4.5 : 6, c = x1 * 0.28;
        s.paint(kTin, Surface::Metal);
        for (int side : {-1, 1}) {
            const double a = side * (x1 + 0.1), b = side * (x1 - 1.4), w = toMm(f.pads[0].h) * 0.42;
            s.block(std::min(a, b), -w, 0.02, std::max(a, b), w, 0.9);
        }
        s.paint(0x3a3c40);
        s.prism({{x0, y0 + c}, {x0 + c, y0}, {x1 - c, y0}, {x1, y0 + c}, {x1, y1 - c}, {x1 - c, y1}, {x0 + c, y1}, {x0, y1 - c}}, 0.12, high - 0.3);
        s.paint(0x2b2d31, Surface::Plastic);
        s.lathe(v(0, 0, high - 0.3), {0, 0, 1}, {{x1 * 0.8, 0}, {x1 * 0.8, 0.25}, {x1 * 0.75, 0.3}, {0, 0.3}}, 32);
        if (!look.value) return;
        s.paint(kPrint);
        s.text(resistorCode(*look.value * 1e6), v(0, 0, high), {1, 0, 0}, {0, 1, 0}, x1 * 0.42, x1 * 1.2); // microhenries
    }
    void multilayer() {
        s.paint(kTin, Surface::Metal);
        for (int side : {-1, 1}) s.wire({v(side * 1.27, 0, -kBelow), v(side * 1.27, 0, 2.2)}, legRadius(f.pads[0]));
        s.paint(0xe0b23a, Surface::Plastic);
        std::vector<std::pair<double, double>> edge;
        for (int sx : {1, -1})
            for (int i = 0; i <= 8; ++i) {
                const double a = -M_PI / 2 + M_PI * i / 8;
                edge.push_back({sx * (1.0 + 1.05 * std::cos(a)), sx * 1.15 * std::sin(a)});
            }
        s.prism(edge, 1.4, 4.6);
        if (!look.value) return;
        s.paint(0x3a2412);
        for (int way : {-1, 1}) s.text(capacitorCode(*look.value), v(0, way * 1.16, 3), {float(way), 0, 0}, {0, 0, -1}, 1.2, 2.6);
    }
    void cement() {
        const double r = y1;
        lead(r + 0.1, x1);
        s.paint(0xe9e6dc);
        s.block(x0, y0, 0.1, x1, y1, 2 * r + 0.1, 0.2);
        s.paint(0x2a2c30);
        std::string text = "5W";
        if (look.value) text += " " + shortValue(*look.value) + (*look.value < 999 ? "R" : "");
        s.text(text, v(0, 0, 2 * r + 0.1), {1, 0, 0}, {0, 1, 0}, 2.4, 17);
    }
    void rectangularLed() {
        legs(1.5);
        s.paint(ledColour(look.colour), Surface::Plastic, 185);
        s.block(-2.5, -1.0, 1.0, 2.5, 1.0, 8.0, 0.05);
        s.paint(0xb6babf, Surface::Metal);
        s.block(-1.6, -0.25, 1.6, -0.1, 0.25, 4.2);
        s.block(0.2, -0.25, 1.6, 1.4, 0.25, 3.8);
    }
    void plcc() {
        s.paint(kTin, Surface::Metal);
        for (int side : {-1, 1}) s.block(side < 0 ? x0 - 0.1 : x1 - 0.6, -0.8, 0.02, side < 0 ? x0 + 0.6 : x1 + 0.1, 0.8, 0.3);
        s.paint(0xf1f0ea, Surface::Plastic);
        s.block(x0, y0, 0.05, x1, y1, 1.3, 0.05);
        s.paint(look.colour == 4 ? 0xf0dc62 : ledColour(look.colour), Surface::Plastic);
        s.lathe(v(0, 0, 1.3), {0, 0, 1}, {{0.8, 0.02}, {0, 0.03}}, 22);
        s.paint(0x9aa0a6);
        s.face({v(x0 + 0.06, y0 + 0.06, 1.32), v(x0 + 0.5, y0 + 0.06, 1.32), v(x0 + 0.06, y0 + 0.5, 1.32)}, {0, 0, 1}); // cathode
    }
    // Text on the pads of a bridge that is seen from above.
    void sign(char what, double x, double y, double z, double size) {
        if (what == '~') {
            const double w = size * 0.45, h = size * 0.13;
            s.stroke(v(x - w, y + h, z), v(x - w * 0.35, y - h, z), {0, 0, 1}, size * 0.13);
            s.stroke(v(x - w * 0.35, y - h, z), v(x + w * 0.35, y + h, z), {0, 0, 1}, size * 0.13);
            s.stroke(v(x + w * 0.35, y + h, z), v(x + w, y - h, z), {0, 0, 1}, size * 0.13);
        } else {
            s.text(std::string(1, what), v(x, y, z), {1, 0, 0}, {0, 1, 0}, size, size * 1.4);
        }
    }
    void roundBridge() {
        legs(1.5);
        s.paint(kBlack, Surface::Plastic);
        s.lathe(v(0, 0, 1.2), {0, 0, 1}, {{0, 0}, {4.5, 0}, {4.5, 5.3}, {4.2, 5.6}, {0, 5.6}}, 32);
        s.paint(kPrint);
        const char signs[] = {'+', '~', '-', '~'};
        for (std::size_t i = 0; i < 4; ++i) sign(signs[i], px(i) * 0.9, py(i) * 0.9, 6.82, 1.5);
        s.text(mark, v(0, 0, 6.8), {1, 0, 0}, {0, 1, 0}, 1.1, 6);
    }
    void dipBridge() {
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < 4; ++i) {
            const Vec3 dir = v(px(i) < 0 ? -1 : 1, 0, 0);
            s.strip(v(0, py(i), 0), dir, {{x1 - 0.1, 1.9}, {3.55, 1.9}, {3.81, 1.6}, {3.81, 0.9}}, 1.3, 0.26);
            s.strip(v(0, py(i), 0), dir, {{3.81, 0.9}, {3.81, -kBelow + 0.2}}, 0.5, 0.26);
        }
        s.paint(kBlack);
        s.block(x0 + 0.2, y0 + 0.2, 0.4, x1 - 0.2, y1 - 0.2, 1.9, -0.2);
        s.block(x0, y0, 1.9, x1, y1, 3.3, 0.2);
        s.paint(kPrint);
        const char signs[] = {'+', '-', '~', '~'};
        for (std::size_t i = 0; i < 4; ++i) sign(signs[i], px(i) * 0.52, py(i), 3.32, 1.5);
        s.text(mark, v(0, 0, 3.3), {1, 0, 0}, {0, 1, 0}, 1.0, 5);
    }
    void drum() {
        const double r = x1;
        legs(0.6);
        s.paint(0x3a3c40);
        s.lathe(v(0, 0, 0.4), {0, 0, 1}, {{0, 0}, {r, 0}, {r, 1.3}, {r * 0.6, 1.3}}, 32);
        s.lathe(v(0, 0, 0.4), {0, 0, 1}, {{r * 0.6, 8.7}, {r, 8.7}, {r, 10}, {0, 10}}, 32);
        s.paint(0xb4632c, Surface::Metal);
        std::vector<Solid::Ring> turns;
        for (int i = 0; i <= 36; ++i) turns.push_back({r * 0.84 + (i % 2 ? 0.22 : 0), 1.3 + 7.4 * i / 36});
        s.lathe(v(0, 0, 0.4), {0, 0, 1}, turns, 28);
    }
    static std::uint32_t ledColour(int c) {
        static const std::uint32_t colours[] = {0xe5322a, 0x35c04c, 0x3277ea, 0xf0c02c, 0xe9edf2};
        return colours[std::clamp(c, 0, 4)];
    }
    void led(double diameter) {
        const double r = diameter / 2, z = 1.0, h = diameter > 9 ? 13 : diameter > 7 ? 11 : diameter > 4 ? 8.6 : 5.3;
        legs(z + 2.2);
        s.paint(0xb6babf, Surface::Metal); // the two pieces inside, the larger one on the cathode
        s.block(-r * 0.62, -0.3, z + 1.4, -0.15, 0.3, z + 3.6);
        s.block(0.15, -0.3, z + 1.4, r * 0.5, 0.3, z + 3.2);
        s.paint(ledColour(look.colour), Surface::Plastic, 165);
        // The rim has a flat side at the cathode, towards -x.
        const double rim = r + 0.4, a = std::acos(-r / rim);
        std::vector<std::pair<double, double>> edge;
        for (int i = 0; i <= 24; ++i) edge.push_back({rim * std::cos(-a + 2 * a * i / 24), rim * std::sin(-a + 2 * a * i / 24)});
        s.prism(edge, z, z + 1);
        std::vector<Solid::Ring> lens{{r, 1}, {r, h - r}};
        for (int i = 1; i <= 7; ++i) lens.push_back({i == 7 ? 0 : r * std::cos(M_PI / 2 * i / 7), h - r + r * std::sin(M_PI / 2 * i / 7)});
        s.lathe(v(0, 0, z), {0, 0, 1}, lens, 28);
    }

    // --- transistors

    void to92() {
        const double z = 3.6, h = 4.7, r = 2.35, flat = 1.5;
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            const double x = px(i), in = x / 2;
            s.wire({v(x, 0, -kBelow), v(x, 0, z - 2.0), v(in, 0, z - 0.7), v(in, 0, z + 0.2)}, 0.24);
        }
        const double a = std::asin(flat / r);
        std::vector<std::pair<double, double>> d;
        for (int i = 0; i <= 24; ++i) {
            const double t = M_PI - a + (M_PI + 2 * a) * i / 24;
            d.push_back({r * std::cos(t), r * std::sin(t)});
        }
        s.paint(kBlack);
        s.prism(d, z, z + h);
        s.paint(kPrint);
        s.text(mark, v(0, flat, z + h * 0.6), {1, 0, 0}, {0, 0, -1}, 1.0, 3.2);
    }
    // Turns what was drawn since `first` onto its back: what was up looks
    // towards -y, `back` (the y of its back) rests on the board.
    void layDown(std::size_t first, double back) {
        for (std::size_t i = first; i < s.mesh.size(); ++i)
            for (int k = 0; k < 3; ++k) {
                Vec3 &p = s.mesh[i].p[k], &n = s.mesh[i].n[k];
                p = {p.x, -p.z, p.y - float(back)};
                n = {n.x, -n.z, n.y};
            }
    }
    void to220Lying() {
        const std::size_t first = s.mesh.size();
        const double z = 3.8, back = -3.15, tab = -1.9;
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < 3; ++i) s.block(px(i) - 0.65, -0.35, 1.9, px(i) + 0.65, 0.15, z + 0.2);
        s.drilledPlate(-5, back, z + 0.4, 5, tab, 19.46, 0, 16.66, 1.85);
        s.paint(kBlack);
        s.block(-5, tab, z, 5, 1.25, z + 9.2);
        s.paint(kPrint);
        s.text(mark, v(0, 1.25, z + 4.8), {1, 0, 0}, {0, 0, -1}, 1.5, 8);
        layDown(first, back);
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < 3; ++i) s.strip(v(px(i), 0, 0), {0, 1, 0}, {{-2.0, 3.05}, {-0.5, 3.05}, {0, 2.5}, {0, -kBelow}}, 0.76, 0.5);
        // The screw that holds it.
        s.lathe(v(0, -16.66, 1.3), {0, 0, 1}, {{2.9, 0}, {2.9, 1.4}, {2.4, 1.9}, {0, 1.9}}, 24);
        s.paint(0x4a4d52);
        s.stroke(v(-1.6, -16.66, 3.22), v(1.6, -16.66, 3.22), {0, 0, 1}, 0.55);
        s.stroke(v(0, -18.26, 3.22), v(0, -15.06, 3.22), {0, 0, 1}, 0.55);
    }
    // Standing plastic body with a hole and a metal back: TO-126 and TO-247.
    void plate(double z, double high, double hole, double holeAt, double metal, double leg) {
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            s.block(px(i) - leg / 2, -0.25, -kBelow, px(i) + leg / 2, 0.25, z - 1.2);
            s.block(px(i) - leg * 0.85, -0.25, z - 1.2, px(i) + leg * 0.85, 0.25, z + 0.2);
        }
        s.drilledPlate(x0 + 0.5, y0, z + high * 0.12, x1 - 0.5, y0 + metal, z + high - 0.5, 0, z + holeAt, hole);
        s.paint(kBlack);
        s.drilledPlate(x0, y0 + metal, z, x1, y1, z + high, 0, z + holeAt, hole);
        s.paint(kPrint);
        s.text(mark, v(0, y1, z + holeAt - hole - high * 0.2), {1, 0, 0}, {0, 0, -1}, high * 0.1, (x1 - x0) * 0.8);
    }
    void to3() {
        const Vec3 up{0, 0, 1};
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < 2; ++i) s.cylinder(v(px(i), py(i), -kBelow), v(px(i), py(i), 0.5), 0.5, 12);
        // Base with rounded ends, wider in the middle.
        std::vector<std::pair<double, double>> base;
        auto arc = [&](double cx, double r, double from, double to) {
            for (int i = 0; i <= 12; ++i) {
                const double a = from + (to - from) * i / 12;
                base.push_back({cx + r * std::cos(a), r * std::sin(a)});
            }
        };
        const double lean = 1.02;
        arc(15.1, 4.3, -lean, lean);
        arc(0, 12.6, lean, M_PI - lean);
        arc(-15.1, 4.3, M_PI - lean, M_PI + lean);
        arc(0, 12.6, M_PI + lean, 2 * M_PI - lean);
        s.paint(0xb9bec4, Surface::Metal);
        s.prism(base, 0.05, 1.6);
        s.lathe(v(0, 0, 1.6), up, {{10.6, 0}, {10.0, 0.5}, {9.9, 6.0}, {9.2, 6.8}, {0, 6.8}}, 40);
        s.paint(0x3a3c40);
        s.text(mark, v(0, 0, 8.4), {1, 0, 0}, {0, 1, 0}, 2.4, 15);
        for (double x : {-15.1, 15.1}) {
            s.paint(kTin, Surface::Metal);
            s.cylinder(v(x, 0, -kBelow - 1.5), v(x, 0, 1.6), 1.5, 14);
            s.lathe(v(x, 0, 1.6), up, {{2.9, 0}, {2.9, 1.5}, {2.4, 2.0}, {0, 2.0}}, 22);
            s.paint(0x4a4d52);
            s.stroke(v(x - 1.7, -1.0, 3.62), v(x + 1.7, 1.0, 3.62), up, 0.6);
        }
    }
    // Power transistor lying on its tab (DPAK, D2PAK).
    void powerSmd() {
        const double high = x1 < 5 ? 2.3 : 4.4, thick = x1 < 5 ? 0.5 : 1.3, tab = x1 < 5 ? 1.0 : 1.3, leg = x1 < 5 ? 0.75 : 0.8;
        s.paint(kTin, Surface::Metal);
        s.block(x0 + 1, y0 + 0.5, 0.02, x1, y1 - 0.5, thick, 0.05);
        for (std::size_t i : {0u, 2u}) {
            const double reach = x0 - (px(i) - toMm(f.pads[i].w) / 2) - 0.25;
            s.strip(v(x0, py(i), 0), {-1, 0, 0}, {{-0.3, high * 0.45}, {reach * 0.3, high * 0.45}, {reach * 0.45, 0.25}, {reach, 0.25}}, leg, 0.4);
        }
        s.strip(v(x0, 0, 0), {-1, 0, 0}, {{-0.3, high * 0.45}, {0.5, high * 0.45}}, leg, 0.4); // cut short: the tab does its work
        s.paint(kBlack);
        s.block(x0, y0, 0.1, x1 - tab, y1, high, 0.12);
        const double cx = (x0 + x1 - tab) / 2;
        s.paint(kPrint);
        s.text(mark, v(cx, 0, high), {0, -1, 0}, {1, 0, 0}, high < 3 ? 1.0 : 1.5, (y1 - y0) * 0.8);
    }
    void to220() {
        const double z = 4.2, tab = -1.9;
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            s.block(px(i) - 0.38, -0.25, -kBelow, px(i) + 0.38, 0.25, 1.2);
            s.block(px(i) - 0.65, -0.25, 1.2, px(i) + 0.65, 0.25, z + 0.2);
        }
        s.drilledPlate(x0, y0, z + 0.4, x1, tab, z + 15.3, 0, z + 12.4, 1.85);
        s.paint(kBlack);
        s.block(x0, tab, z, x1, y1, z + 9);
        s.paint(kPrint);
        s.text(mark, v(0, y1, z + 5.4), {1, 0, 0}, {0, 0, -1}, 1.5, 8);
    }

    // --- surface mount

    void chip(bool lamp, bool capacitor) {
        const double h = lamp ? 0.5 : capacitor ? (x1 > 1.3 ? 1.2 : x1 < 0.9 ? 0.75 : 0.95) : x1 < 0.9 ? 0.45 : 0.6, end = std::min(0.65, (x1 - x0) * 0.2);
        s.paint(kTin, Surface::Metal);
        s.block(x0, y0, 0.02, x0 + end, y1, h);
        s.block(x1 - end, y0, 0.02, x1, y1, h);
        s.paint(lamp || !capacitor ? 0xece9e2 : 0xb79468);
        s.block(x0 + end, y0, 0.04, x1 - end, y1, h - 0.02);
        if (lamp) {
            s.paint(ledColour(look.colour), Surface::Plastic, 185);
            s.block(x0 + end * 0.8, y0 + 0.05, h, x1 - end * 0.8, y1 - 0.05, h + 0.55, 0.12);
        } else if (!capacitor) {
            s.paint(0x1f2124);
            s.block(x0 + end, y0 + 0.03, h - 0.02, x1 - end, y1 - 0.03, h + 0.02);
            if (!look.value) return;
            s.paint(kPrint);
            s.text(resistorCode(*look.value), v(0, 0, h + 0.02), {1, 0, 0}, {0, 1, 0}, std::min(1.2, (y1 - y0) * 0.5), (x1 - x0) * 0.5);
        }
    }
    // Legs of a chip that rest on their pads, on whatever side they are.
    void gullWings(double at, double narrow = 0.72, double low = 0) {
        s.paint(kTin, Surface::Metal);
        for (const Pad& p : f.pads) {
            if (p.drill || !p.plated) continue;
            const double x = toMm(p.pos.x), y = toMm(p.pos.y), w = toMm(p.w), h = toMm(p.h);
            const double over[4] = {x0 - (x - w / 2), x + w / 2 - x1, y0 - (y - h / 2), y + h / 2 - y1};
            const int side = int(std::max_element(over, over + 4) - over);
            const double out = over[side];
            if (out < 0.15) continue; // hidden under the body
            const double across = side < 2 ? h : w, along = side < 2 ? w : h;
            const double toe = std::max(0.1, out - std::min(0.3, along * 0.2)), foot = std::min(toe * 0.55, along * 0.7);
            const Vec3 dir = side == 0 ? Vec3{-1, 0, 0} : side == 1 ? Vec3{1, 0, 0} : side == 2 ? Vec3{0, -1, 0} : Vec3{0, 1, 0};
            const Vec3 from = side == 0 ? v(x0, y, 0) : side == 1 ? v(x1, y, 0) : side == 2 ? v(x, y0, 0) : v(x, y1, 0);
            const double t = std::min(0.2, at * 0.4);
            const double knee = std::max(0.05, toe - foot - 0.15);
            s.strip(from, dir, {{-0.15, at}, {knee * 0.6, at}, {knee + 0.05, t / 2 + 0.03 + low}, {toe, t / 2 + 0.03 + low}}, across * narrow, t);
        }
    }
    void flatChip(double height, double lift, double print, bool alongY, bool dot) {
        const double mid = lift + (height - lift) * 0.5, slope = std::min(0.18, (x1 - x0) * 0.08);
        gullWings(mid);
        s.paint(kBlack);
        s.block(x0 + slope, y0 + slope, lift, x1 - slope, y1 - slope, mid, -slope);
        s.block(x0, y0, mid, x1, y1, height, slope);
        printTop(height, print, alongY);
        if (dot && !f.pads.empty()) {
            const double r = std::min(0.6, (x1 - x0) * 0.07), in = r + 0.5;
            const double cx = px(0) < 0 ? x0 + in : x1 - in, cy = py(0) < 0 ? y0 + in : y1 - in;
            s.paint(0x55585c);
            s.lathe(v(cx, cy, height + 0.01), {0, 0, 1}, {{r, 0}, {0, 0}}, 14);
        }
    }

    // --- chips with legs in two rows

    void dualInLine(double low, double high) {
        const double mid = (low + high) / 2;
        double column = 0;
        for (const Pad& p : f.pads) column = std::max(column, std::fabs(toMm(p.pos.x)));
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            if (!f.pads[i].drill || !f.pads[i].plated) continue;
            const double side = px(i) < 0 ? -1 : 1, body = side < 0 ? -x0 : x1, reach = std::fabs(px(i));
            const Vec3 dir = v(side, 0, 0);
            if (reach > body) {
                const double knee = 0.9;
                s.strip(v(0, py(i), 0), dir, {{body - 0.1, mid}, {reach - 0.25, mid}, {reach, mid - 0.3}, {reach, knee}}, 1.4, 0.26);
                s.strip(v(0, py(i), 0), dir, {{reach, knee}, {reach, -kBelow + 0.2}}, 0.5, 0.26);
            } else {
                s.wire({v(px(i), py(i), -kBelow), v(px(i), py(i), low + 0.1)}, legRadius(f.pads[i]));
            }
        }
        s.paint(kBlack);
        const double slope = 0.25, notch = std::min(1.0, x1 * 0.4);
        s.block(x0 + slope, y0 + slope, low, x1 - slope, y1 - slope, mid, -slope);
        s.block(x0, y0, mid, x1, y1, high, slope);
        s.paint(0x111214); // the notch at the end of pin 1
        halfDisc((x0 + x1) / 2, y0 + slope, high + 0.015, notch);
        printTop(high, std::min(1.6, (x1 - x0) * 0.3), true);
    }
    void halfDisc(double x, double y, double z, double r) {
        std::vector<Vec3> p;
        for (int i = 0; i <= 12; ++i) p.push_back(v(x + r * std::cos(M_PI * i / 12), y + r * std::sin(M_PI * i / 12), z));
        s.face(p, {0, 0, 1});
    }

    // The chip rides on a socket, with its legs inside.
    void socketed() {
        const std::size_t first = s.mesh.size();
        const double outer = x1, column = outer - 1.27, floor = 4.2;
        x1 = column - 1.05, x0 = -x1;
        dualInLine(0.5, 3.8);
        for (std::size_t i = first; i < s.mesh.size(); ++i)
            for (Vec3& p : s.mesh[i].p) p.z = std::max(p.z + float(floor), 1.2f); // the points end inside
        s.paint(kTin, Surface::Metal);
        for (const Pad& p : f.pads) s.cylinder(v(toMm(p.pos.x), toMm(p.pos.y), -kBelow), v(toMm(p.pos.x), toMm(p.pos.y), 0.6), 0.25, 8);
        s.paint(0x1b1c1f);
        for (int side : {-1, 1}) s.block(side * column - 1.25, y0, 0.4, side * column + 1.25, y1, floor);
        for (double y : {y0, y1 - 1.6}) s.block(-column + 1.25, y, 0.4, column - 1.25, y + 1.6, 3.4);
        x1 = outer, x0 = -outer;
    }

    // --- connectors and controls

    void angledHeader() {
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            const double y = py(i);
            s.paint(kBlack);
            s.block(1.5, y - 1.27, 0.02, 4.04, y + 1.27, 2.54);
            s.paint(kGold, Surface::Metal);
            s.block(-0.32, y - 0.32, -kBelow, 0.32, y + 0.32, 1.59);
            s.block(0.32, y - 0.32, 0.95, 10.04, y + 0.32, 1.59);
        }
    }
    void dipSwitch() {
        legs(0.6);
        s.paint(0xb3271f, Surface::Plastic);
        s.block(x0, y0, 0.4, x1, y1, 5.2, 0.05);
        s.paint(0x17181a);
        s.face({v(-2.2, -0.9, 5.22), v(2.2, -0.9, 5.22), v(2.2, 0.9, 5.22), v(-2.2, 0.9, 5.22)}, {0, 0, 1});
        s.paint(0xf1f0ea, Surface::Plastic);
        s.block(0.2, -0.75, 5.2, 1.9, 0.75, 6.2, 0.1);
        s.paint(kPrint);
        s.text("ON", v(3.4, 0, 5.2), {0, 1, 0}, {-1, 0, 0}, 1.0, 3);
    }
    void coinHolder() {
        s.paint(kGold, Surface::Metal);
        for (int side : {-1, 1}) s.block(side < 0 ? x0 - 0.9 : x1 - 0.5, -2.3, 0.02, side < 0 ? x0 + 0.5 : x1 + 0.9, 2.3, 0.35);
        s.block(-3, -3, 0.02, 3, 3, 0.25);
        // The cell, over the contact, under a bridge of metal.
        s.paint(0xc3c7cb, Surface::Metal);
        s.lathe(v(0, 0, 0.35), {0, 0, 1}, {{0, 0}, {9.2, 0}, {9.2, 0.4}, {10, 0.5}, {10, 3.0}, {9.7, 3.2}, {0, 3.2}}, 44);
        s.paint(0x6f757c);
        s.text("CR2032", v(0, 5.6, 3.55), {1, 0, 0}, {0, 1, 0}, 1.7, 11);
        s.text("+", v(0, -5.8, 3.55), {1, 0, 0}, {0, 1, 0}, 2.6, 5);
        s.paint(0xd9b45a, Surface::Metal);
        s.block(x0, -3.2, 3.6, x1, 3.2, 3.95);
        for (int side : {-1, 1}) s.block(side < 0 ? x0 : x1 - 0.35, -3.2, 0.1, side < 0 ? x0 + 0.35 : x1, 3.2, 3.6);
    }
    // Open tray with a round cell lying in it, "+" towards pad 1.
    void cellHolder(double diameter, double length, std::uint32_t wrap, const char* name) {
        const double r = diameter / 2, z = 1.5 + r, wall = 1.3, side = r * 1.15;
        legs(1);
        s.paint(kBlack, Surface::Plastic);
        s.block(x0, y0, 0.1, x1, y1, 1.4);
        for (double y : {y0, y1 - wall}) s.block(x0, y, 1.4, x1, y + wall, side);
        for (double x : {x0, x1 - wall}) s.block(x, y0 + wall, 1.4, x + wall, y1 - wall, side + r * 0.5);
        s.paint(kTin, Surface::Metal);
        for (double x : {x0 + wall, x1 - wall - 0.5}) s.block(x, -r * 0.5, 1.4, x + 0.5, r * 0.5, z + r * 0.4);
        const double from = -length / 2;
        s.lathe(v(from - 0.9, 0, z), {1, 0, 0}, {{0, 0}, {r * 0.35, 0}, {r * 0.35, 1.0}}, 20); // the "+" tip
        s.lathe(v(from, 0, z), {1, 0, 0}, {{0, 0}, {r * 0.85, 0}, {r, 0.5}}, 32);
        s.paint(wrap, Surface::Plastic);
        s.lathe(v(from, 0, z), {1, 0, 0}, {{r, 0.5}, {r, length - 0.4}, {r * 0.9, length}}, 32);
        s.paint(kTin, Surface::Metal);
        s.lathe(v(from, 0, z), {1, 0, 0}, {{r * 0.9, length}, {0, length}}, 32);
        s.paint(0xf2f3f4);
        s.text(name, v(0, 0, z + r + 0.03), {1, 0, 0}, {0, 1, 0}, r * 0.45, length * 0.5);
        s.text("+", v(from + length * 0.1, 0, z + r + 0.03), {1, 0, 0}, {0, 1, 0}, r * 0.6, r);
    }
    void boxedTransformer() {
        const double high = 22;
        legs(0.6);
        s.paint(0x2f4f7d, Surface::Plastic);
        s.block(x0, y0, 0.3, x1, y1, high, 0.4);
        s.paint(kPrint);
        s.text(mark, v(0, 0, high), {1, 0, 0}, {0, 1, 0}, 3.2, 24);
        s.text("PRI", v(0, y0 + 3.4, high), {1, 0, 0}, {0, 1, 0}, 2.2, 12);
        s.text("SEC", v(0, y1 - 3.4, high), {1, 0, 0}, {0, 1, 0}, 2.2, 12);
    }
    void smdButton() {
        gullWings(1.2, 0.8);
        s.paint(kBlack);
        s.block(x0, y0, 0.1, x1, y1, 3.1);
        s.paint(0xb9bec4, Surface::Metal);
        s.block(x0 + 0.05, y0 + 0.05, 3.1, x1 - 0.05, y1 - 0.05, 3.4);
        s.paint(kBlack, Surface::Plastic);
        s.lathe(v(0, 0, 3.4), {0, 0, 1}, {{1.75, 0}, {1.75, 0.8}, {1.6, 0.9}, {0, 0.9}}, 24);
    }

    void header() {
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            const double x = px(i), y = py(i);
            s.paint(kBlack);
            const double c = 0.35, a = 1.24;
            s.prism({{x - a + c, y - 1.27}, {x + a - c, y - 1.27}, {x + a, y - 1.27 + c}, {x + a, y + 1.27 - c}, {x + a - c, y + 1.27}, {x - a + c, y + 1.27}, {x - a, y + 1.27 - c}, {x - a, y - 1.27 + c}}, 0.02, 2.54);
            s.paint(kGold, Surface::Metal);
            s.block(x - 0.32, y - 0.32, -kBelow, x + 0.32, y + 0.32, 8.2);
            s.block(x - 0.32, y - 0.32, 8.2, x + 0.32, y + 0.32, 8.6, 0.15);
        }
    }
    void socket() {
        const double top = 8.5;
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            const double x = px(i), y = py(i);
            s.paint(kTin, Surface::Metal);
            s.block(x - 0.32, y - 0.2, -kBelow, x + 0.32, y + 0.2, 0.2);
            s.paint(0x55585c);
            s.face({v(x - 0.75, y - 0.75, top + 0.01), v(x + 0.75, y - 0.75, top + 0.01), v(x + 0.75, y + 0.75, top + 0.01), v(x - 0.75, y + 0.75, top + 0.01)}, {0, 0, 1});
            s.paint(0x08090a);
            s.face({v(x - 0.4, y - 0.4, top + 0.02), v(x + 0.4, y - 0.4, top + 0.02), v(x + 0.4, y + 0.4, top + 0.02), v(x - 0.4, y + 0.4, top + 0.02)}, {0, 0, 1});
        }
        s.paint(kBlack);
        s.block(x0, y0, 0.02, x1, y1, top);
    }
    // Open box with the pins inside; the key of the plug goes in the front wall.
    void jst(bool small) {
        const double top = small ? 6 : 7, wall = small ? 0.5 : 0.7, floor = 1.6;
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            const double half = small ? 0.25 : 0.32;
            s.block(px(i) - half, -half, -kBelow, px(i) + half, half, top - 1.4, 0);
            s.block(px(i) - half, -half, top - 1.4, px(i) + half, half, top - 1.0, 0.12);
        }
        s.paint(0xf0ede2, Surface::Plastic);
        s.block(x0, y0, 0.02, x1, y1, floor);
        s.block(x0, y0, floor, x1, y0 + wall, top);
        s.block(x0, y0 + wall, floor, x0 + wall, y1, top);
        s.block(x1 - wall, y0 + wall, floor, x1, y1, top);
        const double gate = px(0) + 0.3, other = px(f.pads.size() - 1) - 0.3;
        s.block(x0 + wall, y1 - wall, floor, gate - 0.8, y1, top);
        s.block(other + 0.8, y1 - wall, floor, x1 - wall, y1, top);
        s.block(gate - 0.8, y1 - wall, floor, other + 0.8, y1, floor + 1.2);
    }
    // Flat legs of the long holes.
    void tabs(double top) {
        s.paint(kTin, Surface::Metal);
        for (const Pad& p : f.pads) {
            if (!p.drill || !p.plated) continue;
            const double x = toMm(p.pos.x), y = toMm(p.pos.y), t = toMm(p.drill) * 0.3;
            s.block(x - toMm(p.slot.x) - t, y - toMm(p.slot.y) - t, -kBelow, x + toMm(p.slot.x) + t, y + toMm(p.slot.y) + t, top);
        }
    }
    void dcJack() {
        const double axis = 6.5, high = 10.8;
        tabs(0.8);
        s.paint(kBlack, Surface::Plastic);
        s.block(x0 + 3.5, y0, 0.1, x1, y1, high - 1.6, 0.1);
        s.block(x0, y0, 0.1, x0 + 3.5, y1, high);
        // The hole of the plug, with its pin.
        s.paint(0x0b0c0d);
        s.lathe(v(x0 - 0.01, 0, axis), {-1, 0, 0}, {{3.2, 0}, {0, 0}}, 28);
        s.paint(0x55585c);
        s.lathe(v(x0, 0, axis), {-1, 0, 0}, {{3.2, 0}, {3.2, 0.06}, {3.6, 0.06}, {3.6, 0}}, 28);
        s.paint(kTin, Surface::Metal);
        s.lathe(v(x0 - 0.02, 0, axis), {-1, 0, 0}, {{1.05, 0}, {1.0, 0.1}, {0, 0.14}}, 18);
    }
    void usbC() {
        tabs(1.0);
        s.paint(kGold, Surface::Metal);
        for (const Pad& p : f.pads)
            if (!p.drill) s.block(toMm(p.pos.x) - 0.2, toMm(p.pos.y) - 0.6, 0.02, toMm(p.pos.x) + 0.2, y0 + 0.4, 0.2);
        const double r = 1.58, middle = 1.63, half = x1 - r;
        // Shell: a box with round sides, lying down.
        auto pill = [&](double w, double radius, double y) {
            std::vector<Vec3> p;
            for (int side : {1, -1})
                for (int i = 0; i <= 10; ++i) {
                    const double a = -M_PI / 2 + M_PI * i / 10;
                    p.push_back(v(side * (w + radius * std::cos(a)), y, middle + side * radius * std::sin(a)));
                }
            return p;
        };
        s.paint(kTin, Surface::Metal);
        const auto back = pill(half, r, y0), front = pill(half, r, y1);
        s.face(back, {0, -1, 0});
        s.face(front, {0, 1, 0});
        for (std::size_t i = 0; i < back.size(); ++i) {
            const std::size_t j = (i + 1) % back.size();
            const Vec3 mid = (back[i] + back[j]) * 0.5f;
            const float cx = std::clamp(mid.x, float(-half), float(half));
            s.face({back[i], back[j], front[j], front[i]}, {mid.x - cx, 0, mid.z - float(middle)});
        }
        s.paint(0x0b0c0d);
        s.face(pill(half, r - 0.3, y1 + 0.01), {0, 1, 0});
        s.paint(0x3a3c40);
        s.face({v(-half + 0.1, y1 + 0.02, middle - 0.35), v(half - 0.1, y1 + 0.02, middle - 0.35), v(half - 0.1, y1 + 0.02, middle + 0.35), v(-half + 0.1, y1 + 0.02, middle + 0.35)}, {0, 1, 0});
    }
    void audioJack() {
        const double axis = 2.9;
        tabs(0.6);
        s.paint(kBlack, Surface::Plastic);
        for (const Pad& p : f.pads) // pegs
            if (!p.plated) s.cylinder(v(toMm(p.pos.x), toMm(p.pos.y), -kBoardThickness * 0.9), v(toMm(p.pos.x), toMm(p.pos.y), 0.2), 0.5, 12);
        s.block(x0, y0, 0.1, x1, 3.3, 5.6, 0.1);
        s.block(-4.5, 3.3, 0.1, 4.5, 4.5, 5.6);
        s.paint(kTin, Surface::Metal);
        s.lathe(v(0, 4.5, axis), {0, 1, 0}, {{2.7, 0}, {2.7, 1.6}, {2.5, 1.8}, {1.8, 1.8}}, 24);
        s.paint(0x0b0c0d);
        s.lathe(v(0, 4.5, axis), {0, 1, 0}, {{1.8, 1.79}, {0, 1.79}}, 24);
    }
    void terminal() {
        legs(0.6);
        const bool small = f.pads.size() > 1 && px(1) - px(0) < 4;
        const double k = small ? 0.68 : 1, top = small ? 8.5 : 10, step = top - 3.6, front = y1;
        s.paint(0x3f9a57, Surface::Plastic);
        s.block(x0, y0, 0.02, x1, front, step);
        // Narrower above, sloping at the wires.
        const double back = y0 + 0.4, near = front - 2.0;
        s.face({v(x0, back, top), v(x1, back, top), v(x1, near, top), v(x0, near, top)}, {0, 0, 1});
        s.face({v(x0, near, top), v(x1, near, top), v(x1, front, step), v(x0, front, step)}, {0, 3.6f, 2});
        s.face({v(x0, y0, step), v(x1, y0, step), v(x1, back, top), v(x0, back, top)}, {0, -3.6f, 0.4f});
        for (double x : {x0, x1}) s.face({v(x, y0, step), v(x, front, step), v(x, near, top), v(x, back, top)}, v(x == x0 ? -1 : 1, 0, 0));
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            const double x = px(i), cy = (back + near) / 2;
            s.paint(0x1c2a20);
            s.lathe(v(x, cy, top + 0.01), {0, 0, 1}, {{1.95 * k, 0}, {0, 0}}, 20);
            s.paint(kTin, Surface::Metal);
            s.lathe(v(x, cy, top + 0.02), {0, 0, 1}, {{1.65 * k, 0}, {0, 0}}, 20);
            s.paint(0x4a4d52);
            s.stroke(v(x - 1.05 * k, cy - 0.7 * k, top + 0.04), v(x + 1.05 * k, cy + 0.7 * k, top + 0.04), {0, 0, 1}, 0.45);
            // Where the wire goes in.
            s.paint(0x14211a);
            s.face({v(x - 1.6 * k, front + 0.01, 1.2), v(x + 1.6 * k, front + 0.01, 1.2), v(x + 1.6 * k, front + 0.01, step - 1.4), v(x - 1.6 * k, front + 0.01, step - 1.4)}, {0, 1, 0});
            s.paint(kTin, Surface::Metal);
            s.face({v(x - 1.25 * k, front + 0.02, 1.5), v(x + 1.25 * k, front + 0.02, 1.5), v(x + 1.25 * k, front + 0.02, 2.4), v(x - 1.25 * k, front + 0.02, 2.4)}, {0, 1, 0});
        }
    }
    void button(double stem) {
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            const double reach = std::fabs(px(i));
            s.strip(v(0, py(i), 0), v(px(i) < 0 ? -1 : 1, 0, 0), {{x1 - 0.1, 1.9}, {reach, 1.7}, {reach, 0.9}, {reach, -kBelow}}, 0.7, 0.25);
        }
        s.paint(kBlack);
        s.block(x0, y0, 0.1, x1, y1, 3.3);
        s.paint(0xb9bec4, Surface::Metal);
        s.block(x0 + 0.05, y0 + 0.05, 3.3, x1 - 0.05, y1 - 0.05, 3.55);
        s.paint(kBlack, Surface::Plastic);
        s.lathe(v(0, 0, 3.55), {0, 0, 1}, {{1.75, 0}, {1.75, stem - 0.15}, {1.6, stem}, {0, stem}}, 24);
        for (double x : {-2.2, 2.2})
            for (double y : {-2.2, 2.2}) s.lathe(v(x, y, 3.55), {0, 0, 1}, {{0.45, 0}, {0.4, 0.15}, {0, 0.2}}, 10);
    }
    void slide() {
        legs(0.4);
        s.paint(0xb9bec4, Surface::Metal);
        s.block(x0, y0, 0.2, x1, y1, 4.4, 0.08);
        s.paint(0x17181a);
        s.block(-2, -0.9, 4.4, 2, 0.9, 4.43);
        s.paint(kBlack, Surface::Plastic);
        s.block(-1.9, -0.75, 4.43, -0.1, 0.75, 7.4, 0.08);
    }
    void trimmer() {
        legs(0.5);
        s.paint(0x2f62b5, Surface::Plastic);
        s.block(x0, y0, 0.3, x1, y1, 10.2);
        s.paint(0xc79a3c, Surface::Metal);
        s.lathe(v(x0 + 1.4, 0, 10.2), {0, 0, 1}, {{1.15, 0}, {1.15, 1.3}, {0, 1.3}}, 18);
        s.paint(0x5d4517);
        s.stroke(v(x0 + 0.5, 0, 11.52), v(x0 + 2.3, 0, 11.52), {0, 0, 1}, 0.4);
        s.paint(0xe8edf5);
        s.text(look.value ? resistorCode(*look.value) : mark, v(0.6, y1, 6), {1, 0, 0}, {0, 0, -1}, 1.4, 7);
    }
    // Plastic or metal shaft with fine teeth and a slot, from `o` along `axis`.
    // `across` is where the slot points.
    void knurled(Vec3 o, Vec3 axis, Vec3 across, double r, double from, double to, std::uint32_t colour, std::uint32_t dark) {
        const Vec3 side = axis.cross(across);
        auto at = [&](double turn, double h) { return o + (across * float(std::cos(turn)) + side * float(std::sin(turn))) * float(r + 0.02) + axis * float(h); };
        s.paint(colour, Surface::Metal);
        s.lathe(o, axis, {{r, from}, {r, to - 0.4}, {r - 0.4, to}, {0, to}}, 24);
        s.paint(dark);
        const int teeth = 18;
        for (int i = 0; i < teeth; ++i) {
            const double t = 2 * M_PI * (i + 0.5) / teeth;
            s.stroke(at(t, from + 0.4), at(t, to - 0.5), across * float(std::cos(t)) + side * float(std::sin(t)), 0.32);
        }
        for (int way : {-1, 1}) s.stroke(at(way < 0 ? M_PI : 0, to - 5.5), at(way < 0 ? M_PI : 0, to - 0.4), across * float(way), 0.8);
        s.stroke(o + axis * float(to + 0.02) - across * float(r - 0.4), o + axis * float(to + 0.02) + across * float(r - 0.4), axis, 0.8);
    }
    // The round one with three terminals. Drawn lying down, with the shaft up
    // and the terminals towards +y, and then turned if it stands on its legs.
    void potentiometer(bool standing) {
        const std::size_t first = s.mesh.size();
        const double cy = -12.5, r = 8.5, front = 8.0, sheet = 6.6;
        const Vec3 o = v(0, cy, 0);
        // Brown board that carries the terminals, with their rivets.
        s.paint(0x8a5a2e);
        s.block(-7.2, cy + 4, sheet - 0.5, 7.2, -1.9, sheet + 0.5);
        for (int i = 0; i < 3; ++i) {
            const double x = px(std::size_t(i));
            s.paint(kTin, Surface::Metal);
            s.lathe(v(x, -3.0, sheet + 0.5), {0, 0, 1}, {{0.95, 0}, {0.8, 0.45}, {0, 0.5}}, 14);
            if (standing) {
                s.strip(v(x, 0, 0), {0, 1, 0}, {{-3.6, sheet - 0.62}, {-1.0, sheet - 0.62}}, 2.2, 0.25);
                s.strip(v(x, 0, 0), {0, 1, 0}, {{-1.0, sheet - 0.62}, {kBelow, sheet - 0.62}}, 0.95, 0.3);
            } else {
                s.strip(v(x, 0, 0), {0, 1, 0}, {{-3.6, sheet - 0.62}, {-0.6, sheet - 0.62}, {0, sheet - 1.3}, {0, 1.6}}, 2.2, 0.25);
                s.strip(v(x, 0, 0), {0, 1, 0}, {{0, 1.6}, {0, -kBelow}}, 0.95, 0.3);
            }
        }
        // Can behind the board of the terminals, plate and threaded neck in front.
        s.paint(0xb4b9bf, Surface::Metal);
        s.lathe(o, {0, 0, 1}, {{0, 0.3}, {r - 1.1, 0.3}, {r - 0.3, 1.0}, {r - 0.3, sheet - 0.5}}, 36);
        s.lathe(o, {0, 0, 1}, {{r - 0.3, sheet - 0.5}, {r, sheet - 0.3}, {r, front - 0.4}, {r - 0.4, front}, {0, front}}, 36);
        s.paint(0x3a2412);
        if (look.value) s.text("B" + shortValue(*look.value), v(0, cy + 6.7, front), {1, 0, 0}, {0, 1, 0}, 1.7, 7);
        s.paint(0xa9aeb4, Surface::Metal);
        s.block(-r + 0.3, cy - 1.2, front, -r + 0.9, cy + 1.2, front + 2.2); // keeps it from turning in the panel
        s.paint(0xc2a35c, Surface::Metal);
        std::vector<Solid::Ring> thread;
        for (int i = 0; i <= 16; ++i) thread.push_back({i % 2 ? 3.5 : 3.2, front + 6.6 * i / 16});
        thread.push_back({3.0, front + 6.6});
        s.lathe(o, {0, 0, 1}, thread, 24);
        s.paint(kTin, Surface::Metal);
        s.lathe(o, {0, 0, 1}, {{3.3, front + 1.3}, {5.9, front + 1.3}, {5.9, front + 1.8}, {3.3, front + 1.8}}, 28); // washer
        std::vector<std::pair<double, double>> hex;
        for (int i = 0; i < 6; ++i) hex.push_back({5.7 * std::cos(M_PI * i / 3 + 0.2), cy + 5.7 * std::sin(M_PI * i / 3 + 0.2)});
        s.prism(hex, front + 1.8, front + 3.9);
        // The neck shows again above the nut.
        s.paint(0xc2a35c, Surface::Metal);
        s.lathe(o, {0, 0, 1}, {{3.5, front + 3.92}, {3.2, front + 4.2}, {3.5, front + 4.5}}, 24);
        knurled(o, {0, 0, 1}, v(0.77, 0.64, 0), 3.0, front + 6.6, front + 16.5, 0xd2d6da, 0x7d8288);
        if (!standing) return;
        const float back = float(sheet - 0.62);
        for (std::size_t i = first; i < s.mesh.size(); ++i)
            for (int k = 0; k < 3; ++k) {
                Vec3 &p = s.mesh[i].p[k], &n = s.mesh[i].n[k];
                p = {p.x, p.z - back, -p.y};
                n = {n.x, n.z, -n.y};
            }
    }
    // 10000 -> "10K", as potentiometers are marked.
    static std::string shortValue(double ohms) {
        const char* unit = "";
        if (ohms >= 999999) ohms /= 1e6, unit = "M";
        else if (ohms >= 999) ohms /= 1e3, unit = "K";
        char text[32];
        const long tenths = std::lround(ohms * 10);
        if (tenths % 10) std::snprintf(text, sizeof text, "%ld.%ld%s", tenths / 10, tenths % 10, unit);
        else std::snprintf(text, sizeof text, "%ld%s", tenths / 10, unit);
        return text;
    }
    void smallPotentiometer() {
        const double cy = -7.5, high = 6.8;
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < 3; ++i)
            s.strip(v(px(i), 0, 0), {0, 1, 0}, {{-1.6, 2.2}, {-0.4, 2.2}, {0, 1.8}, {0, -kBelow}}, 0.75, 0.3);
        for (double x : {-1.0, 1.0}) { // tabs that hold it
            s.block(x * 4.55 - 0.2, -7.8, -kBelow, x * 4.55 + 0.2, -6.2, 1.0);
            s.block(std::min(x * 4.75, x * 5.05), -9.2, 0.8, std::max(x * 4.75, x * 5.05), -4.8, high - 0.3);
        }
        s.paint(0x2c6f58, Surface::Plastic);
        s.block(x0 + 0.15, y0, 0.3, x1 - 0.15, y1, 4.6);
        s.paint(0xb4b9bf, Surface::Metal);
        s.block(x0 + 0.1, y0 + 0.1, 4.6, x1 - 0.1, y1 - 0.6, high, 0.25);
        s.paint(0x2a2c30, Surface::Plastic);
        s.lathe(v(0, cy, high), {0, 0, 1}, {{3.6, 0}, {3.6, 1.2}, {3.3, 1.4}, {0, 1.4}}, 28);
        knurled(v(0, cy, 0), {0, 0, 1}, {0, 1, 0}, 3.0, high + 1.4, 20, 0xd2d6da, 0x7d8288);
    }
    void slider() {
        const double cy = (y0 + y1) / 2, high = 6.5, travel = 22.5;
        legs(0.5);
        s.paint(0xb4b9bf, Surface::Metal);
        s.block(x0, y0, 0.2, x1, y1, high, 0.12);
        s.paint(0x141518);
        s.stroke(v(-travel - 2.5, cy, high + 0.02), v(travel + 2.5, cy, high + 0.02), {0, 0, 1}, 1.7);
        s.paint(0x8d9298, Surface::Metal);
        for (double x : {x0 + 2.2, x1 - 2.2}) s.lathe(v(x, cy, high + 0.01), {0, 0, 1}, {{1.0, 0}, {0.85, 0.35}, {0, 0.4}}, 14);
        s.paint(0x2a2c30, Surface::Plastic);
        s.block(-2, cy - 0.6, high, 2, cy + 0.6, high + 6);
        s.block(-5.5, cy - 3.4, high + 5, 5.5, cy + 3.4, high + 11, 0.7); // cap
        s.paint(0xf2f3f4);
        s.stroke(v(0, cy - 2.6, high + 11.02), v(0, cy + 2.6, high + 11.02), {0, 0, 1}, 0.7);
    }
    void roundTrimmer() {
        legs(0.8);
        s.paint(0x2f62b5, Surface::Plastic);
        s.lathe(v(0, 0, 0.4), {0, 0, 1}, {{0, 0}, {3.2, 0}, {3.2, 2.0}, {2.9, 2.3}, {0, 2.3}}, 30);
        s.block(-3.2, -3.5, 0.4, 3.2, -1.2, 2.2);
        s.paint(0xeeeae0, Surface::Plastic);
        s.lathe(v(0, 0, 2.7), {0, 0, 1}, {{2.45, 0}, {2.45, 1.0}, {2.2, 1.25}, {0, 1.25}}, 28);
        s.paint(0x4d4a44); // cross for the screwdriver
        s.stroke(v(-1.5, 0, 3.97), v(1.5, 0, 3.97), {0, 0, 1}, 0.6);
        s.stroke(v(0, -1.5, 3.97), v(0, 1.5, 3.97), {0, 0, 1}, 0.6);
        s.stroke(v(-0.32, -1.95, 3.97), v(0.32, -1.95, 3.97), {0, 0, 1}, 0.35);
    }
    void squareTrimmer() {
        const double high = 4.9, cy = 0.9;
        legs(0.5);
        s.paint(0x2f62b5, Surface::Plastic);
        s.block(x0, y0, 0.4, x1, y1, high, 0.12);
        s.paint(0xf1eee4, Surface::Plastic);
        s.lathe(v(0, cy, high), {0, 0, 1}, {{2.1, 0}, {2.1, 0.25}, {1.95, 0.35}, {0, 0.35}}, 28);
        s.paint(0x4d4a44);
        s.stroke(v(-1.6, cy, high + 0.37), v(1.6, cy, high + 0.37), {0, 0, 1}, 0.6);
        s.stroke(v(0, cy - 1.6, high + 0.37), v(0, cy, high + 0.37), {0, 0, 1}, 0.6);
        if (!look.value) return;
        s.paint(0xe8edf5);
        s.text(resistorCode(*look.value), v(0, -2.9, high), {1, 0, 0}, {0, 1, 0}, 1.6, 7);
    }
    void film() {
        const double high = 6.7;
        legs(0.5);
        s.paint(0xb3271f, Surface::Plastic);
        s.block(x0, y0, 0.3, x1, y1, high, 0.12);
        if (!look.value) return;
        s.paint(0xf2f3f4);
        for (int way : {-1, 1}) s.text(capacitorCode(*look.value), v(0, way * y1 * 0.985, high * 0.55), {float(way), 0, 0}, {0, 0, -1}, 1.9, 6);
    }
    void largeButton() {
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < f.pads.size(); ++i)
            s.strip(v(0, py(i), 0), v(px(i) < 0 ? -1 : 1, 0, 0), {{x1 - 0.3, 1.9}, {6.05, 1.8}, {6.25, 1.4}, {6.25, -kBelow}}, 1.0, 0.3);
        s.paint(kBlack);
        s.block(x0, y0, 0.1, x1, y1, 3.4);
        s.paint(0xb9bec4, Surface::Metal);
        s.block(x0 + 0.1, y0 + 0.1, 3.4, x1 - 0.1, y1 - 0.1, 3.7);
        s.paint(kBlack, Surface::Plastic);
        for (double x : {-4.6, 4.6})
            for (double y : {-4.6, 4.6}) s.lathe(v(x, y, 3.7), {0, 0, 1}, {{0.7, 0}, {0.6, 0.25}, {0, 0.3}}, 12);
        s.block(-1.9, -1.9, 3.7, 1.9, 1.9, 6.0);
        s.paint(0xd8362c, Surface::Plastic);
        s.lathe(v(0, 0, 5.6), {0, 0, 1}, {{0, 0}, {5.0, 0}, {5.0, 1.0}, {4.7, 1.0}, {4.7, 4.3}, {4.3, 4.8}, {0, 4.8}}, 36);
    }
    void toggle() {
        const double high = 9.6;
        s.paint(kTin, Surface::Metal);
        for (std::size_t i = 0; i < f.pads.size(); ++i) s.block(px(i) - 0.7, -0.35, -kBelow, px(i) + 0.7, 0.35, 0.6);
        s.paint(0x2c5aa8, Surface::Plastic);
        s.block(x0, y0, 0.4, x1, y1, high - 0.8);
        s.paint(0xb9bec4, Surface::Metal);
        s.block(x0, y0 - 0.05, high - 0.8, x1, y1 + 0.05, high);
        for (double x : {x0, x1}) s.block(x - 0.12, -1.6, high - 5, x + 0.12, 1.6, high - 0.1);
        std::vector<Solid::Ring> thread;
        for (int i = 0; i <= 18; ++i) thread.push_back({i % 2 ? 3.0 : 2.75, high + 8.6 * i / 18});
        thread.push_back({1.9, high + 8.6});
        s.lathe(v(0, 0, 0), {0, 0, 1}, thread, 24);
        std::vector<std::pair<double, double>> hex;
        for (int i = 0; i < 6; ++i) hex.push_back({4.6 * std::cos(M_PI * i / 3), 4.6 * std::sin(M_PI * i / 3)});
        s.prism(hex, high + 2.2, high + 4.0);
        s.paint(0x141518);
        s.lathe(v(0, 0, high + 8.55), {0, 0, 1}, {{2.0, 0}, {0, 0}}, 20);
        // The lever leans to one of the sides.
        s.paint(0xd2d6da, Surface::Metal);
        s.lathe(v(0.3, 0, high + 7.5), v(-0.21, 0, 0.98), {{1.05, 0}, {1.45, 9.4}, {1.2, 10.2}, {0, 10.4}}, 20);
    }
    void bridge(double high) {
        legs(3);
        s.paint(kBlack);
        s.block(x0, y0, 2.6, x1, y1, high, 0.1);
        s.paint(kPrint);
        const char* const signs[] = {"+", "~", "~", "-"};
        for (std::size_t i = 0; i < f.pads.size() && i < 4; ++i) {
            const double x = px(i);
            if (*signs[i] == '~') { // not in the font
                s.stroke(v(x - 0.7, y1 + 0.02, 5.0), v(x - 0.25, y1 + 0.02, 5.4), {0, 1, 0}, 0.22);
                s.stroke(v(x - 0.25, y1 + 0.02, 5.4), v(x + 0.25, y1 + 0.02, 5.0), {0, 1, 0}, 0.22);
                s.stroke(v(x + 0.25, y1 + 0.02, 5.0), v(x + 0.7, y1 + 0.02, 5.4), {0, 1, 0}, 0.22);
            } else {
                s.text(signs[i], v(x, y1, 5.2), {1, 0, 0}, {0, 0, -1}, 1.6, 2);
            }
        }
        s.text(mark, v(0, y1, high * 0.7), {1, 0, 0}, {0, 0, -1}, 1.8, 12);
    }
    void digits(int n) {
        legs(0.5);
        const double h = 8;
        s.paint(0xe4e6e8);
        s.block(x0, y0, 0.2, x1, y1, h - 0.1);
        s.paint(0x1a1b1d, Surface::Plastic);
        s.block(x0, y0, h - 0.1, x1, y1, h);
        // Not lit, a segment is pale, with a hint of its colour.
        const std::uint32_t c = ledColour(look.colour);
        auto mix = [&](int shift) { return ((((c >> shift) & 255) * 2 + 0xd0 * 3) / 5) << shift; };
        s.paint(mix(16) | mix(8) | mix(0));
        const double pitch = (x1 - x0) / n, w = 3.3, t = 6.0, lean = 0.12, z = h + 0.02;
        for (int d = 0; d < n; ++d) {
            const double cx = x0 + pitch * (d + 0.5) - 0.5;
            auto at = [&](double x, double y) { return v(cx + x - y * lean, y, z); };
            auto bar = [&](double ax, double ay, double bx, double by) { s.stroke(at(ax, ay), at(bx, by), {0, 0, 1}, 1.15); };
            const double g = 0.85;
            for (double y : {-t, 0.0, t}) bar(-w + g, y, w - g, y);
            for (double x : {-w, w}) {
                bar(x, -t + g, x, -g);
                bar(x, g, x, t - g);
            }
            s.lathe(at(w + 1.7, t), {0, 0, 1}, {{0.7, 0}, {0, 0}}, 12);
        }
    }

    // --- ready-made boards

    void shield(double sx0, double sy0, double sx1, double sy1, double z, double h) {
        s.paint(0xc3c7cb, Surface::Metal);
        s.block(sx0, sy0, z, sx1, sy1, z + h, 0.12);
        s.paint(0x4c5056);
        s.text(mark, v((sx0 + sx1) / 2, (sy0 + sy1) / 2, z + h), {1, 0, 0}, {0, 1, 0}, 1.7, (sx1 - sx0) * 0.85);
    }
    // Zigzag of the antenna printed on the end of a radio module.
    void antenna(double ax0, double ay0, double ax1, double ay1, double z) {
        s.paint(kGold, Surface::Metal);
        const int turns = 7;
        const double step = (ax1 - ax0) / turns;
        for (int i = 0; i < turns; ++i) {
            const double x = ax0 + step * i, a = i % 2 ? ay1 : ay0;
            s.stroke(v(x, ay0, z), v(x, ay1, z), {0, 0, 1}, 0.45);
            s.stroke(v(x, a, z), v(x + step, a, z), {0, 0, 1}, 0.45);
        }
        s.stroke(v(ax1, ay0, z), v(ax1, ay1, z), {0, 0, 1}, 0.45);
    }
    void radioModule() {
        s.paint(0x20262e);
        s.block(x0, y0, 0.05, x1, y1, 0.85);
        s.paint(kGold, Surface::Metal);
        for (const Pad& p : f.pads) {
            const Box b = p.shape().bounds();
            const double ax = std::max(x0, toMm(b.x0)), bx = std::min(x1, toMm(b.x1)), ay = std::max(y0, toMm(b.y0)), by = std::min(y1, toMm(b.y1));
            const bool edge = toMm(b.x0) < x0 || toMm(b.x1) > x1 || toMm(b.y1) > y1;
            if (edge) s.block(ax - (toMm(b.x0) < x0 ? 0.02 : 0), ay, 0.03, bx + (toMm(b.x1) > x1 ? 0.02 : 0), by + (toMm(b.y1) > y1 ? 0.02 : 0), 0.87);
        }
        const double end = f.hasAntenna() ? toMm(f.antenna.y1) : y0;
        if (f.hasAntenna()) antenna(x0 + 1.5, y0 + 1, x1 - 1.5, end - 1.4, 0.87);
        shield(x0 + 1.1, end + 0.3, x1 - 1.1, y1 - 1.5, 0.85, 2.3);
    }
    void readyBoard() {
        const double low = 2.54, high = low + 1.6;
        for (std::size_t i = 0; i < f.pads.size(); ++i) {
            s.paint(kGold, Surface::Metal);
            s.block(px(i) - 0.32, py(i) - 0.32, -kBelow, px(i) + 0.32, py(i) + 0.32, high + 0.7);
            s.paint(kTin, Surface::Metal);
            s.lathe(v(px(i), py(i), high), {0, 0, 1}, {{0.85, 0.02}, {0.5, 0.3}, {0.34, 0.75}}, 10);
        }
        s.paint(kBlack);
        for (double x : {px(0), px(f.pads.size() - 1)}) s.block(x - 1.2, y0, 0.02, x + 1.2, y1, low);
        s.paint(0x1d3d63, Surface::Plastic);
        s.block(x0, y0, low, x1, y1, high);
        const double in = std::max(2.0, x1 - 3.4), length = y1 - y0;
        // The plug hangs a little over the end away from pin 1.
        s.paint(0xc3c7cb, Surface::Metal);
        s.block(-std::min(4.0, in), y1 - 5.2, high, std::min(4.0, in), y1 + 0.8, high + 2.7, 0.1);
        if (mark.find("ESP") != std::string::npos && in > 7.5 && length > 34) {
            s.paint(0x20262e);
            s.block(-9, y0 + 0.5, high, 9, y0 + 26, high + 0.8);
            antenna(-7.5, y0 + 1.5, 7.5, y0 + 5, high + 0.82);
            shield(-8, y0 + 6.8, 8, y0 + 24.5, high + 0.8, 2.3);
        } else {
            const double half = std::min({in, length * 0.18, 5.0}), cy = y0 + length * 0.42;
            s.paint(kBlack);
            s.block(-half, cy - half, high + 0.1, half, cy + half, high + 1.2, 0.1);
            s.paint(kPrint);
            s.text(mark, v(0, cy, high + 1.2), {1, 0, 0}, {0, 1, 0}, 1.3, half * 1.7);
        }
    }

    // --- a footprint of the user: only its outline is known

    void unknown() {
        const double w = x1 - x0, h = y1 - y0;
        if (w <= 0 || h <= 0) return legs(3);
        if (f.surfaceMount()) return flatChip(std::clamp(std::min(w, h) * 0.3, 0.9, 3.0), 0.08, std::min(w, h) * 0.25, h > w, true);
        // Two upright rows beside the body: a chip with legs.
        const bool rows = f.pads.size() >= 4 && std::all_of(f.pads.begin(), f.pads.end(), [&](const Pad& p) {
            return !p.plated || (p.drill && (toMm(p.pos.x) < x0 || toMm(p.pos.x) > x1));
        });
        if (rows) return dualInLine(0.5, 3.8);
        const double top = std::clamp(std::min(w, h) * 0.7, 3.0, 12.0);
        legs(0.6);
        s.paint(0x3a4048, Surface::Plastic);
        s.block(x0, y0, 0.1, x1, y1, top, std::min({0.3, w * 0.1, h * 0.1}));
        printTop(top, std::min(2.0, std::min(w, h) * 0.35), h > w * 1.3);
    }

    void build() {
        const std::string& id = part.footprint;
        const std::string family = id.substr(0, id.find('-'));
        if (id == "HOLE-3.2" || f.pads.empty()) return;
        if (id == "R-AXIAL" || id == "R-AXIAL-S" || id == "R-AXIAL-L") resistor();
        else if (id == "R-POWER") cement();
        else if (id == "R-0603" || id == "R-0805" || id == "R-1206" || id == "R-2512") chip(false, part.kind == "capacitor" || part.kind == "inductor");
        else if (id == "LED-0805" || id == "LED-1206") chip(true, false);
        else if (id == "LED-3020") plcc();
        else if (id == "LED-RECT") rectangularLed();
        else if (id == "C-DISC" || id == "C-DISC-L") disc();
        else if (id == "HC49" || id == "HC49-S") crystal(id == "HC49" ? 13.0 : 3.5);
        else if (id == "C-MLCC") multilayer();
        else if (id == "CP-SMD-6.3" || id == "CP-SMD-10") smdCan();
        else if (id == "TANT-5") drop();
        else if (id == "TANT-A" || id == "TANT-B") moulded(id == "TANT-A" ? 1.6 : 1.9, 0xe0a63a, 0x5a3a16);
        else if (id == "L-TOROID") toroid();
        else if (id == "L-SMD-7" || id == "L-SMD-12") shieldedCoil();
        else if (id == "SMA" || id == "SMB") moulded(2.3, kBlack, 0xc4c8cc);
        else if (id == "MINIMELF") glassSmd();
        else if (family == "CP") electrolytic();
        else if (id == "L-RADIAL") drum();
        else if (id == "DO-35" || id == "DO-41" || id == "DO-201") diode(id == "DO-35");
        else if (id == "LED-3" || id == "LED-5" || id == "LED-8" || id == "LED-10") led(std::atof(id.c_str() + 4));
        else if (id == "TO-92") to92();
        else if (id == "TO-220") to220();
        else if (id == "TO-220-H") to220Lying();
        else if (id == "TO-126") plate(3.0, 10.8, 1.6, 7.2, 0.5, 0.8);
        else if (id == "TO-247") plate(4.0, 20.8, 1.8, 15.0, 1.5, 1.2);
        else if (id == "TO-3") to3();
        else if (id == "TO-252" || id == "TO-263") powerSmd();
        else if (id == "SOT-89") flatChip(1.5, 0.05, 0.8, true, false);
        else if (id == "SOT-23-5") flatChip(1.1, 0.08, 0.6, true, true);
        else if (id == "SOD-123") {
            flatChip(1.1, 0.05, 0.6, false, false);
            s.paint(kPrint);
            s.stroke(v(x0 + 0.45, y0 + 0.25, 1.11), v(x0 + 0.45, y1 - 0.25, 1.11), {0, 0, 1}, 0.3); // cathode
        } else if (id == "SOT-23") flatChip(1.05, 0.08, 0.6, true, false);
        else if (id == "SOT-223") flatChip(1.7, 0.08, 1.1, true, false);
        else if (id == "TQFP-100") flatChip(1.2, 0.1, 1.5, false, true);
        else if (id == "TQFP-32" || id == "TQFP-44") flatChip(1.0, 0.1, id == "TQFP-32" ? 0.9 : 1.2, false, true);
        else if (id == "LQFP-48") flatChip(1.5, 0.1, 0.9, false, true);
        else if (family == "SOIC") flatChip(id.back() == 'W' ? 2.3 : 1.65, 0.15, id.back() == 'W' ? 1.4 : 1.1, true, true);
        else if (family == "DIP" && id.back() == 'S') socketed();
        else if (family == "DIP") dualInLine(0.5, 3.8);
        else if (family == "HEADER" || family == "HEADER2") header();
        else if (family == "SOCKET" || family == "SOCKET2") socket();
        else if (family == "JST") jst(id.rfind("JST-PH", 0) == 0);
        else if (id == "JACK-DC") dcJack();
        else if (id == "JACK-P2") audioJack();
        else if (family == "USB") usbC();
        else if (family == "TERMINAL" || family == "TERMINAL35") terminal();
        else if (family == "HEADERA") angledHeader();
        else if (id == "BAT-2032") coinHolder();
        else if (id == "BAT-AAA") cellHolder(10.5, 44.5, 0x2f7d4a, "AAA 1,5V");
        else if (id == "BAT-18650") cellHolder(18.5, 65, 0x2f62b5, "18650 3,7V");
        else if (id == "TRAFO-EI30") boxedTransformer();
        else if (family == "MODULE") readyBoard();
        else if (family == "WROOM") radioModule();
        else if (id == "KBP" || id == "GBU") bridge(id == "KBP" ? 13.6 : 20.6);
        else if (id == "BR-ROUND") roundBridge();
        else if (id == "BR-DIP") dipBridge();
        else if (id == "BUTTON-6" || id == "BUTTON-6L") button(id == "BUTTON-6" ? 1.45 : 9.45);
        else if (id == "BUTTON-SMD") smdButton();
        else if (id == "SWITCH-DIP") dipSwitch();
        else if (id == "SLIDE") slide();
        else if (id == "POT-3296") trimmer();
        else if (id == "POT-16" || id == "POT-16H") potentiometer(id == "POT-16H");
        else if (id == "POT-9") smallPotentiometer();
        else if (id == "POT-SLIDE") slider();
        else if (id == "TRIM-3386") squareTrimmer();
        else if (id == "TRIM-6") roundTrimmer();
        else if (id == "C-FILM") film();
        else if (id == "BUTTON-12") largeButton();
        else if (id == "TOGGLE") toggle();
        else if (id == "SEG7" || id == "SEG7X4") digits(id == "SEG7" ? 1 : 4);
        else unknown();
    }
};

// From the axes of the footprint to the board.
void place(Mesh& all, Mesh&& mesh, const BoardPart& p) {
    const Vec3 at = v(toMm(p.pos.x), toMm(p.pos.y), 0);
    const bool below = p.side == Side::Bottom;
    auto turn = [&](Vec3 q) {
        if (below) q.x = -q.x, q.z = -q.z;
        for (int i = 0; i < (p.rotation & 3); ++i) q = {-q.y, q.x, q.z};
        return q;
    };
    const Vec3 surface = v(0, 0, below ? 0 : kBoardThickness);
    for (Triangle3& t : mesh) {
        for (int i = 0; i < 3; ++i) t.p[i] = turn(t.p[i]) + at + surface, t.n[i] = turn(t.n[i]);
        t.part = p.id;
        all.push_back(t);
    }
}

// Tin that climbs a leg, on the side away from the part.
void solder(Solid& s, Pt at, Coord pad, double leg, bool below) {
    const double r = toMm(pad) * 0.46, h = std::min(1.1, r * 1.2 + 0.15);
    s.paint(0xd4d8dc, Surface::Metal);
    s.lathe(v(toMm(at.x), toMm(at.y), below ? 0 : kBoardThickness), v(0, 0, below ? -1 : 1),
            {{r, 0.01}, {r * 0.86, h * 0.14}, {leg + (r - leg) * 0.42, h * 0.42}, {leg + (r - leg) * 0.14, h * 0.75}, {leg, h}}, 14);
}

const std::uint32_t kDigits[] = {0x17181a, 0x6b3d1e, 0xcf2b26, 0xe8792b, 0xeccb35, 0x2f9a4a, 0x2f5fc4, 0x7d469e, 0x84888d, 0xf1f1ee};
constexpr std::uint32_t kGoldBand = 0xc9a13b, kSilverBand = 0xb9bec4;

// value = digits x 10^zeros, with `count` digits.
struct Rounded {
    int digits = 0, zeros = 0;
};
std::optional<Rounded> rounded(double value, int count) {
    if (!(value > 0) || !std::isfinite(value)) return std::nullopt;
    Rounded r;
    r.zeros = int(std::floor(std::log10(value) + 1e-9)) - count + 1;
    r.digits = int(std::lround(value / std::pow(10.0, r.zeros)));
    if (r.digits >= int(std::lround(std::pow(10.0, count)))) r.digits /= 10, ++r.zeros;
    return r;
}

} // namespace

std::vector<std::uint32_t> resistorBands(double ohms) {
    const auto three = rounded(ohms, 3);
    if (!three) return {};
    const bool fine = three->digits % 10 != 0;
    const Rounded r = fine ? *three : *rounded(ohms, 2);
    if (r.zeros < -2 || r.zeros > 9) return {};
    std::vector<std::uint32_t> bands;
    if (fine) bands.push_back(kDigits[r.digits / 100]);
    bands.push_back(kDigits[r.digits / 10 % 10]);
    bands.push_back(kDigits[r.digits % 10]);
    bands.push_back(r.zeros == -1 ? kGoldBand : r.zeros == -2 ? kSilverBand : kDigits[r.zeros]);
    bands.push_back(fine ? kDigits[1] : kGoldBand); // 1 % or 5 %
    return bands;
}

std::string resistorCode(double ohms) {
    const auto r = rounded(ohms, 2);
    if (!r || r->zeros > 9) return {};
    return r->zeros < 0 ? withPoint(ohms, 'R') : std::to_string(r->digits) + std::to_string(r->zeros);
}

std::string capacitorCode(double farads) {
    const double pico = farads * 1e12;
    const auto r = rounded(pico, 2);
    if (!r || r->zeros > 9) return {};
    if (r->zeros < 0) return std::fabs(pico - std::round(pico)) < 0.05 ? std::to_string(int(std::lround(pico))) : withPoint(pico, '.');
    return std::to_string(r->digits) + std::to_string(r->zeros);
}

Mesh partModel(const BoardPart& p, const PartLook& look) {
    PartMaker m(p, look);
    m.build();
    return std::move(m.s.mesh);
}

Mesh boardModel(const Board& b, const ModelOptions& options) {
    Solid s;
    const double top = kBoardThickness;
    const std::uint32_t core = b.rules.preset == Rules::Preset::HomeMade ? 0xb98d55 : 0xb9ad77;
    s.paint(core);
    const auto edge = boardEdge(b);
    double turning = 0; // which side of the line is out
    for (std::size_t i = 0; i < edge.size(); ++i) {
        const Pt p = edge[i], q = edge[(i + 1) % edge.size()];
        turning += toMm(p.x) * toMm(q.y) - toMm(q.x) * toMm(p.y);
    }
    for (std::size_t i = 0; i < edge.size(); ++i) {
        const Pt p = edge[i], q = edge[(i + 1) % edge.size()];
        const Vec3 a = v(toMm(p.x), toMm(p.y), 0), d = v(toMm(q.x), toMm(q.y), 0), up = v(0, 0, top);
        s.face({a, d, d + up, a + up}, turning > 0 ? v(d.y - a.y, a.x - d.x, 0) : v(a.y - d.y, d.x - a.x, 0));
    }

    const auto copper = b.copper();
    for (const Copper& c : copper) {
        if (!c.drill) continue;
        // One sided boards have no metal in the holes.
        if (c.plated && b.rules.layers > 1) s.paint(kTin, Surface::Metal);
        else s.paint(core);
        const auto rim = c.hole().polygon();
        const Vec3 mid = v(toMm(c.at.x), toMm(c.at.y), 0);
        for (std::size_t i = 0; i < rim.size(); ++i) {
            const Pt p = rim[i], q = rim[(i + 1) % rim.size()];
            const Vec3 a = v(toMm(p.x), toMm(p.y), 0), d = v(toMm(q.x), toMm(q.y), 0), up = v(0, 0, top);
            s.face({a, d, d + up, a + up}, mid - (a + d) * 0.5f);
        }
    }
    if (!options.parts) return std::move(s.mesh);

    for (const BoardPart& p : b.parts) {
        if (p.footprint.empty()) continue;
        place(s.mesh, partModel(p, options.look ? options.look(p) : PartLook{}), p);
        if (p.footprint == "HOLE-3.2") continue;
        const std::size_t first = s.mesh.size();
        for (const Copper& c : b.padCopper(p))
            if (c.drill && c.plated) {
                const Box k = c.shape.bounds();
                solder(s, c.at, std::min(k.width(), k.height()), std::max(0.2, toMm(c.drill) * 0.34), b.rules.layers > 1 ? p.side == Side::Top : b.rules.copper == Side::Bottom);
            }
        for (std::size_t i = first; i < s.mesh.size(); ++i) s.mesh[i].part = p.id;
    }
    // One side of copper: the tracks of the other are pieces of bare wire that
    // go through the board by the vias.
    if (b.rules.layers == 1 && b.rules.jumpers) {
        const bool above = b.rules.copper == Side::Bottom;
        const double z = above ? top + 0.45 : -0.45, end = above ? -1.2 : top + 1.2, r = 0.3;
        auto wire = [&](Vec3 from, Vec3 to) {
            s.paint(kTin, Surface::Metal);
            s.wire({from, to}, r);
        };
        for (const Track& t : b.tracks) {
            if (t.side == b.rules.copper) continue;
            wire(v(toMm(t.a.x), toMm(t.a.y), z), v(toMm(t.b.x), toMm(t.b.y), z));
            for (Pt p : {t.a, t.b}) s.lathe(v(toMm(p.x), toMm(p.y), z), {0, 0, 1}, {{0, -r}, {r * 0.7, -r * 0.7}, {r, 0}, {r * 0.7, r * 0.7}, {0, r}}, 8);
        }
        for (const Via& via : b.vias) {
            wire(v(toMm(via.pos.x), toMm(via.pos.y), end), v(toMm(via.pos.x), toMm(via.pos.y), z));
            solder(s, via.pos, via.size, r, above);
        }
    }
    return std::move(s.mesh);
}

ModelHeights modelHeights(const Mesh& m) {
    ModelHeights h;
    for (const Triangle3& t : m)
        for (Vec3 p : t.p) {
            h.above = std::max(h.above, double(p.z - float(kBoardThickness)));
            h.below = std::max(h.below, double(-p.z));
        }
    return h;
}

} // namespace simc::pcb

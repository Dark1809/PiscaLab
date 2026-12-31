// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "Solid.h"

#include "simc/pcb/StrokeFont.h"

#include <algorithm>
#include <cmath>

namespace simc::pcb {

float Vec3::length() const { return std::sqrt(dot(*this)); }
Vec3 Vec3::unit() const {
    const float l = length();
    return l > 0 ? *this * (1 / l) : *this;
}

namespace {
Vec3 v(double x, double y, double z) { return {float(x), float(y), float(z)}; }

// Two directions square to `axis` and to each other.
std::pair<Vec3, Vec3> across(Vec3 axis) {
    const Vec3 a = axis.unit();
    const Vec3 u = (std::fabs(a.z) < 0.9f ? a.cross({0, 0, 1}) : a.cross({0, 1, 0})).unit();
    return {u, a.cross(u)};
}
} // namespace

void Solid::face(const std::vector<Vec3>& c, Vec3 out) {
    const Vec3 n = out.unit();
    for (std::size_t i = 2; i < c.size(); ++i) mesh.push_back({{c[0], c[i - 1], c[i]}, {n, n, n}, rgb, alpha, surface, 0});
}

void Solid::block(double x0, double y0, double z0, double x1, double y1, double z1, double inset) {
    const double i = inset;
    const Vec3 a[4] = {v(x0, y0, z0), v(x1, y0, z0), v(x1, y1, z0), v(x0, y1, z0)};
    const Vec3 b[4] = {v(x0 + i, y0 + i, z1), v(x1 - i, y0 + i, z1), v(x1 - i, y1 - i, z1), v(x0 + i, y1 - i, z1)};
    face({a[0], a[1], a[2], a[3]}, {0, 0, -1});
    face({b[0], b[1], b[2], b[3]}, {0, 0, 1});
    const double h = z1 - z0;
    face({a[0], a[1], b[1], b[0]}, v(0, -h, i));
    face({a[1], a[2], b[2], b[1]}, v(h, 0, i));
    face({a[2], a[3], b[3], b[2]}, v(0, h, i));
    face({a[3], a[0], b[0], b[3]}, v(-h, 0, i));
}

void Solid::prism(const std::vector<std::pair<double, double>>& o, double z0, double z1) {
    std::vector<Vec3> low, high;
    double cx = 0, cy = 0;
    for (auto [x, y] : o) {
        low.push_back(v(x, y, z0));
        high.push_back(v(x, y, z1));
        cx += x / o.size(), cy += y / o.size();
    }
    face(low, {0, 0, -1});
    face(high, {0, 0, 1});
    for (std::size_t i = 0; i < o.size(); ++i) {
        const std::size_t j = (i + 1) % o.size();
        double nx = o[j].second - o[i].second, ny = o[i].first - o[j].first;
        if (nx * (o[i].first - cx) + ny * (o[i].second - cy) < 0) nx = -nx, ny = -ny;
        face({low[i], low[j], high[j], high[i]}, v(nx, ny, 0));
    }
}

void Solid::drilledPlate(double x0, double y0, double z0, double x1, double y1, double z1, double hx, double hz, double r) {
    // The outline is walked at the angles of the hole, corners included.
    std::vector<double> angles;
    for (int i = 0; i < 20; ++i) angles.push_back(2 * M_PI * i / 20);
    for (double x : {x0, x1})
        for (double z : {z0, z1}) {
            const double a = std::atan2(z - hz, x - hx);
            angles.push_back(a < 0 ? a + 2 * M_PI : a);
        }
    std::sort(angles.begin(), angles.end());
    auto edge = [&](double a) {
        const double c = std::cos(a), s = std::sin(a);
        double t = 1e9;
        if (c > 1e-9) t = std::min(t, (x1 - hx) / c);
        if (c < -1e-9) t = std::min(t, (x0 - hx) / c);
        if (s > 1e-9) t = std::min(t, (z1 - hz) / s);
        if (s < -1e-9) t = std::min(t, (z0 - hz) / s);
        return std::pair{hx + c * t, hz + s * t};
    };
    for (std::size_t i = 0; i < angles.size(); ++i) {
        const double a = angles[i], b = angles[(i + 1) % angles.size()];
        const auto [ax, az] = edge(a);
        const auto [bx, bz] = edge(b);
        const double ix = hx + r * std::cos(a), iz = hz + r * std::sin(a), jx = hx + r * std::cos(b), jz = hz + r * std::sin(b);
        for (double y : {y0, y1}) face({v(ix, y, iz), v(ax, y, az), v(bx, y, bz), v(jx, y, jz)}, v(0, y == y0 ? -1 : 1, 0));
        face({v(ix, y0, iz), v(jx, y0, jz), v(jx, y1, jz), v(ix, y1, iz)}, v(hx - (ix + jx) / 2, 0, hz - (iz + jz) / 2));
    }
    face({v(x0, y0, z0), v(x1, y0, z0), v(x1, y1, z0), v(x0, y1, z0)}, {0, 0, -1});
    face({v(x0, y0, z1), v(x1, y0, z1), v(x1, y1, z1), v(x0, y1, z1)}, {0, 0, 1});
    face({v(x0, y0, z0), v(x0, y1, z0), v(x0, y1, z1), v(x0, y0, z1)}, {-1, 0, 0});
    face({v(x1, y0, z0), v(x1, y1, z0), v(x1, y1, z1), v(x1, y0, z1)}, {1, 0, 0});
}

void Solid::lathe(Vec3 origin, Vec3 axis, const std::vector<Ring>& rings, int steps, double from, double to) {
    const Vec3 a = axis.unit();
    const auto [u, w] = across(a);
    // Slope of each piece of the outline: (outwards, along).
    std::vector<std::pair<double, double>> slope;
    for (std::size_t i = 1; i < rings.size(); ++i) {
        const double dr = rings[i].r - rings[i - 1].r, dh = rings[i].h - rings[i - 1].h, l = std::hypot(dr, dh);
        slope.push_back(l > 0 ? std::pair{dh / l, -dr / l} : std::pair{0.0, 0.0});
    }
    // Pieces that meet at a shallow angle are one smooth surface.
    auto normal = [&](std::size_t piece, std::size_t ring) {
        const auto s = slope[piece];
        const std::size_t other = ring == piece ? piece - 1 : piece + 1;
        if (other >= slope.size()) return s;
        const auto t = slope[other];
        return s.first * t.first + s.second * t.second > 0.75 ? std::pair{s.first + t.first, s.second + t.second} : s;
    };
    for (std::size_t k = 0; k + 1 < rings.size(); ++k) {
        const auto n0 = normal(k, k), n1 = normal(k, k + 1);
        for (int i = 0; i < steps; ++i) {
            Vec3 p[4], n[4];
            for (int j = 0; j < 2; ++j) {
                const double t = 2 * M_PI * (from + (to - from) * (i + j) / steps);
                const Vec3 d = u * float(std::cos(t)) + w * float(std::sin(t));
                p[j] = origin + d * float(rings[k].r) + a * float(rings[k].h);
                p[2 + j] = origin + d * float(rings[k + 1].r) + a * float(rings[k + 1].h);
                n[j] = (d * float(n0.first) + a * float(n0.second)).unit();
                n[2 + j] = (d * float(n1.first) + a * float(n1.second)).unit();
            }
            if (rings[k].r > 0) mesh.push_back({{p[0], p[1], p[2]}, {n[0], n[1], n[2]}, rgb, alpha, surface, 0});
            if (rings[k + 1].r > 0) mesh.push_back({{p[1], p[3], p[2]}, {n[1], n[3], n[2]}, rgb, alpha, surface, 0});
        }
    }
}

void Solid::cylinder(Vec3 a, Vec3 b, double r, int steps) {
    const double h = (b - a).length();
    lathe(a, b - a, {{0, 0}, {r, 0}, {r, h}, {0, h}}, steps);
}

void Solid::wire(const std::vector<Vec3>& p, double r, int steps) {
    if (p.size() < 2) return;
    std::vector<Vec3> ring, next;
    Vec3 u = across(p[1] - p[0]).first;
    for (std::size_t i = 0; i < p.size(); ++i) {
        const Vec3 in = (i ? p[i] - p[i - 1] : p[1] - p[0]).unit(), out = (i + 1 < p.size() ? p[i + 1] - p[i] : p[i] - p[i - 1]).unit();
        const Vec3 t = (in + out).length() > 0.01f ? (in + out).unit() : in;
        u = (u - t * u.dot(t)).unit(); // turns with the wire, without twisting
        const Vec3 w = t.cross(u);
        next.clear();
        for (int k = 0; k < steps; ++k) {
            const double a = 2 * M_PI * k / steps;
            next.push_back(u * float(std::cos(a)) + w * float(std::sin(a)));
        }
        std::vector<Vec3> rim;
        for (Vec3 d : next) rim.push_back(p[i] + d * float(r));
        if (i == 0 || i + 1 == p.size()) face(rim, i ? out : in * -1);
        for (int k = 0; i && k < steps; ++k) {
            const int l = (k + 1) % steps;
            const Vec3 a = p[i - 1] + ring[k] * float(r), b = p[i - 1] + ring[l] * float(r);
            mesh.push_back({{a, b, rim[k]}, {ring[k], ring[l], next[k]}, rgb, alpha, surface, 0});
            mesh.push_back({{b, rim[l], rim[k]}, {ring[l], next[l], next[k]}, rgb, alpha, surface, 0});
        }
        ring = next;
    }
}

void Solid::strip(Vec3 origin, Vec3 dir, const std::vector<std::pair<double, double>>& path, double width, double thick) {
    if (path.size() < 2) return;
    const Vec3 d = dir.unit(), side = Vec3{-d.y, d.x, 0} * float(width / 2);
    std::vector<Vec3> up, low, normals;
    for (std::size_t i = 0; i < path.size(); ++i) {
        auto turn = [&](std::size_t a, std::size_t b) {
            const double x = path[b].first - path[a].first, z = path[b].second - path[a].second, l = std::hypot(x, z);
            return std::pair{-z / l, x / l};
        };
        const auto before = i ? turn(i - 1, i) : turn(0, 1), after = i + 1 < path.size() ? turn(i, i + 1) : before;
        double nx = before.first + after.first, nz = before.second + after.second;
        const double l = std::hypot(nx, nz), stretch = 2 / std::max(0.8, l * l); // keeps the thickness on the bend
        nx *= stretch * thick / 2, nz *= stretch * thick / 2;
        const Vec3 at = origin + d * float(path[i].first) + v(0, 0, path[i].second);
        const Vec3 off = d * float(nx) + v(0, 0, nz);
        up.push_back(at + off);
        low.push_back(at - off);
        if (i) normals.push_back(d * float(before.first) + v(0, 0, before.second));
    }
    for (std::size_t i = 1; i < path.size(); ++i) {
        const Vec3 n = normals[i - 1];
        face({up[i - 1] - side, up[i - 1] + side, up[i] + side, up[i] - side}, n);
        face({low[i - 1] - side, low[i - 1] + side, low[i] + side, low[i] - side}, n * -1);
        face({up[i - 1] + side, up[i] + side, low[i] + side, low[i - 1] + side}, side);
        face({up[i - 1] - side, up[i] - side, low[i] - side, low[i - 1] - side}, side * -1);
    }
    face({up[0] - side, up[0] + side, low[0] + side, low[0] - side}, up[0] - up[1]);
    face({up.back() - side, up.back() + side, low.back() + side, low.back() - side}, up.back() - up[up.size() - 2]);
}

void Solid::stroke(Vec3 a, Vec3 b, Vec3 out, double width) {
    const Vec3 along = (b - a).unit() * float(width / 2), side = out.unit().cross(along);
    face({a - along - side, b + along - side, b + along + side, a - along + side}, out);
}

void Solid::text(const std::string& s, Vec3 middle, Vec3 right, Vec3 down, double height, double room) {
    if (s.empty()) return;
    // A thousand times larger, so that whole micrometres are fine enough.
    const Coord unit = 1000000;
    const double size = std::min(height, height * room / std::max(0.01, strokeWidth(s, unit) * height / unit));
    if (size < 0.25) return; // nobody would read it
    const double k = size / unit;
    const Vec3 out = right.cross(down); // towards who reads, as y points down
    const Vec3 at = middle + out * 0.02f;
    for (const auto& line : strokeText(s, {0, 0}, unit))
        for (std::size_t i = 1; i < line.size(); ++i)
            stroke(at + right * float(line[i - 1].x * k) + down * float(line[i - 1].y * k),
                   at + right * float(line[i].x * k) + down * float(line[i].y * k), out, size * 0.13);
}

} // namespace simc::pcb

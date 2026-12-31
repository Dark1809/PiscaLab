// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "Render3D.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <tuple>

namespace simc::ui {

using pcb::Surface;
using pcb::Triangle3;
using pcb::Vec3;

namespace {

constexpr double kDistance = 4.2; // of the eye, in radii of the scene
constexpr int kStrip = 32;        // rows drawn by one thread at a time

// The eye stays far and `focal` does the zoom: nothing is ever behind it.
struct Eye {
    Vec3 at, right, up, ahead;
    float focal, cx, cy;

    Eye(const Scene3D& s, const Camera3D& c, QSize size) {
        const auto a = Renderer3D::axes(c);
        right = a.right, up = a.up, ahead = a.back * -1;
        const float distance = float(kDistance * s.radius);
        at = s.middle + c.pan + a.back * distance;
        focal = float(Renderer3D::scale(s, c, size)) * distance;
        cx = size.width() / 2.0f, cy = size.height() / 2.0f;
    }
    // x, y on the screen and 1 / depth.
    Vec3 project(Vec3 p) const {
        const Vec3 d = p - at;
        const float w = 1 / d.dot(ahead);
        return {cx + focal * d.dot(right) * w, cy - focal * d.dot(up) * w, w};
    }
    Vec3 ray(float x, float y) const { return ahead * focal + right * (x - cx) + up * (cy - y); }
};

bool faces(const Triangle3& t, const Eye& e) {
    const Vec3 flat = (t.p[1] - t.p[0]).cross(t.p[2] - t.p[0]), out = t.n[0] + t.n[1] + t.n[2];
    const float side = flat.dot(e.at - t.p[0]);
    return flat.dot(out) > 0 ? side > 0 : side < 0;
}

struct Screen3 {
    Vec3 v[3];
    const Triangle3* t;
    float top, bottom;
};

struct Light {
    Vec3 key, half, fill;
    explicit Light(const Eye& e) {
        const Vec3 back = e.ahead * -1;
        key = (e.up * 0.55f + e.right * -0.4f + back * 0.9f).unit();
        fill = (e.right * 0.55f + back * 0.7f + e.up * -0.45f).unit();
        half = (key + back).unit();
    }
    QRgb shade(std::uint32_t rgb, Surface s, Vec3 n) const {
        const float l = n.length();
        if (l > 0) n = n * (1 / l);
        const float d = std::max(0.0f, n.dot(key)), f = std::max(0.0f, n.dot(fill));
        float g = std::max(0.0f, n.dot(half)), light = 0.38f + 0.6f * d + 0.22f * f, shine = 0;
        if (s != Surface::Dull) {
            const float g2 = g * g, g4 = g2 * g2, g8 = g4 * g4;
            if (s == Surface::Metal) light = 0.34f + 0.5f * d + 0.12f * f, shine = 95 * g8;
            else shine = 90 * g8 * g8 * g8;
        }
        auto part = [&](int shift) { return std::min(255, int(((rgb >> shift) & 255) * light + shine)); };
        return qRgb(part(16), part(8), part(0));
    }
};

QRgb blend(QRgb below, QRgb above, int alpha) {
    auto mix = [&](int a, int b) { return (a * (255 - alpha) + b * alpha) / 255; };
    return qRgb(mix(qRed(below), qRed(above)), mix(qGreen(below), qGreen(above)), mix(qBlue(below), qBlue(above)));
}

// Colour of the picture around a point, premultiplied, between four pixels.
bool sample(const QImage& im, float x, float y, QRgb& out) {
    x -= 0.5f, y -= 0.5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const int fx = int((x - x0) * 256), fy = int((y - y0) * 256);
    auto at = [&](int px, int py) {
        px = std::clamp(px, 0, im.width() - 1), py = std::clamp(py, 0, im.height() - 1);
        return reinterpret_cast<const QRgb*>(im.constScanLine(py))[px];
    };
    const QRgb c[4] = {at(x0, y0), at(x0 + 1, y0), at(x0, y0 + 1), at(x0 + 1, y0 + 1)};
    const int w[4] = {(256 - fx) * (256 - fy), fx * (256 - fy), (256 - fx) * fy, fx * fy};
    unsigned a = 0, r = 0, g = 0, b = 0;
    for (int i = 0; i < 4; ++i) a += qAlpha(c[i]) * w[i], r += qRed(c[i]) * w[i], g += qGreen(c[i]) * w[i], b += qBlue(c[i]) * w[i];
    a >>= 16;
    if (a < 128) return false;
    auto full = [&](unsigned v) { return std::min(255u, (v >> 16) * 255 / a); };
    out = qRgb(int(full(r)), int(full(g)), int(full(b)));
    return true;
}

bool pictureFaces(const Picture3D& p, const Eye& e) { return p.up ? e.at.z > p.z : e.at.z < p.z; }

} // namespace

Picture3D Picture3D::make(const QImage& image, QRectF area, float z, bool up) {
    Picture3D p{area, z, up, {image.convertToFormat(QImage::Format_ARGB32_Premultiplied)}};
    while (std::min(p.levels.back().width(), p.levels.back().height()) > 8) {
        const QImage& a = p.levels.back();
        QImage half(a.width() / 2, a.height() / 2, a.format());
        for (int y = 0; y < half.height(); ++y) {
            const QRgb* r0 = reinterpret_cast<const QRgb*>(a.constScanLine(2 * y));
            const QRgb* r1 = reinterpret_cast<const QRgb*>(a.constScanLine(2 * y + 1));
            QRgb* out = reinterpret_cast<QRgb*>(half.scanLine(y));
            for (int x = 0; x < half.width(); ++x) {
                // Two channels at a time.
                const QRgb q[4] = {r0[2 * x], r0[2 * x + 1], r1[2 * x], r1[2 * x + 1]};
                quint32 even = 0, odd = 0;
                for (QRgb c : q) even += c & 0xff00ff, odd += (c >> 8) & 0xff00ff;
                out[x] = ((even + 0x20002) >> 2 & 0xff00ff) | (((odd + 0x20002) >> 2 & 0xff00ff) << 8);
            }
        }
        p.levels.push_back(std::move(half));
    }
    return p;
}

Renderer3D::Axes Renderer3D::axes(const Camera3D& c) {
    const double y = c.yaw * M_PI / 180, p = c.pitch * M_PI / 180;
    // In axes with y upwards; the board has it downwards, so y changes sign.
    const Vec3 right{float(std::cos(y)), float(-std::sin(y)), 0};
    const Vec3 back{float(std::sin(y) * std::cos(p)), float(std::cos(y) * std::cos(p)), float(std::sin(p))};
    const Vec3 up{float(-std::sin(y) * std::sin(p)), float(-std::cos(y) * std::sin(p)), float(std::cos(p))};
    return {right, up, back};
}

double Renderer3D::scale(const Scene3D& s, const Camera3D& c, QSize size) {
    return c.zoom * std::min(size.width() * 0.56, size.height() * 0.62) / s.radius;
}

double Renderer3D::fit(const Scene3D& s, Camera3D c, QSize size) {
    c.zoom = 1;
    const Eye e(s, c, size);
    float wide = 1, tall = 1;
    auto see = [&](Vec3 p) {
        const Vec3 q = e.project(p);
        wide = std::max(wide, std::fabs(q.x - e.cx)), tall = std::max(tall, std::fabs(q.y - e.cy));
    };
    for (const Triangle3& t : s.mesh)
        for (Vec3 p : t.p) see(p);
    return 0.9 * std::min(e.cx / wide, e.cy / tall);
}

std::optional<int> Renderer3D::partAt(const Scene3D& s, const Camera3D& c, QSize size, QPointF q) {
    const Eye e(s, c, size);
    std::optional<int> found;
    float best = 0;
    const float x = float(q.x()), y = float(q.y());
    for (const Triangle3& t : s.mesh) {
        if (!faces(t, e)) continue;
        const Vec3 a = e.project(t.p[0]), b = e.project(t.p[1]), d = e.project(t.p[2]);
        const float area = (b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x);
        if (area == 0) continue;
        const float w1 = ((x - a.x) * (d.y - a.y) - (y - a.y) * (d.x - a.x)) / area, w2 = ((b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x)) / area;
        if (w1 < 0 || w2 < 0 || w1 + w2 > 1) continue;
        const float w = a.z + (b.z - a.z) * w1 + (d.z - a.z) * w2;
        if (w > best) best = w, found = t.part;
    }
    for (const Picture3D& p : s.pictures) {
        if (!pictureFaces(p, e)) continue;
        const Vec3 ray = e.ray(x, y);
        const float k = (p.z - e.at.z) / ray.z;
        if (!(k > 0)) continue;
        const Vec3 at = e.at + ray * k;
        if (p.area.contains(at.x, at.y) && 1 / (k * e.focal) > best) best = 1 / (k * e.focal), found = 0;
    }
    return found;
}

QImage Renderer3D::render(const Scene3D& scene, const Camera3D& camera, QSize size, QColor above, QColor below, bool fine) {
    const int over = fine ? 2 : 1, w = size.width() * over, h = size.height() * over;
    if (w <= 0 || h <= 0) return {};
    const Eye eye(scene, camera, {w, h});
    const Light light(eye);

    std::vector<Screen3> solid, clear;
    solid.reserve(scene.mesh.size() / 2);
    for (const Triangle3& t : scene.mesh) {
        if (!faces(t, eye)) continue;
        Screen3 s{{eye.project(t.p[0]), eye.project(t.p[1]), eye.project(t.p[2])}, &t, 0, 0};
        const auto [left, right] = std::minmax({s.v[0].x, s.v[1].x, s.v[2].x});
        std::tie(s.top, s.bottom) = std::minmax({s.v[0].y, s.v[1].y, s.v[2].y});
        if (right < 0 || left > w || s.bottom < 0 || s.top > h) continue;
        (t.alpha == 255 ? solid : clear).push_back(s);
    }
    // What lets light through goes last, the farthest first.
    std::sort(clear.begin(), clear.end(), [](const Screen3& a, const Screen3& b) { return a.v[0].z + a.v[1].z + a.v[2].z < b.v[0].z + b.v[1].z + b.v[2].z; });
    const int strips = (h + kStrip - 1) / kStrip;
    std::vector<std::vector<const Screen3*>> work(strips);
    for (const auto* list : {&solid, &clear})
        for (const Screen3& s : *list)
            for (int k = std::max(0, int(s.top) / kStrip), end = std::min(strips - 1, int(s.bottom) / kStrip); k <= end; ++k) work[k].push_back(&s);

    QImage image(w, h, QImage::Format_RGB32);
    image.bits(); // its own memory before the threads share it
    depth_.assign(std::size_t(w) * h, 0.0f);
    uchar* const bits = image.bits();
    const qsizetype stride = image.bytesPerLine();

    auto triangle = [&](const Screen3& s, int y0, int y1) {
        const Vec3 &a = s.v[0], &b = s.v[1], &c = s.v[2];
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (area == 0) return;
        const float k = 1 / area;
        const Triangle3& t = *s.t;
        const bool flat = t.n[0].x == t.n[1].x && t.n[0].y == t.n[1].y && t.n[0].z == t.n[1].z && t.n[0].x == t.n[2].x && t.n[0].y == t.n[2].y && t.n[0].z == t.n[2].z;
        const QRgb same = flat ? light.shade(t.rgb, t.surface, t.n[0]) : 0;
        const int from = std::max(y0, int(std::ceil(s.top - 0.5f))), to = std::min(y1 - 1, int(std::floor(s.bottom - 0.5f)));
        for (int y = from; y <= to; ++y) {
            const float py = y + 0.5f;
            // The piece of the row inside the three edges.
            float left = 1e9f, right = -1e9f;
            for (int i = 0; i < 3; ++i) {
                const Vec3 &p = s.v[i], &q = s.v[(i + 1) % 3];
                if ((p.y <= py) == (q.y <= py)) continue;
                const float x = p.x + (q.x - p.x) * (py - p.y) / (q.y - p.y);
                left = std::min(left, x), right = std::max(right, x);
            }
            const int x0 = std::max(0, int(std::ceil(std::max(-1.0f, left - 0.5f)))), x1 = std::min(w - 1, int(std::ceil(std::min(float(w), right - 0.5f))) - 1);
            if (x0 > x1) continue;
            QRgb* row = reinterpret_cast<QRgb*>(bits + stride * y);
            float* deep = depth_.data() + std::size_t(w) * y;
            const float dx1 = (c.y - a.y) * k, dx2 = -(b.y - a.y) * k;
            float w1 = ((x0 + 0.5f - a.x) * (c.y - a.y) - (py - a.y) * (c.x - a.x)) * k;
            float w2 = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (x0 + 0.5f - a.x)) * k;
            for (int x = x0; x <= x1; ++x, w1 += dx1, w2 += dx2) {
                const float z = a.z + (b.z - a.z) * w1 + (c.z - a.z) * w2;
                if (z <= deep[x]) continue;
                const QRgb colour = flat ? same : light.shade(t.rgb, t.surface, t.n[0] * (1 - w1 - w2) + t.n[1] * w1 + t.n[2] * w2);
                if (t.alpha == 255) {
                    deep[x] = z;
                    row[x] = colour;
                } else {
                    row[x] = blend(row[x], colour, t.alpha);
                }
            }
        }
    };
    auto picture = [&](const Picture3D& p, int y0, int y1) {
        if (!pictureFaces(p, eye) || p.levels.empty()) return;
        const float facing = std::fabs(eye.ahead.z);
        const QRgb lit = light.shade(0xffffff, Surface::Dull, {0, 0, p.up ? 1.0f : -1.0f});
        const int shade = std::min(256, qRed(lit) * 256 / 236);
        for (int y = y0; y < y1; ++y) {
            QRgb* row = reinterpret_cast<QRgb*>(bits + stride * y);
            float* deep = depth_.data() + std::size_t(w) * y;
            for (int x = 0; x < w; ++x) {
                const Vec3 ray = eye.ray(x + 0.5f, y + 0.5f);
                const float k = (p.z - eye.at.z) / ray.z;
                if (!(k > 0)) continue;
                const float mx = eye.at.x + ray.x * k, my = eye.at.y + ray.y * k;
                if (mx < p.area.left() || mx >= p.area.right() || my < p.area.top() || my >= p.area.bottom()) continue;
                const float z = 1 / (k * eye.focal);
                if (z <= deep[x]) continue;
                // Level where a pixel of the picture is about one of the screen.
                const float density = float(p.levels[0].width() / p.area.width()) * k / std::sqrt(std::max(0.05f, facing));
                const int level = std::clamp(int(std::lround(std::log2(std::max(1.0f, density)))), 0, int(p.levels.size()) - 1);
                const QImage& im = p.levels[level];
                QRgb c;
                if (!sample(im, float((mx - p.area.left()) / p.area.width() * im.width()), float((my - p.area.top()) / p.area.height() * im.height()), c)) continue;
                deep[x] = z;
                row[x] = qRgb(qRed(c) * shade >> 8, qGreen(c) * shade >> 8, qBlue(c) * shade >> 8);
            }
        }
    };

    std::atomic<int> next{0};
    auto draw = [&] {
        for (int k; (k = next++) < strips;) {
            const int y0 = k * kStrip, y1 = std::min(h, y0 + kStrip);
            for (int y = y0; y < y1; ++y) {
                const int f = 255 * y / h;
                std::fill_n(reinterpret_cast<QRgb*>(bits + stride * y), w, blend(above.rgb(), below.rgb(), f));
            }
            // Solids first, so that the hidden part of the pictures costs nothing.
            std::size_t i = 0;
            for (; i < work[k].size() && work[k][i]->t->alpha == 255; ++i) triangle(*work[k][i], y0, y1);
            for (const Picture3D& p : scene.pictures) picture(p, y0, y1);
            for (; i < work[k].size(); ++i) triangle(*work[k][i], y0, y1);
        }
    };
    for (int i = 1; i < pool_.maxThreadCount(); ++i) pool_.start(draw);
    draw();
    pool_.waitForDone();
    if (over == 1) return image;

    QImage smooth(size, QImage::Format_RGB32);
    for (int y = 0; y < size.height(); ++y) {
        const QRgb* r0 = reinterpret_cast<const QRgb*>(image.constScanLine(2 * y));
        const QRgb* r1 = reinterpret_cast<const QRgb*>(image.constScanLine(2 * y + 1));
        QRgb* out = reinterpret_cast<QRgb*>(smooth.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            quint32 rb = 0, g = 0;
            for (QRgb c : {r0[2 * x], r0[2 * x + 1], r1[2 * x], r1[2 * x + 1]}) rb += c & 0xff00ff, g += c & 0xff00;
            out[x] = 0xff000000 | ((rb + 0x20002) >> 2 & 0xff00ff) | ((g + 0x200) >> 2 & 0xff00);
        }
    }
    return smooth;
}

} // namespace simc::ui

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "OrientationCube.h"

#include "Theme.h"

#include <QFontMetricsF>
#include <QPainterPath>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace simc::ui {

using pcb::Vec3;
using Kind = OrientationCube::Spot::Kind;

namespace {

constexpr double kHalf = 34;     // half of an edge, pixels
constexpr double kMargin = 80;   // from the corner of the view to the middle
constexpr double kInner = 0.58;  // the middle of a face; the rest is its edges and corners
constexpr double kReach = 10;    // of the small buttons around

float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct Face {
    Vec3 out, right, up; // as it is read
};

const std::array<Face, 6>& faces() {
    static const auto all = [] {
        std::array<Face, 6> f;
        const OrientationCube::View views[6] = {{0, 90}, {0, 0}, {90, 0}, {180, 0}, {-90, 0}, {180, -90}};
        for (int i = 0; i < 6; ++i) {
            const auto a = Renderer3D::axes({views[i].yaw, views[i].pitch, 1, {}});
            f[i] = {a.back, a.right, a.up};
        }
        return f;
    }();
    return all;
}

QPointF middle(QSize area) { return {area.width() - kMargin, kMargin}; }

// From the drawing of a face (-1 to 1, y down) to the screen.
QTransform onScreen(const Face& f, const Renderer3D::Axes& a, QPointF mid) {
    auto flat = [&](Vec3 p) { return QPointF(dot(p, a.right), -dot(p, a.up)) * kHalf; };
    const QPointF o = flat(f.out) + mid, u = flat(f.right), v = -flat(f.up);
    return {u.x(), u.y(), v.x(), v.y(), o.x(), o.y()};
}

bool seen(const Face& f, const Renderer3D::Axes& a) { return dot(f.out, a.back) > 0.02f; }

// Cell -1, 0 or 1 of a face, to the edges, the corners or the middle.
OrientationCube::Spot region(const Face& f, int cu, int cv) {
    const Vec3 v = f.out + f.right * float(cu) - f.up * float(cv);
    return {Kind::View, int(std::lround(v.x)), int(std::lround(v.y)), int(std::lround(v.z))};
}

double from(int cell) { return cell < 0 ? -1 : cell > 0 ? kInner : -kInner; }
double to(int cell) { return cell < 0 ? -kInner : cell > 0 ? 1 : kInner; }

bool flat(const Camera3D& c) { return std::abs(c.pitch) > 89.5; }
bool level(const Camera3D& c) { return std::abs(c.pitch) < 0.5 && std::abs(std::remainder(c.yaw, 90.0)) < 0.5; }
bool square(const Camera3D& c) { return level(c) || (flat(c) && std::abs(std::remainder(c.yaw, 90.0)) < 0.5); }

// The small buttons, from the middle of the cube.
std::vector<std::pair<Kind, QPointF>> buttons(const Camera3D& c) {
    std::vector<std::pair<Kind, QPointF>> all{{Kind::Home, {-62, -60}}};
    if (square(c)) {
        const double r = kHalf + 14;
        all.insert(all.end(), {{Kind::Left, {-r, 0}}, {Kind::Right, {r, 0}}, {Kind::Up, {0, -r}}, {Kind::Down, {0, r}}});
    }
    if (flat(c)) all.insert(all.end(), {{Kind::SpinLeft, {38, -62}}, {Kind::SpinRight, {62, -44}}});
    return all;
}

QPainterPath shape(Kind kind) {
    QPainterPath s;
    switch (kind) {
    case Kind::Home:
        s.moveTo(0, -8);
        s.lineTo(9, 0);
        s.lineTo(6.2, 0);
        s.lineTo(6.2, 7.5);
        s.lineTo(1.8, 7.5);
        s.lineTo(1.8, 2.5);
        s.lineTo(-1.8, 2.5);
        s.lineTo(-1.8, 7.5);
        s.lineTo(-6.2, 7.5);
        s.lineTo(-6.2, 0);
        s.lineTo(-9, 0);
        s.closeSubpath();
        return s;
    case Kind::SpinLeft:
    case Kind::SpinRight: {
        const double m = kind == Kind::SpinLeft ? -1 : 1;
        QPainterPath arc;
        arc.arcMoveTo(-7, -7, 14, 14, 200);
        arc.arcTo(-7, -7, 14, 14, 200, -200);
        QPainterPathStroker pen;
        pen.setWidth(2.6);
        s = pen.createStroke(arc);
        s.moveTo(2.4, -0.5);
        s.lineTo(11.6, -0.5);
        s.lineTo(7, 5.5);
        s.closeSubpath();
        s.setFillRule(Qt::WindingFill);
        return QTransform::fromScale(m, 1).map(s);
    }
    default: {
        s.moveTo(-7, 4);
        s.lineTo(7, 4);
        s.lineTo(0, -5);
        s.closeSubpath();
        QTransform t;
        t.rotate(kind == Kind::Right ? 90 : kind == Kind::Down ? 180 : kind == Kind::Left ? 270 : 0);
        return t.map(s);
    }
    }
}

QColor blend(QColor a, QColor b, double k) {
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * k), float(a.greenF() + (b.greenF() - a.greenF()) * k),
                            float(a.blueF() + (b.blueF() - a.blueF()) * k));
}

} // namespace

OrientationCube::Spot OrientationCube::spotAt(QSize area, const Camera3D& c, QPointF at) {
    const QPointF mid = middle(area);
    for (const auto& [kind, place] : buttons(c)) {
        const QPointF d = at - mid - place;
        if (std::hypot(d.x(), d.y()) <= kReach) return {kind};
    }
    const auto axes = Renderer3D::axes(c);
    for (const Face& f : faces()) {
        if (!seen(f, axes)) continue;
        bool possible = false;
        const QPointF q = onScreen(f, axes, mid).inverted(&possible).map(at);
        if (!possible || std::abs(q.x()) > 1 || std::abs(q.y()) > 1) continue;
        auto cell = [](double x) { return x < -kInner ? -1 : x > kInner ? 1 : 0; };
        return region(f, cell(q.x()), cell(q.y()));
    }
    return {};
}

void OrientationCube::paint(QPainter& p, QSize area, const Camera3D& c, Spot hot) {
    const QPointF mid = middle(area);
    const auto axes = Renderer3D::axes(c);
    const QString names[6] = {tr("SUPERIOR"), tr("FRONTAL"), tr("DIREITA"), tr("POSTERIOR"), tr("ESQUERDA"), tr("INFERIOR")};
    QFont font = p.font();
    font.setBold(true);
    font.setPixelSize(100);
    double widest = 1;
    for (const QString& n : names) widest = std::max(widest, QFontMetricsF(font).horizontalAdvance(n));
    const double letter = std::min(1.72 / widest, 0.5 / 100);

    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QColor base = themed(0x46546d), light = themed(0x6a7a96), line = themed(0x9aa4b5), ink = themed(0xe6eaf2), accent = themed(0x4f8cff);
    const Vec3 lamp = (axes.back * 0.8f + axes.up * 0.6f);
    for (std::size_t i = 0; i < 6; ++i) {
        const Face& f = faces()[i];
        if (!seen(f, axes)) continue;
        const QTransform t = onScreen(f, axes, mid);
        p.setPen(Qt::NoPen);
        p.setBrush(blend(base, light, std::clamp(double(dot(f.out, lamp)), 0.0, 1.0)));
        p.drawPolygon(t.map(QPolygonF(QRectF(-1, -1, 2, 2))));
        if (hot.kind == Kind::View)
            for (int cu = -1; cu <= 1; ++cu)
                for (int cv = -1; cv <= 1; ++cv)
                    if (region(f, cu, cv) == hot) {
                        p.setBrush(accent);
                        p.drawPolygon(t.map(QPolygonF(QRectF(QPointF(from(cu), from(cv)), QPointF(to(cu), to(cv))))));
                    }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(line, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolygon(t.map(QPolygonF(QRectF(-1, -1, 2, 2))));
        if (dot(f.out, axes.back) < 0.2f) continue; // too thin to read
        p.save();
        p.setTransform(t, true);
        p.scale(letter, letter);
        p.setFont(font);
        p.setPen(ink);
        p.drawText(QRectF(-500, -100, 1000, 200), Qt::AlignCenter, names[i]);
        p.restore();
    }
    p.setPen(Qt::NoPen);
    for (const auto& [kind, place] : buttons(c)) {
        p.setBrush(hot.kind == kind ? accent : line);
        p.drawPath(shape(kind).translated(mid + place));
    }
    p.restore();
}

OrientationCube::View OrientationCube::viewOf(Spot s, const Camera3D& c) {
    constexpr double kDegrees = 180 / 3.14159265358979323846;
    auto along = [&](double x, double y, double z) {
        const double across = std::hypot(x, y);
        if (across < 1e-3) return View{z > 0 ? 0.0 : 180.0, z > 0 ? 90.0 : -90.0};
        return View{std::atan2(x, y) * kDegrees, std::atan2(z, across) * kDegrees};
    };
    const auto a = Renderer3D::axes(c);
    auto next = [&](Vec3 d) { return along(d.x, d.y, 0); };
    switch (s.kind) {
    case Kind::View: return along(s.x, s.y, s.z);
    case Kind::Home: return kHome;
    case Kind::Left: return next(a.right * -1.f);
    case Kind::Right: return next(a.right);
    case Kind::Up: return flat(c) ? next(a.up) : View{c.yaw, 90};
    case Kind::Down: return flat(c) ? next(a.up * -1.f) : View{c.yaw, -90};
    // The board turns the way of the arrow; from below everything is reversed.
    case Kind::SpinLeft: return {c.yaw + (c.pitch > 0 ? -90 : 90), c.pitch};
    case Kind::SpinRight: return {c.yaw + (c.pitch > 0 ? 90 : -90), c.pitch};
    case Kind::None: break;
    }
    return {c.yaw, c.pitch};
}

QString OrientationCube::describe(Spot s) {
    switch (s.kind) {
    case Kind::None: return {};
    case Kind::Home: return tr("Voltar para a vista inicial (Home)");
    case Kind::View: break;
    default: return tr("Girar 90°");
    }
    const int many = std::abs(s.x) + std::abs(s.y) + std::abs(s.z);
    if (many == 1) return tr("Clique para ver esta face de frente. Arraste o cubo para girar.");
    if (many == 2) return tr("Clique para ver por esta aresta. Arraste o cubo para girar.");
    return tr("Clique para ver por este canto. Arraste o cubo para girar.");
}

} // namespace simc::ui

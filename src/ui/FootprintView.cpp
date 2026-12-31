// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "FootprintView.h"

#include "BoardText.h"
#include "Theme.h"

#include <QMouseEvent>
#include <QPainter>

#include <algorithm>

namespace simc::ui {

using namespace pcb;

FootprintView::FootprintView(QWidget* parent) : QWidget(parent) {
    setMinimumSize(320, 240);
}

void FootprintView::set(const Footprint& f) {
    f_ = f;
    update();
}

void FootprintView::setChosen(int pad) {
    chosen_ = pad;
    update();
}

void FootprintView::mousePressEvent(QMouseEvent* e) {
    const QPointF at = place().inverted().map(e->position());
    for (int i = 0; i < int(f_.pads.size()); ++i)
        if (gap(f_.pads[i].shape(), Pt{Coord(at.x()), Coord(at.y())}) <= 0 && clicked) return clicked(i);
}

void FootprintView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), themed(0x10201b));
    if (f_.pads.empty()) return;
    const QTransform t = place();
    auto polygon = [&](const std::vector<Pt>& pts) {
        QPolygonF q;
        for (Pt a : pts) q << t.map(QPointF(a.x, a.y));
        return q;
    };
    p.setPen(QPen(themed(0x5c6880), 1, Qt::DashLine));
    p.setBrush(themed(0x5c6880, 40));
    p.drawRect(QRectF(t.map(QPointF(f_.body.x0, f_.body.y0)), t.map(QPointF(f_.body.x1, f_.body.y1))));
    for (int i = 0; i < int(f_.pads.size()); ++i) {
        const Pad& pad = f_.pads[i];
        p.setPen(i == chosen_ ? QPen(themed(0xffffff), 2) : QPen(Qt::NoPen));
        p.setBrush(pad.drill ? themed(0xb9923a) : themed(0xc8463c));
        if (pad.plated) p.drawPolygon(polygon(pad.shape().polygon()));
        if (!pad.drill) continue;
        p.setPen(pad.plated ? QPen(Qt::NoPen) : QPen(themed(0x9aa4b5), 1));
        p.setBrush(themed(0x0b0f17));
        p.drawPolygon(polygon(pad.hole().polygon()));
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(themed(0xe6eaf2), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    for (const auto& l : f_.silk) p.drawPolyline(polygon(l));
    QFont font = p.font();
    for (const Pad& pad : f_.pads) {
        const Box b = pad.shape().bounds();
        const double room = std::min(b.width(), b.height()) * t.m11();
        if (room < 13) continue;
        font.setPixelSize(int(std::clamp(room * 0.45, 8.0, 15.0)));
        p.setFont(font);
        p.setPen(Qt::white);
        const QPointF c = t.map(QPointF(pad.pos.x, pad.pos.y));
        p.drawText(QRectF(c.x() - 40, c.y() - 12, 80, 24), Qt::AlignCenter, QString::fromStdString(pad.number));
    }
    paintMeasures(p, t);
}

QTransform FootprintView::place() const {
    const Box b = f_.courtyard.united(f_.body);
    constexpr double margin = 46; // room for the measures
    const double k = std::min((width() - 2 * margin) / std::max(1, b.width()), (height() - 2 * margin) / std::max(1, b.height()));
    QTransform t;
    t.translate(width() / 2.0, height() / 2.0);
    t.scale(k, k);
    t.translate(-(b.x0 + b.x1) / 2.0, -(b.y0 + b.y1) / 2.0);
    return t;
}

// From middle to middle of the outer pads, and between two neighbours.
void FootprintView::paintMeasures(QPainter& p, const QTransform& t) {
    const Box yard = f_.courtyard.united(f_.body);
    const QRectF all(t.map(QPointF(yard.x0, yard.y0)), t.map(QPointF(yard.x1, yard.y1)));
    Box c{f_.pads[0].pos.x, f_.pads[0].pos.y, f_.pads[0].pos.x, f_.pads[0].pos.y};
    for (const Pad& pad : f_.pads) c = c.united({pad.pos.x, pad.pos.y, pad.pos.x, pad.pos.y});
    QFont font = p.font();
    font.setPixelSize(12);
    p.setFont(font);
    auto measure = [&](double from, double to, double at, bool vertical, const QString& text) {
        p.setPen(QPen(themed(0x6aa3ff), 1.2));
        auto pt = [&](double along, double across) { return vertical ? QPointF(across, along) : QPointF(along, across); };
        p.drawLine(pt(from, at), pt(to, at));
        for (double e : {from, to}) p.drawLine(pt(e, at - 4), pt(e, at + 4));
        const QPointF middle = pt((from + to) / 2, at);
        const double w = p.fontMetrics().horizontalAdvance(text) + 6;
        p.save();
        p.translate(middle);
        if (vertical) p.rotate(-90);
        // Beyond the line, away from the part.
        p.drawText(QRectF(-w / 2, at > (vertical ? width() : height()) / 2.0 ? 4 : -20, w, 16), Qt::AlignCenter, text);
        p.restore();
    };
    const QPointF a = t.map(QPointF(c.x0, c.y0)), b = t.map(QPointF(c.x1, c.y1));
    if (c.width() > 0) measure(a.x(), b.x(), all.bottom() + 12, false, BoardWords::millimetres(c.width()));
    if (c.height() > 0) measure(a.y(), b.y(), all.right() + 12, true, BoardWords::millimetres(c.height()));
    if (f_.pads.size() < 3) return;
    const Pt one = f_.pads[0].pos, two = f_.pads[1].pos;
    const QPointF q1 = t.map(QPointF(one.x, one.y)), q2 = t.map(QPointF(two.x, two.y));
    if (one.x == two.x) measure(std::min(q1.y(), q2.y()), std::max(q1.y(), q2.y()), all.left() - 12, true, BoardWords::millimetres(distance(one, two)));
    else if (one.y == two.y) measure(std::min(q1.x(), q2.x()), std::max(q1.x(), q2.x()), all.top() - 12, false, BoardWords::millimetres(distance(one, two)));
}

} // namespace simc::ui

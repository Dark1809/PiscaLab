// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "MillView.h"

#include "Theme.h"

#include <QCoreApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace simc::ui {

using namespace pcb;

namespace {
constexpr double kAround = 9; // millimetres of sheet shown around the board
// The materials keep their colours in every theme.
const QColor kSheet(0x9a, 0x5f, 0x35), kWanted(0xe2, 0x9a, 0x5c), kBare(0xd8, 0xcf, 0xa8), kThrough(0x20, 0x24, 0x2c), kWay(0x1f, 0x5f, 0xe0), kSpot(0xff, 0x2d, 0x2d);
} // namespace

MillView::MillView(QWidget* parent) : QWidget(parent) {
    setMinimumSize(320, 260);
    setMouseTracking(false);
}

void MillView::set(const Board& b, const MillPlan& plan) {
    board_ = b;
    plan_ = plan;
    const auto copper = b.copper();
    const auto fill = computeFill(b, copper);
    for (Side side : {Side::Top, Side::Bottom}) {
        QPainterPath path;
        path.setFillRule(Qt::WindingFill);
        const auto polygon = [&](const std::vector<Pt>& points) {
            QPolygonF p;
            for (Pt q : points) {
                const auto m = toMachine(b, side, q);
                p << QPointF(m.x, m.y);
            }
            return p;
        };
        for (const auto& c : copper)
            if ((c.sides & maskOf(side)) && c.plated) {
                QPainterPath one;
                one.addPolygon(polygon(c.shape.polygon()));
                one.closeSubpath();
                path.addPath(one);
            }
        for (const auto& a : fill)
            if (a.side == side)
                for (const auto& island : a.islands) {
                    QPainterPath one; // odd-even: the holes stay open
                    one.addPolygon(polygon(island.outer));
                    one.closeSubpath();
                    for (const auto& h : island.holes) {
                        one.addPolygon(polygon(h));
                        one.closeSubpath();
                    }
                    path = path.united(one);
                }
        copper_[int(side)] = path;
    }
    setJob(std::clamp(job_, 0, std::max(0, int(plan_.jobs.size()) - 1)));
    if (fitted_) fit();
}

void MillView::setJob(int job) {
    job_ = job;
    if (job >= 0 && job < int(plan_.jobs.size())) side_ = plan_.jobs[std::size_t(job)].side;
    update();
}

void MillView::showSpot(Side side, Pt at) {
    side_ = side;
    // The step that mills that side.
    for (int i = 0; i < int(plan_.jobs.size()); ++i)
        if (plan_.jobs[std::size_t(i)].kind == MillJob::Kind::Isolate && plan_.jobs[std::size_t(i)].side == side) job_ = i;
    const auto m = toMachine(board_, side, at);
    fitted_ = false;
    scale_ = std::max(scale_, 40.0);
    origin_ = {width() / 2.0 - m.x * scale_, height() / 2.0 + m.y * scale_};
    update();
}

void MillView::fit() {
    fitted_ = true;
    const double w = toMm(board_.outline.width()) + 2 * kAround, h = toMm(board_.outline.height()) + 2 * kAround;
    scale_ = std::max(0.5, std::min(width() / w, height() / h));
    origin_ = {(width() - (w - 2 * kAround) * scale_) / 2, (height() + (h - 2 * kAround) * scale_) / 2};
    update();
}

void MillView::resizeEvent(QResizeEvent*) {
    if (fitted_) fit();
}

void MillView::wheelEvent(QWheelEvent* e) {
    const double factor = std::pow(1.0015, e->angleDelta().y());
    const double next = std::clamp(scale_ * factor, 1.0, 400.0);
    origin_ = e->position() + (origin_ - e->position()) * (next / scale_);
    scale_ = next;
    fitted_ = false;
    update();
}

void MillView::mousePressEvent(QMouseEvent* e) { grabbed_ = e->position(); }
void MillView::mouseMoveEvent(QMouseEvent* e) {
    if (!e->buttons()) return;
    origin_ += e->position() - grabbed_;
    grabbed_ = e->position();
    fitted_ = false;
    update();
}
void MillView::mouseDoubleClickEvent(QMouseEvent*) { fit(); }

void MillView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), themed(0x10141d));
    if (plan_.jobs.empty()) return;
    const double w = toMm(board_.outline.width()), h = toMm(board_.outline.height());
    p.fillRect(QRectF(place(-kAround, h + kAround), place(w + kAround, -kAround)), kSheet);
    p.save();
    p.translate(origin_);
    p.scale(scale_, -scale_);
    p.fillPath(copper_[int(side_)], kWanted);
    const auto stroke = [](const QColor& c, double width) { return QPen(c, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin); };
    // What each tool takes away. The shallow parts of the last cut are the
    // bridges, which stay.
    for (const auto& job : plan_.jobs) {
        const bool isolate = job.kind == MillJob::Kind::Isolate;
        if (isolate && job.side != side_) continue;
        double deepest = 0;
        for (const auto& m : job.moves) deepest = std::min(deepest, m.z);
        const bool turned = job.side != side_; // seen from the other side
        const auto at = [&](const MillMove& m) { return QPointF(turned ? w - m.x : m.x, m.y); };
        p.setPen(stroke(isolate ? kBare : kThrough, job.tool));
        QPainterPath path;
        for (std::size_t i = 1; i < job.moves.size(); ++i) {
            const auto &a = job.moves[i - 1], &b = job.moves[i];
            if (std::max(a.z, b.z) >= 0 && (a.x != b.x || a.y != b.y)) continue;
            if (std::min(a.z, b.z) >= 0) continue;
            // Only the last turn: the ones before go the same way.
            if (!isolate && job.kind != MillJob::Kind::Drill && std::min(a.z, b.z) > deepest + 1e-6) continue;
            if (!isolate && (a.x != b.x || a.y != b.y) && std::max(a.z, b.z) > deepest + 1e-6) continue;
            if (path.currentPosition() != at(a) || path.isEmpty()) path.moveTo(at(a));
            path.lineTo(a.x == b.x && a.y == b.y ? at(b) + QPointF(1e-4, 0) : at(b));
        }
        p.drawPath(path);
    }
    // The way of the chosen tool: in the air dashed, in the sheet whole.
    if (job_ >= 0 && job_ < int(plan_.jobs.size())) {
        const auto& job = plan_.jobs[std::size_t(job_)];
        QPainterPath air, cut;
        for (std::size_t i = 1; i < job.moves.size(); ++i) {
            const auto &a = job.moves[i - 1], &b = job.moves[i];
            if (a.x == b.x && a.y == b.y) continue;
            QPainterPath& to = b.feed > 0 ? cut : air;
            to.moveTo(a.x, a.y);
            to.lineTo(b.x, b.y);
        }
        p.setBrush(Qt::NoBrush);
        QPen thin(kWay, 1.4);
        thin.setCosmetic(true);
        p.setPen(thin);
        p.drawPath(cut);
        QPen dashes(QColor(255, 255, 255, 110), 1, Qt::DashLine);
        dashes.setCosmetic(true);
        p.setPen(dashes);
        p.drawPath(air);
    }
    p.restore();

    // Where the machine starts, and which way it counts.
    p.setPen(QPen(Qt::white, 1.6));
    const QPointF o = place(0, 0);
    p.drawLine(o - QPointF(6, 0), o + QPointF(26, 0));
    p.drawLine(o + QPointF(0, 6), o - QPointF(0, 26));
    p.drawText(o + QPointF(29, 4), QStringLiteral("X"));
    p.drawText(o - QPointF(4, 29), QStringLiteral("Y"));
    p.drawText(o + QPointF(-14, 19), QStringLiteral("0,0"));

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kSpot, 2.2));
    for (const auto& i : plan_.tight) {
        if (i.side != side_) continue;
        const auto m = toMachine(board_, side_, i.at);
        p.drawEllipse(place(m.x, m.y), 11, 11);
    }
}

} // namespace simc::ui

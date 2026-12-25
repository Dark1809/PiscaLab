// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "Knob.h"
#include "Theme.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace simc::ui {

namespace {
constexpr double kSweepDeg = 270.0;
constexpr double kPixelsPerStep = 8.0;
} // namespace

Knob::Knob(const QString& title, QWidget* parent) : QWidget(parent), title_(title) {
    setFocusPolicy(Qt::WheelFocus);
    setCursor(Qt::SizeVerCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setFixedSize(sizeHint());
}

void Knob::setCount(int n) {
    count_ = std::max(2, n);
    index_ = std::clamp(index_, 0, count_ - 1);
    update();
}

void Knob::setIndex(int i) {
    index_ = std::clamp(i, 0, count_ - 1);
    update();
}

void Knob::setValueText(const QString& t) {
    text_ = t;
    update();
}

void Knob::setAccent(const QColor& c) {
    accent_ = c;
    update();
}

void Knob::turn(int steps) {
    const int next = std::clamp(index_ + steps, 0, count_ - 1);
    if (next == index_) return;
    index_ = next;
    update();
    emit indexChanged(index_);
}

void Knob::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = font();
    f.setPixelSize(10);
    p.setFont(f);
    p.setPen(themed(0x9aa4b5));
    p.drawText(QRectF(0, 0, width(), 13), Qt::AlignHCenter | Qt::AlignTop, title_);

    const double radius = 19.0;
    const QPointF c(width() / 2.0, 16 + radius + 4);
    // Scale ticks around the knob.
    const int ticks = count_ <= 24 ? count_ : 11;
    p.setPen(QPen(themed(0x4a5568), 1));
    for (int i = 0; i < ticks; ++i) {
        const double a = (-kSweepDeg / 2 + kSweepDeg * i / (ticks - 1) - 90) * M_PI / 180.0;
        p.drawLine(c + QPointF(std::cos(a), std::sin(a)) * (radius + 2),
                   c + QPointF(std::cos(a), std::sin(a)) * (radius + 5));
    }
    // Body: a dark cap with a lighter rim, like a bench instrument.
    QRadialGradient g(c - QPointF(5, 6), radius * 1.4);
    g.setColorAt(0, themed(0x4b5566));
    g.setColorAt(1, themed(0x1a1f2a));
    p.setBrush(g);
    p.setPen(QPen(hasFocus() ? accent_ : themed(0x5a667a), hasFocus() ? 2 : 1));
    p.drawEllipse(c, radius, radius);
    // Pointer.
    const double t = count_ > 1 ? double(index_) / (count_ - 1) : 0.0;
    const double a = (-kSweepDeg / 2 + kSweepDeg * t - 90) * M_PI / 180.0;
    const QPointF dir(std::cos(a), std::sin(a));
    p.setPen(QPen(accent_, 3, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c + dir * (radius * 0.25), c + dir * (radius - 3));

    f.setPixelSize(11);
    f.setBold(true);
    p.setFont(f);
    p.setPen(accent_);
    p.drawText(QRectF(0, height() - 18, width(), 18), Qt::AlignHCenter | Qt::AlignVCenter, text_);
}

void Knob::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    setFocus();
    pressed_ = true;
    dragged_ = false;
    pressX_ = e->position().x();
    pressY_ = e->position().y();
    carry_ = 0;
}

void Knob::mouseMoveEvent(QMouseEvent* e) {
    if (!pressed_) return;
    // Up or right turns clockwise.
    const double d = (pressY_ - e->position().y()) + (e->position().x() - pressX_);
    pressX_ = e->position().x();
    pressY_ = e->position().y();
    carry_ += d;
    const int steps = int(carry_ / kPixelsPerStep);
    if (steps != 0) {
        dragged_ = true;
        carry_ -= steps * kPixelsPerStep;
        turn(steps);
    }
}

void Knob::mouseReleaseEvent(QMouseEvent* e) {
    if (!pressed_ || e->button() != Qt::LeftButton) return;
    pressed_ = false;
    if (!dragged_) turn(e->position().x() < width() / 2.0 ? -1 : 1);
}

void Knob::wheelEvent(QWheelEvent* e) {
    const int d = e->angleDelta().y() + e->angleDelta().x();
    if (d == 0) return;
    turn(d > 0 ? 1 : -1);
    e->accept();
}

void Knob::keyPressEvent(QKeyEvent* e) {
    switch (e->key()) {
    case Qt::Key_Up:
    case Qt::Key_Right: turn(1); return;
    case Qt::Key_Down:
    case Qt::Key_Left: turn(-1); return;
    case Qt::Key_PageUp: turn(5); return;
    case Qt::Key_PageDown: turn(-5); return;
    default: QWidget::keyPressEvent(e);
    }
}

} // namespace simc::ui

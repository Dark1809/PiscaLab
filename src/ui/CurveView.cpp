// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "CurveView.h"
#include "Language.h"
#include "Theme.h"

#include "UiText.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace simc::ui {

namespace {
// 1-2-5 step that gives about `count` divisions.
double niceStep(double span, int count) {
    if (span <= 0) return 1;
    const double raw = span / count;
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    for (double m : {1.0, 2.0, 5.0, 10.0})
        if (raw <= m * mag) return m * mag;
    return 10 * mag;
}

// SI prefix that suits the largest value of an axis: (factor, prefix).
std::pair<double, QString> axisScale(double maxAbs) {
    if (maxAbs >= 1) return {1.0, QString()};
    if (maxAbs >= 1e-3) return {1e3, QStringLiteral("m")};
    if (maxAbs >= 1e-6) return {1e6, QStringLiteral("µ")};
    return {1e9, QStringLiteral("n")};
}

QString tickText(double v, double step) {
    const int decimals = step >= 1 ? 0 : std::min(3, int(std::ceil(-std::log10(step))));
    QString s = QString::number(v, 'f', decimals);
    return s.replace(QLatin1Char('.'), Language::decimalPoint());
}

constexpr QRgb kColors[] = {0x2fd27a, 0x5b9cff, 0xf5a623,
                          0xe06cf0, 0x4fd6d6};
} // namespace

CurveView::CurveView(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumSize(280, 170);
}

void CurveView::setCurve(DeviceCurve curve) {
    curve_ = std::move(curve);
    xMin_ = yMin_ = 1e300;
    xMax_ = yMax_ = -1e300;
    for (const auto& f : curve_.families)
        for (const auto& [x, y] : f.points) {
            xMin_ = std::min(xMin_, x);
            xMax_ = std::max(xMax_, x);
            yMin_ = std::min(yMin_, y);
            yMax_ = std::max(yMax_, y);
        }
    if (xMin_ > xMax_) xMin_ = 0, xMax_ = 1, yMin_ = 0, yMax_ = 1;
    yMin_ = std::min(0.0, yMin_);
    // Diode forward curve: start where the current becomes visible (as the
    // datasheet figures do), not at 0 V.
    if (curve_.kind == DeviceCurve::Kind::Diode && xMin_ >= 0 && !curve_.families.empty()) {
        for (const auto& [x, y] : curve_.families[0].points)
            if (y > 0.002 * yMax_) {
                xMin_ = std::max(0.0, std::floor((x - 0.1) * 10) / 10);
                break;
            }
    }
    if (yMax_ - yMin_ < 1e-15) yMax_ = yMin_ + 1e-3;
    if (xMax_ - xMin_ < 1e-12) xMax_ = xMin_ + 1;
    yMax_ += 0.05 * (yMax_ - yMin_);
    hover_.reset();
    update();
}

void CurveView::setMarker(std::optional<QPointF> p) {
    marker_ = p;
    update();
}

QRectF CurveView::plotRect() const { return QRectF(46, 10, width() - 58, height() - 36); }

QPointF CurveView::toScreen(QPointF v) const {
    const QRectF r = plotRect();
    return {r.left() + (v.x() - xMin_) / (xMax_ - xMin_) * r.width(),
            r.bottom() - (v.y() - yMin_) / (yMax_ - yMin_) * r.height()};
}

void CurveView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), themed(0x101520));
    const QRectF r = plotRect();
    QFont small = font();
    small.setPixelSize(10);
    small.setFamily(QStringLiteral("monospace"));
    p.setFont(small);

    if (curve_.families.empty()) {
        p.setPen(themed(0x9aa4b5));
        p.drawText(rect(), Qt::AlignCenter, tr("Sem curva para este componente."));
        return;
    }

    const auto [yf, yp] = axisScale(std::max(std::fabs(yMax_), std::fabs(yMin_)));
    const double xs = niceStep(xMax_ - xMin_, 5), ys = niceStep(yMax_ - yMin_, 4);
    p.setPen(QPen(themed(0x263042), 1));
    for (double x = std::ceil(xMin_ / xs) * xs; x <= xMax_ + 1e-12; x += xs) {
        const QPointF s = toScreen({x, 0});
        p.setPen(QPen(themed(0x263042), 1));
        p.drawLine(QPointF(s.x(), r.top()), QPointF(s.x(), r.bottom()));
        p.setPen(themed(0x9aa4b5));
        p.drawText(QRectF(s.x() - 30, r.bottom() + 3, 60, 14), Qt::AlignHCenter, tickText(x, xs));
    }
    for (double y = std::ceil(yMin_ / ys) * ys; y <= yMax_ + 1e-15; y += ys) {
        const QPointF s = toScreen({xMin_, y});
        p.setPen(QPen(themed(0x263042), 1));
        p.drawLine(QPointF(r.left(), s.y()), QPointF(r.right(), s.y()));
        p.setPen(themed(0x9aa4b5));
        p.drawText(QRectF(0, s.y() - 7, r.left() - 4, 14), Qt::AlignRight | Qt::AlignVCenter, tickText(y * yf, ys * yf));
    }
    p.setPen(themed(0x9aa4b5));
    p.drawText(QRectF(r.left() + 4, r.top(), 80, 14), Qt::AlignLeft,
               QStringLiteral("%1%2").arg(yp, QString::fromStdString(curve_.yUnit)));
    p.drawText(QRectF(r.right() - 40, r.bottom() - 16, 38, 14), Qt::AlignRight, QString::fromStdString(curve_.xUnit));

    p.save();
    p.setClipRect(r.adjusted(-1, -1, 1, 1));
    for (std::size_t i = 0; i < curve_.families.size(); ++i) {
        const auto& f = curve_.families[i];
        QPainterPath path;
        bool first = true;
        for (const auto& [x, y] : f.points) {
            const QPointF s = toScreen({x, y});
            if (first) path.moveTo(s), first = false;
            else path.lineTo(s);
        }
        const QColor c = themed(kColors[i % std::size(kColors)]);
        p.setPen(QPen(c, int(i) == hoverFamily_ ? 2.6 : 1.8));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        if (!f.label.empty() && !f.points.empty()) {
            const QPointF end = toScreen({f.points.back().first, f.points.back().second});
            p.setPen(c);
            p.drawText(QRectF(end.x() - 104, end.y() - 15, 100, 13), Qt::AlignRight, QString::fromStdString(f.label));
        }
    }
    p.restore();

    auto readout = [&](QPointF v, const QColor& color) {
        const QPointF s = toScreen(v);
        p.setPen(QPen(themed(0x9aa4b5), 1, Qt::DashLine));
        p.drawLine(QPointF(r.left(), s.y()), s);
        p.drawLine(QPointF(s.x(), r.bottom()), s);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(s, 4, 4);
        const QString text = QStringLiteral("%1 · %2").arg(UiText::format(v.x(), curve_.xUnit, 3),
                                                          UiText::format(v.y(), curve_.yUnit, 3));
        const QFontMetrics fm(small);
        QRectF box(s.x() + 8, s.y() - 22, fm.horizontalAdvance(text) + 12, 17);
        if (box.right() > r.right()) box.moveRight(s.x() - 8);
        if (box.top() < r.top()) box.moveTop(s.y() + 6);
        p.setBrush(themed(0x1a2130));
        p.setPen(themed(0x3a455c));
        p.drawRoundedRect(box, 3, 3);
        p.setPen(themed(0xe6eaf2));
        p.drawText(box, Qt::AlignCenter, text);
    };
    if (hover_) readout(*hover_, themed(kColors[std::max(0, hoverFamily_) % std::size(kColors)]));
    else if (marker_ && marker_->x() >= xMin_ && marker_->x() <= xMax_ && marker_->y() <= yMax_)
        readout(*marker_, themed(kColors[0]));
}

void CurveView::mouseMoveEvent(QMouseEvent* e) {
    const QRectF r = plotRect();
    if (!r.contains(e->position()) || curve_.families.empty()) {
        hover_.reset();
        update();
        return;
    }
    const double x = xMin_ + (e->position().x() - r.left()) / r.width() * (xMax_ - xMin_);
    // The curve closest to the mouse, vertically.
    double best = 1e300;
    for (std::size_t i = 0; i < curve_.families.size(); ++i) {
        const double y = curveValueAt(curve_.families[i], x);
        const double d = std::fabs(toScreen({x, y}).y() - e->position().y());
        if (d < best) best = d, hover_ = QPointF(x, y), hoverFamily_ = int(i);
    }
    update();
}

void CurveView::leaveEvent(QEvent*) {
    hover_.reset();
    hoverFamily_ = -1;
    update();
}

} // namespace simc::ui

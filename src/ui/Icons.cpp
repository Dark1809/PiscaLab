// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "Icons.h"
#include "Theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <cmath>

namespace simc::ui {

QIcon lineIcon(const QString& name) {
    const int s = 48; // drawn at 2x, shown at 24 px
    QPixmap pm(s, s);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor c = themed(0xd6dce8);
    p.setPen(QPen(c, 3.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    auto arrowHead = [&](QPointF tip, QPointF from) {
        const QPointF d = tip - from;
        const double len = std::hypot(d.x(), d.y());
        if (len < 1e-6) return;
        const QPointF u = d / len, n(-u.y(), u.x());
        p.drawLine(tip, tip - u * 9 + n * 6);
        p.drawLine(tip, tip - u * 9 - n * 6);
    };
    if (name == "select") {
        QPainterPath a;
        a.moveTo(14, 8); a.lineTo(14, 38); a.lineTo(22, 30); a.lineTo(28, 42); a.lineTo(33, 40); a.lineTo(27, 28);
        a.lineTo(38, 28); a.closeSubpath();
        p.drawPath(a);
    } else if (name == "wire") {
        p.drawPolyline(QPolygonF{QPointF(8, 36), QPointF(24, 36), QPointF(24, 12), QPointF(40, 12)});
        p.setBrush(c);
        p.drawEllipse(QPointF(8, 36), 3.5, 3.5);
        p.drawEllipse(QPointF(40, 12), 3.5, 3.5);
    } else if (name == "label") {
        QPainterPath t;
        t.moveTo(8, 16); t.lineTo(32, 16); t.lineTo(42, 24); t.lineTo(32, 32); t.lineTo(8, 32); t.closeSubpath();
        p.drawPath(t);
        p.drawLine(QPointF(14, 24), QPointF(26, 24));
    } else if (name == "move") {
        p.drawLine(QPointF(24, 6), QPointF(24, 42));
        p.drawLine(QPointF(6, 24), QPointF(42, 24));
        arrowHead({24, 6}, {24, 20}); arrowHead({24, 42}, {24, 28});
        arrowHead({6, 24}, {20, 24}); arrowHead({42, 24}, {28, 24});
    } else if (name == "rotate") {
        p.drawArc(QRectF(10, 10, 28, 28), 90 * 16, 270 * 16);
        arrowHead({24, 10}, {16, 11});
    } else if (name == "mirror") {
        p.setPen(QPen(c, 2.4, Qt::DashLine));
        p.drawLine(QPointF(24, 6), QPointF(24, 42));
        p.setPen(QPen(c, 3.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolygon(QPolygonF{QPointF(19, 12), QPointF(19, 36), QPointF(6, 36)});
        p.drawPolygon(QPolygonF{QPointF(29, 12), QPointF(29, 36), QPointF(42, 36)});
    } else if (name == "delete") {
        p.drawLine(QPointF(10, 14), QPointF(38, 14));
        p.drawLine(QPointF(19, 14), QPointF(20, 8)); p.drawLine(QPointF(20, 8), QPointF(28, 8));
        p.drawLine(QPointF(28, 8), QPointF(29, 14));
        p.drawPolyline(QPolygonF{QPointF(14, 14), QPointF(16, 40), QPointF(32, 40), QPointF(34, 14)});
        p.drawLine(QPointF(21, 20), QPointF(21, 34)); p.drawLine(QPointF(27, 20), QPointF(27, 34));
    } else if (name == "undo" || name == "redo") {
        if (name == "redo") { p.translate(s, 0); p.scale(-1, 1); }
        QPainterPath a;
        a.moveTo(12, 20); a.lineTo(30, 20); a.cubicTo(44, 20, 44, 40, 30, 40); a.lineTo(18, 40);
        p.drawPath(a);
        arrowHead({12, 20}, {24, 20});
    } else if (name == "probe-v" || name == "probe-i") {
        const bool v = name == "probe-v";
        p.setBrush(v ? themed(0xf5a524) : themed(0xe06cd0));
        p.setPen(Qt::NoPen);
        if (v) p.drawEllipse(QPointF(14, 34), 6, 6);
        else p.drawRect(QRectF(8, 28, 12, 12));
        p.setPen(QPen(c, 3.0));
        p.drawLine(QPointF(18, 30), QPointF(28, 20));
        QFont f = p.font();
        f.setPixelSize(22);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(22, 2, 24, 24), Qt::AlignCenter, v ? QStringLiteral("V") : QStringLiteral("I"));
    } else if (name == "magnet") {
        QPainterPath m;
        m.moveTo(12, 8); m.lineTo(12, 26); m.arcTo(QRectF(12, 14, 24, 26), 180, 180); m.lineTo(36, 8);
        p.drawPath(m);
        p.drawLine(QPointF(8, 12), QPointF(16, 12)); p.drawLine(QPointF(32, 12), QPointF(40, 12));
    } else if (name == "bug") {
        p.setBrush(c);
        p.drawEllipse(QRectF(16, 16, 16, 24));
        p.drawEllipse(QRectF(19, 8, 10, 9));
        for (const double y : {20.0, 28.0, 36.0}) {
            const double tip = y + (y - 28) * 0.5;
            p.drawLine(QPointF(16, y), QPointF(7, tip));
            p.drawLine(QPointF(32, y), QPointF(41, tip));
        }
    } else if (name == "library") {
        p.drawRect(QRectF(8, 10, 9, 30));
        p.drawRect(QRectF(19, 10, 9, 30));
        p.save();
        p.translate(31, 12);
        p.rotate(-14);
        p.drawRect(QRectF(0, 0, 9, 29));
        p.restore();
        p.drawLine(QPointF(6, 42), QPointF(44, 42));
    } else if (name == "scope") {
        p.drawRoundedRect(QRectF(6, 9, 36, 28), 3, 3);
        QPainterPath w;
        w.moveTo(10, 28);
        for (int i = 0; i <= 28; ++i) w.lineTo(10 + i, 23 - 7 * std::sin(i / 28.0 * 2 * M_PI));
        p.drawPath(w);
        p.drawLine(QPointF(16, 41), QPointF(32, 41));
    } else if (name == "meter") {
        p.drawRoundedRect(QRectF(11, 5, 26, 38), 4, 4);
        p.drawRect(QRectF(15, 9, 18, 9));
        p.drawEllipse(QPointF(24, 30), 6, 6);
        p.drawLine(QPointF(24, 30), QPointF(27, 26));
    } else if (name == "grip") {
        p.setBrush(c);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 2; ++j) p.drawEllipse(QPointF(18 + 12 * j, 12 + 12 * i), 2.8, 2.8);
    } else if (name == "flip-layout") {
        p.drawRect(QRectF(8, 8, 10, 32));
        p.drawRect(QRectF(22, 30, 18, 10));
        arrowHead({34, 22}, {24, 12});
        p.drawLine(QPointF(24, 12), QPointF(34, 22));
    } else if (name == "folder") {
        QPainterPath d;
        d.moveTo(7, 38); d.lineTo(7, 11); d.lineTo(19, 11); d.lineTo(24, 17); d.lineTo(41, 17); d.lineTo(41, 38);
        d.closeSubpath();
        p.drawPath(d);
    } else if (name == "chip") {
        p.drawRoundedRect(QRectF(14, 8, 20, 32), 2, 2);
        for (int y : {14, 24, 34}) {
            p.drawLine(QPointF(7, y), QPointF(14, y));
            p.drawLine(QPointF(34, y), QPointF(41, y));
        }
    } else if (name == "home") {
        p.drawPolyline(QPolygonF{QPointF(6, 24), QPointF(24, 8), QPointF(42, 24)});
        p.drawPolyline(QPolygonF{QPointF(12, 20), QPointF(12, 40), QPointF(36, 40), QPointF(36, 20)});
    }
    p.end();
    return QIcon(pm);
}

} // namespace simc::ui

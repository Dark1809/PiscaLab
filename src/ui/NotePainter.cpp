// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "NotePainter.h"

#include "Theme.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>

namespace simc::ui {

namespace {
// Texts are laid out once at this size and then scaled, so that they take the
// same room at any zoom and on paper.
constexpr int kLayout = 48;
constexpr double kPad = 0.5; // around the title of a box, in grid units

QFont layoutFont(const Note& n, QFont f) {
    f = withoutLigatures(f);
    f.setPixelSize(kLayout);
    f.setBold(n.bold);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

double scaleOf(const Note& n) { return n.size / 12.0 / kLayout; }

QSizeF textSize(const Note& n, const QFont& font) {
    const QRectF r = QFontMetricsF(layoutFont(n, font)).boundingRect(QRectF(0, 0, 1e6, 1e6), Qt::AlignLeft | Qt::AlignTop, QString::fromStdString(n.text));
    return QSizeF(r.width() + 2, r.height()) * scaleOf(n);
}
} // namespace

QRectF NotePainter::title(const Note& n, const QFont& font) {
    if (n.kind != Note::Kind::Box || n.text.empty()) return {};
    return QRectF(QPointF(n.x + kPad, n.y + kPad / 2), textSize(n, font));
}

QRectF NotePainter::box(const Note& n, const QFont& font) {
    if (n.kind == Note::Kind::Box) return QRectF(n.x, n.y, n.width, n.height);
    const QSizeF s = textSize(n, font);
    return QRectF(QPointF(n.x, n.y), n.rotation % 2 ? s.transposed() : s);
}

QColor NotePainter::color(Note::Color c) {
    // In the order of Note::Color.
    static constexpr QRgb kReference[Note::kColors] = {0xe6eaf2, 0x9aa4b5, 0x5b8def, 0x2fd27a, 0xf5c542, 0xf5a623, 0xe5484d, 0xa48bfa};
    return themed(kReference[int(c)]);
}

void NotePainter::paint(QPainter& p, const Note& n, QPointF origin, double step, const QColor& color, const QFont& font) {
    const QRectF grid = box(n, font);
    const QRectF r(origin + grid.topLeft() * step, grid.size() * step);
    p.save();
    QRectF text = r;
    if (n.kind == Note::Kind::Box) {
        const Qt::PenStyle styles[Note::kLines] = {Qt::SolidLine, Qt::DashLine, Qt::DotLine};
        p.setPen(QPen(color, n.thickness * 1.5 * step / 12, styles[int(n.line)], Qt::FlatCap, Qt::MiterJoin));
        QColor inside = color;
        inside.setAlpha(28);
        p.setBrush(n.filled ? QBrush(inside) : QBrush(Qt::NoBrush));
        p.drawRect(r);
        const QRectF t = title(n, font);
        text = QRectF(origin + t.topLeft() * step, t.size() * step);
    }
    if (!n.text.empty()) {
        p.setPen(color);
        p.setFont(layoutFont(n, font));
        p.translate(text.center());
        p.rotate(90.0 * n.rotation);
        const double k = scaleOf(n) * step;
        p.scale(k, k);
        const QSizeF s = (n.rotation % 2 ? text.size().transposed() : text.size()) / k;
        p.drawText(QRectF(QPointF(-s.width() / 2, -s.height() / 2), s), Qt::AlignLeft | Qt::AlignTop | Qt::TextDontClip, QString::fromStdString(n.text));
    }
    p.restore();
}

} // namespace simc::ui

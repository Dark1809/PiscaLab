// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "Brand.h"

#include "Theme.h"

#include <QCoreApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace simc::ui {

QString Brand::name() { return QStringLiteral("PiscaLab"); }

QString Brand::tagline() { return QCoreApplication::translate("Brand", "Simulador de circuitos eletrônicos e embarcados"); }

QString Brand::repository() { return QStringLiteral(SIMC_REPOSITORY); }

QColor Brand::accent() { return QColor(0x2f, 0xd2, 0x7a); }

namespace {

QString currentTheme() { return Theme::current(); }

// Path from "M x y L x y H x V y Q cx cy x y Z" (absolute, SVG letters).
QPainterPath path(const char* text) {
    QPainterPath out;
    const QStringList t = QString::fromLatin1(text).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QChar cmd;
    qsizetype i = 0;
    auto num = [&] { return i < t.size() ? t[i++].toDouble() : 0.0; };
    while (i < t.size()) {
        if (t[i][0].isLetter()) cmd = t[i++][0];
        const QPointF at = out.currentPosition();
        if (cmd == QLatin1Char('H')) {
            out.lineTo(num(), at.y());
        } else if (cmd == QLatin1Char('V')) {
            out.lineTo(at.x(), num());
        } else if (cmd == QLatin1Char('Z')) {
            out.closeSubpath();
        } else {
            const double x = num(), y = num();
            if (cmd == QLatin1Char('M')) {
                out.moveTo(x, y);
                cmd = QLatin1Char('L');
            } else if (cmd == QLatin1Char('L')) {
                out.lineTo(x, y);
            } else if (cmd == QLatin1Char('Q')) {
                const double ex = num(), ey = num();
                out.quadTo(x, y, ex, ey);
            } else {
                break; // not a letter we use
            }
        }
    }
    return out;
}

const char* const kBolt = "M 276 172 L 196 278 H 246 L 226 352 L 316 240 H 262 Z";

void line(QPainter& p, const char* d, const QBrush& color, double width) {
    p.strokePath(path(d), QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
}

void solid(QPainter& p, const QPainterPath& shape, const QBrush& color, double round = 0) {
    p.fillPath(shape, color);
    if (round > 0) p.strokePath(shape, QPen(color, round, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
}

// Solder pad: a ring, so the background shows through the hole.
void pad(QPainter& p, double x, double y, const QColor& c, double r = 14, double width = 12) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(c, width));
    p.drawEllipse(QPointF(x, y), r, r);
}

QLinearGradient vertical(double y0, double y1, const QColor& a, const QColor& b) {
    QLinearGradient g(0, y0, 0, y1);
    g.setColorAt(0, a);
    g.setColorAt(1, b);
    return g;
}

// The flask on a 512 x 512 canvas. `small` drops what an icon cannot show.
void drawFlask(QPainter& p, const Brand::Colors& c, Brand::Style style, bool small) {
    const double w = small ? 38 : 28;
    // Component leads, bent into little feet.
    line(p, "M 196 385 V 474 H 152 M 316 385 V 474 H 360", c.legs, w - 4);
    const QPainterPath glass = path("M 212 40 V 160 L 90 342 Q 64 382 112 382 H 400 Q 448 382 422 342 L 300 160 V 40");
    QColor tint = c.glassBottom;
    tint.setAlphaF(0.14);
    p.fillPath(glass, tint);
    const QBrush blue = vertical(30, 380, c.glassTop, c.glassBottom);
    p.strokePath(glass, QPen(blue, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    line(p, "M 182 40 H 330", blue, w);

    if (style == Brand::Style::Chip && !small) {
        line(p, "M 184 262 H 328 M 176 294 H 336 M 168 326 H 344", c.legs, 13);
        QPainterPath body;
        body.addRoundedRect(QRectF(200, 232, 112, 124), 14, 14);
        p.fillPath(body, vertical(232, 356, c.boltTop, c.boltBottom));
        p.fillPath(path("M 266 244 L 222 302 H 250 L 240 344 L 290 284 H 260 Z"), c.ink);
        pad(p, 256, 186, c.pads, 9, 8);
        pad(p, 256, 120, c.pads, 7, 7);
        return;
    }
    p.save();
    p.translate(26, 4);
    p.scale(0.9, 0.9);
    solid(p, path(kBolt), vertical(172, 352, c.boltTop, c.boltBottom), 12);
    p.restore();
    if (small) return;
    line(p, "M 176 370 V 346 L 160 330 M 336 370 V 322 L 322 308", c.pads, 12);
    pad(p, 150, 320, c.pads, 9, 8);
    pad(p, 312, 298, c.pads, 9, 8);
    pad(p, 256, 120, c.pads, 9, 8);
}

// Extent of the name in drawing units; y goes from kTop to kBottom.
constexpr double kTop = 34, kBottom = 356, kLeft = 21;
constexpr double kChipWidth = 1034, kTracesWidth = 1057;

// The letters: 45 degree corners like PCB traces, baseline at y = 290.
void drawName(QPainter& p, const Brand::Colors& c, Brand::Style style) {
    constexpr double w = 27;
    double x = 0;
    auto letter = [&](double advance, auto draw) {
        p.save();
        p.translate(x, 0);
        draw();
        p.restore();
        x += advance;
    };
    letter(150, [&] {
        line(p, "M 0 263 V 100 H 72 L 104 132 V 178 L 72 210 H 44", c.letters, w);
        pad(p, 0, 290, c.pads);
    });
    letter(48, [&] { // the dot of the i is a spark
        line(p, "M 0 290 V 182", c.letters, w);
        p.translate(0, 122);
        p.scale(0.42, 0.42);
        p.translate(-256, -262);
        solid(p, path(kBolt), style == Brand::Style::Chip ? c.chip : c.lab, 20);
    });
    letter(140, [&] {
        line(p, "M 59 170 H 24 L 4 190 V 210 L 24 230 H 64 L 84 250 V 270 L 64 290 H 29", c.letters, w);
        pad(p, 86, 170, c.pads);
        pad(p, 2, 290, c.pads);
    });
    letter(134, [&] {
        line(p, "M 63 170 H 30 L 0 200 V 260 L 30 290 H 84", c.letters, w);
        pad(p, 90, 170, c.pads);
    });
    if (style == Brand::Style::Chip) {
        // The wire of the "a" goes into the chip.
        letter(150, [&] { line(p, "M 92 170 H 30 L 0 200 V 260 L 30 290 H 92 M 92 170 V 290 H 150", c.letters, w); });
        for (int i = 0; i < 5; ++i) {
            const double px = x + 47 + i * 74;
            p.setPen(QPen(c.legs, 22, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(px, 45), QPointF(px, 80));
            p.drawLine(QPointF(px, 310), QPointF(px, 345));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(c.chip);
        p.drawRoundedRect(QRectF(x, 62, 390, 266), 24, 24);
        p.setBrush(c.ink);
        p.drawEllipse(QPointF(x + 356, 96), 11, 11); // mark of pin 1
        x += 44;
        letter(104, [&] { line(p, "M 0 112 V 278 H 66", c.ink, w); });
        letter(126, [&] { line(p, "M 80 170 H 26 L 0 196 V 252 L 26 278 H 80 M 80 170 V 278", c.ink, w); });
        letter(0, [&] { line(p, "M 0 112 V 278 H 54 L 80 252 V 196 L 54 170 H 0", c.ink, w); });
        return;
    }
    letter(146, [&] { line(p, "M 92 170 H 30 L 0 200 V 260 L 30 290 H 92 M 92 170 V 290", c.letters, w); });
    letter(172, [&] { // the foot of the L is a resistor
        line(p, "M 0 127 V 290 H 18", c.lab, w);
        line(p, "M 18 290 H 28 L 38 262 L 58 318 L 78 262 L 98 318 L 108 290 H 124", c.lab, 15);
        pad(p, 0, 100, c.pads);
    });
    letter(140, [&] { line(p, "M 92 170 H 30 L 0 200 V 260 L 30 290 H 92 M 92 170 V 290", c.lab, w); });
    letter(0, [&] {
        line(p, "M 0 127 V 290 H 62 L 92 260 V 200 L 62 170 H 0", c.lab, w);
        pad(p, 0, 100, c.pads);
    });
}

} // namespace

Brand::Colors Brand::colors(const QString& themeId) {
    auto c = [](QRgb v) { return QColor::fromRgb(v); };
    if (themeId == QLatin1String("claro"))
        return {c(0x5b93f7), c(0x2f5fd6), c(0xffc53d), c(0xf08c00), c(0x7f8fb0), c(0x0f8f68),
                c(0x17213a), c(0xc05f00), c(0xffa81f), c(0x17213a)};
    if (themeId == QLatin1String("papel"))
        return {c(0x4b8494), c(0x2b5a68), c(0xf0b429), c(0xc4620a), c(0x8a7650), c(0x4f7326),
                c(0x2e2617), c(0xa8500a), c(0xdf9526), c(0x2e2617)};
    if (themeId == QLatin1String("violeta"))
        return {c(0xc9a3ff), c(0x8f55f5), c(0xffe07a), c(0xff8f3f), c(0xb9a6dc), c(0x4fe0c0),
                c(0xf1ebfb), c(0xffb84d), c(0xffb84d), c(0x251a3e)};
    if (themeId == QLatin1String("contraste"))
        return {c(0x66ccff), c(0x66ccff), c(0xffe600), c(0xffe600), c(0xffffff), c(0x00ff9c),
                c(0xffffff), c(0xffe600), c(0xffe600), c(0x000000)};
    return {c(0x7fb0ff), c(0x3f74f0), c(0xffe066), c(0xff9d1c), c(0x9fb0d0), c(0x38d39f),
            c(0xe8eefc), c(0xffb52e), c(0xffb52e), c(0x17213a)};
}

void Brand::paintLogo(QPainter& p, const QRectF& box, Style style) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const double side = qMin(box.width(), box.height());
    p.translate(box.center() - QPointF(side, side) / 2);
    p.scale(side / 512, side / 512);
    drawFlask(p, colors(currentTheme()), style, side < 40);
    p.restore();
}

double Brand::nameRatio(Style style) {
    return (style == Style::Chip ? kChipWidth : kTracesWidth) / (kBottom - kTop);
}

void Brand::paintName(QPainter& p, const QRectF& box, Style style) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const double k = qMin(box.height() / (kBottom - kTop), box.width() / (nameRatio(style) * (kBottom - kTop)));
    p.translate(box.left(), box.center().y());
    p.scale(k, k);
    p.translate(kLeft, -(kTop + kBottom) / 2);
    drawName(p, colors(currentTheme()), style);
    p.restore();
}

QIcon Brand::icon() {
    QIcon icon;
    for (int s : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap pm(s, s);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(s / 512.0, s / 512.0);
        p.setPen(Qt::NoPen);
        p.setBrush(vertical(0, 512, QColor(0x1c, 0x27, 0x40), QColor(0x10, 0x15, 0x1f)));
        p.drawRoundedRect(QRectF(0, 0, 512, 512), 112, 112);
        const bool small = s < 40;
        const double k = small ? 0.9 : 0.765;
        p.translate(256 * (1 - k), 256 * (1 - k));
        p.scale(k, k);
        drawFlask(p, colors(QStringLiteral("escuro")), Style::Chip, small);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

} // namespace simc::ui

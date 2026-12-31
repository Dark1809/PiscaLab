// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "SymbolPainter.h"
#include "Language.h"
#include "Theme.h"

#include <QCoreApplication>
#include <QFontMetricsF>
#include <QImage>
#include <QPainterPath>
#include <QPolygonF>
#include <QRadialGradient>

#include "UiText.h"
#include "WavePreview.h"

#include "simc/core/Connectors.h"
#include "simc/core/BoxPart.h"
#include "simc/core/Component.h"
#include "simc/core/Digital.h"
#include "simc/core/Displays.h"
#include "simc/core/Modules.h"
#include "simc/core/GenericParts.h"
#include "simc/core/Schematic.h"

#include <cmath>
#include <set>

namespace simc::ui {

namespace {
QPointF P(double x, double y, double u) { return {x * u, y * u}; }

// Signal of a generator; `without` when there is no part to ask.
std::string waveOf(const Component* c, const char* without) {
    const auto* g = dynamic_cast<const GenericPart*>(c);
    return g ? g->option("wave") : std::string(without);
}

// One pin generator, in grid units.
constexpr double kSupplyStem = 1.2, kSupplyHeight = 1.55, kSupplyCell = 1.25;

double supplyVolts(const Component* c) { return c ? c->parameter("voltage").value_or(12.0) : 12.0; }

// Without the sign, which has its own cell.
QString supplyText(const Component* c) {
    if (waveOf(c, "dc") != "dc") return UiText::generatorLabel(*c);
    return UiText::format(std::abs(supplyVolts(c)), "V").remove(QLatin1Char(' '));
}

// The first cell: narrow for a sign, wider for the shape of a signal.
double supplyCell(const Component* c) { return waveOf(c, "dc") == "dc" ? kSupplyCell : 1.9; }

QFont supplyFont(double u) {
    QFont f;
    f.setPixelSize(std::max(1, int(std::lround(0.92 * u))));
    f.setWeight(QFont::DemiBold);
    return f;
}

// The glass of a display keeps its own colours in every theme, like the meters.
QColor blend(const QColor& from, const QColor& to, double k) {
    k = std::clamp(k, 0.0, 1.0);
    return QColor(int(from.red() + (to.red() - from.red()) * k), int(from.green() + (to.green() - from.green()) * k),
                  int(from.blue() + (to.blue() - from.blue()) * k));
}

// One digit of 7 segments and its dot, centred at `at`; `light`: brightness
// of a, b, c, d, e, f, g, dp.
// The symbol of a mirrored part is mirrored, but its text still reads: it is
// turned over inside its box. `upright`: text that goes up, along a pin.
void writeText(QPainter& p, const QRectF& box, int align, const QString& text, bool upright = false) {
    if (p.transform().determinant() >= 0) {
        p.drawText(box, align, text);
        return;
    }
    p.save();
    p.translate(box.center());
    if (upright) {
        p.scale(1, -1);
    } else {
        p.scale(-1, 1);
        const int side = align & (Qt::AlignLeft | Qt::AlignRight);
        if (side == Qt::AlignLeft || side == Qt::AlignRight) align ^= Qt::AlignLeft | Qt::AlignRight;
    }
    p.drawText(QRectF(-box.width() / 2, -box.height() / 2, box.width(), box.height()), align, text);
    p.restore();
}

// With `names`, the letter of each segment is written on it, never turned or
// mirrored: a "b" upside down would read as a "q".
void drawDigit(QPainter& p, QPointF at, double height, const double* light, const QColor& colour, bool names = false) {
    const double h = height / 2, w = height * 0.27, t = height * 0.055;
    const auto bar = [&](QPointF a, QPointF b, double level) {
        // A bar from a to b with pointed ends, a little slanted as in the real ones.
        const QPointF along = (b - a) / std::hypot(b.x() - a.x(), b.y() - a.y());
        const QPointF side(-along.y() * t, along.x() * t);
        a += along * t * 0.35;
        b -= along * t * 0.35;
        QPolygonF shape{a, a + along * t + side, b - along * t + side, b, b - along * t - side, a + along * t - side};
        for (QPointF& q : shape) q = at + QPointF(q.x() - q.y() * 0.09, q.y());
        p.setBrush(onPaper(blend(QColor(0x2b, 0x2e, 0x36), colour, level)));
        p.drawPolygon(shape);
    };
    p.setPen(Qt::NoPen);
    const QPointF tl(-w, -h + t), tr(w, -h + t), ml(-w, 0), mr(w, 0), bl(-w, h - t), br(w, h - t);
    bar(tl, tr, light[0]);
    bar(tr, mr, light[1]);
    bar(mr, br, light[2]);
    bar(bl, br, light[3]);
    bar(ml, bl, light[4]);
    bar(tl, ml, light[5]);
    bar(ml, mr, light[6]);
    p.setBrush(onPaper(blend(QColor(0x2b, 0x2e, 0x36), colour, light[7])));
    const QPointF point = at + QPointF(w * 1.32 - h * 0.08, h - t);
    p.drawEllipse(point, t * 1.1, t * 1.1);
    if (!names) return;

    const QTransform w0 = p.transform();
    const double scale = std::sqrt(std::abs(w0.determinant()));
    if (scale <= 0) return;
    const QTransform upright = QTransform(w0.m11() / scale, w0.m12() / scale, w0.m21() / scale, w0.m22() / scale, 0, 0).inverted();
    const QPointF middles[] = {(tl + tr) / 2, (tr + mr) / 2, (mr + br) / 2, (bl + br) / 2, (ml + bl) / 2, (tl + ml) / 2, (ml + mr) / 2};
    static const char* const kNames[] = {"a", "b", "c", "d", "e", "f", "g", "dp"};
    for (int i = 0; i < 8; ++i) {
        const QColor under = onPaper(blend(QColor(0x2b, 0x2e, 0x36), colour, light[i]));
        const QPointF centre = i == 7 ? point : at + QPointF(middles[i].x() - middles[i].y() * 0.09, middles[i].y());
        QFont f = p.font();
        f.setBold(true);
        f.setPixelSize(std::max(1, int(t * (i == 7 ? 1.25 : 1.75))));
        p.save();
        p.setFont(f);
        p.setPen(qGray(under.rgb()) > 105 ? QColor(0x08, 0x0a, 0x0e) : QColor(0xe6, 0xec, 0xf5));
        p.translate(centre);
        p.setTransform(upright, true);
        // Centred by its ink: the line of the font would leave "a" low and "g" lower.
        const QString name = QLatin1String(kNames[i]);
        const QRectF ink = QFontMetricsF(f).tightBoundingRect(name);
        p.drawText(-ink.center(), name);
        p.restore();
    }
}

void drawImage(QPainter& p, const QRectF& to, const QImage& image) {
    // Sharp dots, but not when several of them share a pixel of the screen.
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, to.width() * p.device()->devicePixelRatioF() < 1.6 * image.width());
    p.drawImage(to, image);
    p.restore();
}
} // namespace

void SymbolPainter::strokes(QPainter& p, const std::vector<SymbolStroke>& drawing, double u) {
    p.save();
    const QPen pen = p.pen();
    QColor inside = pen.color();
    inside.setAlphaF(inside.alphaF() * 0.35);
    for (const auto& s : drawing) {
        const auto& q = s.points;
        if (q.empty()) continue;
        p.setBrush(s.filled ? QBrush(inside) : QBrush(Qt::NoBrush));
        auto at = [&](size_t i) { return P(q[i].x, q[i].y, u); };
        switch (s.kind) {
        case SymbolStroke::Kind::Line: {
            QPolygonF line;
            for (size_t i = 0; i < q.size(); ++i) line << at(i);
            if (s.filled || (q.size() > 2 && q.front() == q.back())) p.drawPolygon(line);
            else p.drawPolyline(line);
            break;
        }
        case SymbolStroke::Kind::Rect:
            if (q.size() == 2) p.drawRect(QRectF(at(0), at(1)).normalized());
            break;
        case SymbolStroke::Kind::Ellipse:
            if (q.size() == 2) p.drawEllipse(QRectF(at(0), at(1)).normalized());
            break;
        case SymbolStroke::Kind::Arc: {
            if (q.size() != 3) break;
            // The circle through the three points.
            const QPointF a = at(0), m = at(1), b = at(2);
            const double d = 2 * (a.x() * (m.y() - b.y()) + m.x() * (b.y() - a.y()) + b.x() * (a.y() - m.y()));
            if (std::abs(d) < 1e-6) {
                p.drawPolyline(QPolygonF{a, m, b});
                break;
            }
            const double aa = QPointF::dotProduct(a, a), mm = QPointF::dotProduct(m, m), bb = QPointF::dotProduct(b, b);
            const QPointF c((aa * (m.y() - b.y()) + mm * (b.y() - a.y()) + bb * (a.y() - m.y())) / d,
                            (aa * (b.x() - m.x()) + mm * (a.x() - b.x()) + bb * (m.x() - a.x())) / d);
            const double r = QLineF(c, a).length();
            auto angle = [&](QPointF w) { return QLineF(c, w).angle(); }; // counterclockwise, in degrees
            const double from = angle(a);
            const double to = std::fmod(angle(b) - from + 720, 360), way = std::fmod(angle(m) - from + 720, 360);
            QPainterPath path;
            const QRectF box(c - QPointF(r, r), c + QPointF(r, r));
            path.arcMoveTo(box, from);
            path.arcTo(box, from, way <= to ? to : to - 360);
            p.drawPath(path);
            break;
        }
        case SymbolStroke::Kind::Text: {
            QFont f = p.font();
            f.setBold(false);
            f.setPixelSize(std::max(1, int(std::lround(s.size * u))));
            p.setFont(f);
            writeText(p, QRectF(at(0) - QPointF(40 * u, 2 * s.size * u), at(0) + QPointF(40 * u, 2 * s.size * u)), Qt::AlignCenter, QString::fromStdString(s.text));
            break;
        }
        }
    }
    p.restore();
}

int KeypadShape::keyAt(double px, double py) {
    const int column = int(std::lround((px - x) / stepX)), row = int(std::lround((py - y) / stepY));
    if (column < 0 || column > 3 || row < 0 || row > 3) return -1;
    const bool inside = std::abs(px - x - stepX * column) <= half && std::abs(py - y - stepY * row) <= half;
    return inside ? row * 4 + column : -1;
}

std::vector<SymbolSlider> symbolSliders(const std::string& kindId) {
    if (kindId == "hcsr04") return {{"distance", -7.5, 7.5, 2.4, 2.0, 410.0}};
    if (kindId == "dht11") return {{"celsius", -3.8, 3.8, 0.6, 0.0, 50.0}, {"humidity", -3.8, 3.8, 3.5, 20.0, 90.0}};
    if (kindId == "bmp280") return {{"ambient", -4.6, 4.6, 0.2, -40.0, 85.0}, {"pressure", -4.6, 4.6, 3.7, 300.0, 1100.0}};
    if (kindId == "mpu6050") return {{"roll", -4.6, 4.6, 0.2, -90.0, 90.0}, {"pitch", -4.6, 4.6, 3.7, -90.0, 90.0}};
    if (kindId == "bh1750") return {{"lux", -4.6, 4.6, 3.2, 0.0, 50000.0, true}};
    return {};
}

double SymbolSlider::place(double value) const {
    const double v = std::clamp(value, min, max);
    return x0 + (x1 - x0) * (logarithmic ? std::log1p(v - min) / std::log1p(max - min) : (v - min) / (max - min));
}

double SymbolSlider::valueAt(double x) const {
    const double f = std::clamp((x - x0) / (x1 - x0), 0.0, 1.0);
    if (!logarithmic) return std::round(min + f * (max - min));
    const double v = min + std::expm1(f * std::log1p(max - min));
    const double unit = std::pow(10.0, std::max(0.0, std::floor(std::log10(std::max(v, 1.0))) - 1)); // two digits are enough
    return std::clamp(std::round(v / unit) * unit, min, max);
}

double SymbolSlider::step(double value, bool up) const {
    const double by = logarithmic ? std::max(1.0, std::round(std::abs(value) * 0.1)) : 1.0;
    return std::clamp(value + (up ? by : -by), min, max);
}

void SymbolPainter::draw(QPainter& p, const std::string& k, double u, const Component* comp, bool lit,
                         const QColor& light, const DisplayFrame* frame) {
    p.setBrush(Qt::NoBrush);
    auto line = [&](double x1, double y1, double x2, double y2) { p.drawLine(P(x1, y1, u), P(x2, y2, u)); };
    auto bubble = [&](double x, double y) { p.drawEllipse(P(x, y, u), 0.4 * u, 0.4 * u); };
    auto text = [&](double x, double y, const QString& t, int align, double size = 0.9) {
        QFont f = p.font();
        f.setPixelSize(std::max(7, int(size * u)));
        p.setFont(f);
        const QRectF r(P(x - 4, y - 1, u), P(x + 4, y + 1, u));
        QRectF box = r;
        if (align & Qt::AlignLeft) box = QRectF(P(x, y - 1, u), P(x + 6, y + 1, u));
        if (align & Qt::AlignRight) box = QRectF(P(x - 6, y - 1, u), P(x, y + 1, u));
        // Many fonts lose the combining overline of Q\u0305: draw the bar.
        const bool bar = t.endsWith(QChar(0x0305));
        const QString shown = bar ? t.chopped(1) : t;
        writeText(p, box, align | Qt::AlignVCenter, shown);
        if (bar) {
            const QRectF over = p.boundingRect(box, align | Qt::AlignVCenter, shown);
            const double top = over.center().y() - 0.55 * f.pixelSize();
            p.drawLine(QPointF(over.left(), top), QPointF(over.right(), top));
        }
    };

    // --- Box parts (microcontroller, board or user part, telas/Imagem 8) ---
    if (comp && comp->boxDefinition()) {
        const BoxDefinition& d = *comp->boxDefinition();
        const SymbolShape s = boxShape(d);
        const bool dip = isDipLayout(d);
        if (d.ownSymbol) {
            strokes(p, d.drawing, u);
            for (size_t i = 0; i < d.pins.size() && i < s.pins.size(); ++i) {
                const GridPoint at = s.pins[i];
                const char side = d.pins[i].side;
                const int dx = side == 'R' ? -1 : side == 'T' || side == 'B' ? 0 : 1, dy = side == 'T' ? 1 : side == 'B' ? -1 : 0;
                const double x = at.x + dx * kOwnPinLength, y = at.y + dy * kOwnPinLength;
                line(at.x, at.y, x, y);
                const QString name = QString::fromStdString(d.pins[i].name);
                const int align = dx > 0 ? Qt::AlignLeft : dx < 0 ? Qt::AlignRight : Qt::AlignHCenter;
                if (d.showPinNames) text(x + 0.3 * dx, y + 0.6 * dy, name, align, 0.7);
                if (d.showPinNumbers && d.pins[i].number > 0) {
                    const QPen keep = p.pen();
                    p.setPen(keep.color().darker(135));
                    const QString number = QString::number(d.pins[i].number);
                    if (dx) text(at.x + dx * 1.0, y - 0.55, number, Qt::AlignHCenter, 0.6);
                    else text(x + 0.25, at.y + dy * 1.0, number, Qt::AlignLeft, 0.6);
                    p.setPen(keep);
                }
            }
        } else if (dip) {
            // Like the chip seen from above: notch on the top edge marks pin 1's end.
            QPainterPath body(P(s.bodyMin.x, s.bodyMin.y, u));
            body.lineTo(P(-1, s.bodyMin.y, u));
            body.arcTo(QRectF(P(-1, s.bodyMin.y - 1, u), P(1, s.bodyMin.y + 1, u)), 180, 180);
            body.lineTo(P(s.bodyMax.x, s.bodyMin.y, u));
            body.lineTo(P(s.bodyMax.x, s.bodyMax.y, u));
            body.lineTo(P(s.bodyMin.x, s.bodyMax.y, u));
            body.closeSubpath();
            p.drawPath(body);
        } else {
            p.drawRect(QRectF(P(s.bodyMin.x, s.bodyMin.y, u), P(s.bodyMax.x, s.bodyMax.y, u)));
            if (isPackageLayout(d)) // QFP: the dot next to pin 1, as printed on the chip
                p.drawEllipse(P(s.bodyMin.x + 1.2, s.bodyMin.y + 1.2, u), 0.4 * u, 0.4 * u);
        }
        const bool package = isPackageLayout(d);
        // Upright names for top and bottom pins of a package (pins two units apart).
        auto upright = [&](double x, double y, const QString& t, bool fromTop) {
            QFont f = p.font();
            f.setPixelSize(std::max(7, int(0.7 * u)));
            p.setFont(f);
            p.save();
            p.translate(P(x, y, u));
            p.rotate(-90);
            const QRectF box = fromTop ? QRectF(-6 * u, -0.5 * u, 6 * u, u) : QRectF(0, -0.5 * u, 6 * u, u);
            writeText(p, box, (fromTop ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, t, true);
            p.restore();
        };
        for (size_t i = 0; !d.ownSymbol && i < d.pins.size() && i < s.pins.size(); ++i) {
            const GridPoint pp = s.pins[i];
            const QString name = QString::fromStdString(d.pins[i].name);
            if (d.pins[i].number > 0) {
                // Package pin number, small, above the pin line outside the body.
                const QString num = QString::number(d.pins[i].number);
                const QPen keep = p.pen();
                p.setPen(keep.color().darker(135));
                switch (d.pins[i].side) {
                case 'R': text(s.bodyMax.x + 0.2, pp.y - 0.55, num, Qt::AlignLeft, 0.6); break;
                case 'T': upright(pp.x + 0.55, s.bodyMin.y - 0.2, num, false); break;
                case 'B': upright(pp.x + 0.55, s.bodyMax.y + 0.2, num, true); break;
                default: text(s.bodyMin.x - 0.2, pp.y - 0.55, num, Qt::AlignRight, 0.6); break;
                }
                p.setPen(keep);
            }
            switch (d.pins[i].side) {
            case 'R':
                line(pp.x, pp.y, s.bodyMax.x, pp.y);
                text(s.bodyMax.x - 0.3, pp.y, name, Qt::AlignRight, 0.75);
                break;
            case 'T':
                line(pp.x, pp.y, pp.x, s.bodyMin.y);
                if (package) upright(pp.x, s.bodyMin.y + 0.3, name, true);
                else text(pp.x, s.bodyMin.y + 0.7, name, Qt::AlignHCenter, 0.7);
                break;
            case 'B':
                line(pp.x, pp.y, pp.x, s.bodyMax.y);
                if (package) upright(pp.x, s.bodyMax.y - 0.3, name, false);
                else text(pp.x, s.bodyMax.y - 0.7, name, Qt::AlignHCenter, 0.7);
                break;
            default:
                line(pp.x, pp.y, s.bodyMin.x, pp.y);
                text(s.bodyMin.x + 0.3, pp.y, name, Qt::AlignLeft, 0.75);
                break;
            }
        }
        if (!d.ownSymbol) {
            QFont f = p.font();
            f.setBold(true);
            f.setPixelSize(std::max(8, int(1.0 * u)));
            p.setFont(f);
            writeText(p, QRectF(P(s.bodyMin.x + 0.5, -1.4, u), P(s.bodyMax.x - 0.5, 0.2, u)), Qt::AlignCenter,
                       Language::libraryText(d.title));
            f.setBold(false);
            p.setFont(f);
            text(0, 0.9, Language::libraryText(d.subtitle), Qt::AlignHCenter, 0.7);
        }
        if (!d.boardLed.empty()) {
            // The LED of the board (LED L): lit while its pin is high.
            // Inside the box, left of the names of the right-hand pins.
            size_t rightName = 0;
            for (const auto& bp : d.pins)
                if (bp.side == 'R') rightName = std::max(rightName, bp.name.size());
            const double lx = s.bodyMax.x - 0.45 * double(rightName) - 1.2;
            const double ly = s.bodyMin.y + 2.2;
            const QPointF c = P(lx, ly, u);
            const QPen keep = p.pen();
            if (lit) {
                QColor inner(255, 210, 80, 230), outer(255, 160, 0, 0), body(255, 200, 60);
                double size = 1.2;
                if (light.isValid()) {
                    // Programs usually send a dim colour, because the real
                    // LED dazzles: show the hue, and the brightness as the
                    // size of the glow.
                    const int top = std::max({light.red(), light.green(), light.blue(), 1});
                    body = QColor(light.red() * 255 / top, light.green() * 255 / top, light.blue() * 255 / top);
                    inner = outer = body;
                    inner.setAlpha(230);
                    outer.setAlpha(0);
                    size = 1.0 + 0.8 * std::sqrt(top / 255.0);
                }
                QRadialGradient glow(c, size * u);
                glow.setColorAt(0, inner);
                glow.setColorAt(1, outer);
                p.setPen(Qt::NoPen);
                p.setBrush(glow);
                p.drawEllipse(c, size * u, size * u);
                p.setBrush(body);
            }
            p.setPen(keep);
            p.drawEllipse(c, 0.45 * u, 0.45 * u);
            p.setBrush(Qt::NoBrush);
            const bool rgb = d.boardLedKind == BoxDefinition::LedKind::Rgb;
            text(lx - 0.7, ly, rgb ? QStringLiteral("RGB") : QStringLiteral("L"), Qt::AlignRight, 0.7);
        }
        return;
    }

    // --- Logic gates (distinctive shapes) ---
    static const std::set<std::string> gates{
        "and2", "and3", "and4", "nand2", "nand3", "nand4", "or2", "or3", "or4", "nor2", "nor3", "nor4", "xor2", "xnor2"};
    if (gates.count(k)) {
        const bool inverted = k[0] == 'n' || k == "xnor2";
        const bool orFamily = k.find("or") != std::string::npos;
        const int inputs = k.back() - '0';
        // The body grows with the inputs; h is half its height.
        const double h = inputs;
        QPainterPath body;
        if (!orFamily) {
            const double round = 2.0;
            body.moveTo(P(-2, -h, u));
            body.lineTo(P(0, -h, u));
            body.arcTo(QRectF(P(-round, -h, u), P(round, h, u)), 90, -180);
            body.lineTo(P(-2, h, u));
            body.closeSubpath();
        } else {
            body.moveTo(P(-2, -h, u));
            body.quadTo(P(1, -h, u), P(2.2, 0, u));
            body.quadTo(P(1, h, u), P(-2, h, u));
            body.quadTo(P(-1, 0, u), P(-2, -h, u));
            if (k[0] == 'x') {
                QPainterPath extra(P(-2.6, -h, u));
                extra.quadTo(P(-1.6, 0, u), P(-2.6, h, u));
                p.drawPath(extra);
            }
        }
        for (int i = 0; i < inputs; ++i) {
            const double y = 2 * i - inputs + 1;
            // The back of an OR is a curve: the wire goes as far as it does.
            const double back = -2 + (1 - (y / h) * (y / h)) * 0.5;
            line(-4, y, orFamily ? back : -2, y);
        }
        p.drawPath(body);
        const double tip = orFamily ? 2.2 : 2.0;
        if (inverted) {
            bubble(tip + 0.4, 0);
            line(tip + 0.8, 0, 4, 0);
        } else {
            line(tip, 0, 4, 0);
        }
        return;
    }
    if (k == "not" || k == "buffer" || k == "tribuf") {
        QPainterPath tri(P(-2, -2, u));
        tri.lineTo(P(1.6, 0, u));
        tri.lineTo(P(-2, 2, u));
        tri.closeSubpath();
        p.drawPath(tri);
        line(-4, 0, -2, 0);
        if (k == "not") {
            bubble(2.0, 0);
            line(2.4, 0, 4, 0);
        } else {
            line(1.6, 0, 4, 0);
        }
        if (k == "tribuf") line(0, 3, 0, 0.89); // enable, up to the side
        return;
    }

    // --- Blocks: rectangle with named pins ---
    const LogicBlockSpec* spec = LogicBlock::spec(k);
    const bool isBlock = spec || k == "dff" || k == "jkff" || k == "tff" || k == "srlatch" || k == "counter4" || k == "mux2";
    if (isBlock && comp) {
        const SymbolShape s = symbolShape(k);
        p.drawRect(QRectF(P(s.bodyMin.x, s.bodyMin.y, u), P(s.bodyMax.x, s.bodyMax.y, u)));
        const auto& pins = comp->pins();
        for (size_t i = 0; i < pins.size() && i < s.pins.size(); ++i) {
            const GridPoint pp = s.pins[i];
            const QString name = QString::fromStdString(pins[i].name);
            if (pp.y > s.bodyMax.y) { // select inputs, at the bottom
                line(pp.x, pp.y, pp.x, s.bodyMax.y);
                text(pp.x, s.bodyMax.y - 0.7, name, Qt::AlignHCenter, 0.85);
                continue;
            }
            const bool left = pp.x < 0;
            const double edge = left ? s.bodyMin.x : s.bodyMax.x;
            const bool falling = name == QString::fromUtf8("CLK\u0305");
            if (falling) { // the bubble says "on the falling edge"
                bubble(edge - 0.4, pp.y);
                line(pp.x, pp.y, edge - 0.8, pp.y);
            } else {
                line(pp.x, pp.y, edge, pp.y);
            }
            if (falling || (name == QLatin1String("CLK") && k != "counter4")) {
                // Clock input: the usual triangle instead of the name.
                line(edge, pp.y - 0.5, edge + 0.7, pp.y);
                line(edge + 0.7, pp.y, edge, pp.y + 0.5);
                continue;
            }
            text(left ? edge + 0.3 : edge - 0.3, pp.y, name, left ? Qt::AlignLeft : Qt::AlignRight, 0.85);
        }
        const QString title = spec ? QString::fromStdString(spec->title)
                                   : QString::fromLatin1(k == "dff" ? "D" : k == "jkff" ? "JK" : k == "tff" ? "T" : k == "srlatch" ? "SR"
                                                         : k == "counter4" ? "CTR4" : "MUX");
        text(0, s.bodyMin.y + 1.0, title, Qt::AlignHCenter, 0.9);
        return;
    }
    if (k == "lhex" && comp) {
        const SymbolShape s = symbolShape(k);
        const QPen outline = p.pen();
        p.setBrush(onPaper(QColor(0x15, 0x17, 0x1c)));
        p.drawRect(QRectF(P(s.bodyMin.x, s.bodyMin.y, u), P(s.bodyMax.x, s.bodyMax.y, u)));
        p.setBrush(Qt::NoBrush);
        for (size_t i = 0; i < s.pins.size(); ++i) {
            p.setPen(outline);
            line(s.pins[i].x, s.pins[i].y, s.pins[i].x, s.bodyMax.y);
            p.setPen(onPaper(QColor(0xc9, 0xd3, 0xe2)));
            text(s.pins[i].x, s.bodyMax.y - 0.7, QString::fromStdString(comp->pins()[i].name), Qt::AlignHCenter, 0.7);
        }
        const std::vector<double> none(8, 0.0);
        const auto& levels = frame && frame->segments.size() == none.size() ? frame->segments : none;
        drawDigit(p, P(0, -0.9, u), 6.6 * u, levels.data(), QColor(0xff, 0x3b, 0x30));
        p.setPen(outline);
        p.setBrush(Qt::NoBrush);
        return;
    }
    if (k == "clock") {
        p.drawEllipse(P(0, 0, u), 2 * u, 2 * u);
        QPainterPath w(P(-1.2, 0.7, u));
        w.lineTo(P(-0.6, 0.7, u));
        w.lineTo(P(-0.6, -0.7, u));
        w.lineTo(P(0.3, -0.7, u));
        w.lineTo(P(0.3, 0.7, u));
        w.lineTo(P(1.2, 0.7, u));
        p.drawPath(w);
        line(2, 0, 4, 0);
        return;
    }
    if (k == "lswitch") {
        p.drawRect(QRectF(P(-2, -1, u), P(1, 1, u)));
        const bool high = comp && comp->parameter("state").value_or(1) == 1.0;
        text(-0.5, 0, high ? QStringLiteral("1") : QStringLiteral("0"), Qt::AlignHCenter, 1.2);
        line(1, 0, 3, 0);
        return;
    }
    if (k == "lled") {
        if (lit) {
            QRadialGradient glow(P(0, 0, u), 2.2 * u);
            glow.setColorAt(0, QColor(255, 210, 60, 200));
            glow.setColorAt(1, QColor(255, 210, 60, 0));
            p.save();
            p.setPen(Qt::NoPen);
            p.setBrush(glow);
            p.drawEllipse(P(0, 0, u), 2.2 * u, 2.2 * u);
            p.restore();
            p.setBrush(QColor(255, 214, 80));
        }
        p.drawEllipse(P(0, 0, u), 1.0 * u, 1.0 * u);
        p.setBrush(Qt::NoBrush);
        line(-3, 0, -1, 0);
        return;
    }

    auto arrow = [&](double x1, double y1, double x2, double y2) {
        // Filled arrow head at (x2, y2), pointing from (x1, y1).
        const double dx = x2 - x1, dy = y2 - y1, len = std::hypot(dx, dy);
        const double ux = dx / len, uy = dy / len;
        QPainterPath h;
        h.moveTo(P(x2, y2, u));
        h.lineTo(P(x2 - 0.6 * ux + 0.3 * uy, y2 - 0.6 * uy - 0.3 * ux, u));
        h.lineTo(P(x2 - 0.6 * ux - 0.3 * uy, y2 - 0.6 * uy + 0.3 * ux, u));
        h.closeSubpath();
        p.save();
        p.setBrush(p.pen().color());
        p.drawPath(h);
        p.restore();
    };
    // Diode body: triangle pointing right between x1 and x2 with the bar.
    auto diodeBody = [&](double cx, double cy, bool right, int bar) {
        const double d = right ? 1 : -1;
        QPainterPath t(P(cx - 0.8 * d, cy - 0.9, u));
        t.lineTo(P(cx + 0.8 * d, cy, u));
        t.lineTo(P(cx - 0.8 * d, cy + 0.9, u));
        t.closeSubpath();
        p.drawPath(t);
        const double bx = cx + 0.8 * d;
        line(bx, cy - 0.9, bx, cy + 0.9);
        if (bar == 1) { // zener: bent ends
            line(bx, cy - 0.9, bx - 0.4 * d, cy - 1.2);
            line(bx, cy + 0.9, bx + 0.4 * d, cy + 1.2);
        } else if (bar == 2) { // Schottky: S-shaped ends
            line(bx, cy - 0.9, bx + 0.35, cy - 0.9);
            line(bx + 0.35, cy - 0.9, bx + 0.35, cy - 0.6);
            line(bx, cy + 0.9, bx - 0.35, cy + 0.9);
            line(bx - 0.35, cy + 0.9, bx - 0.35, cy + 0.6);
        }
    };
    if (k == "diode" || k == "zener" || k == "schottky" || k == "led") {
        line(-3, 0, -0.8, 0);
        line(0.8, 0, 3, 0);
        if (k == "led") {
            const QColor colors[] = {QColor(255, 70, 60), QColor(60, 220, 90), QColor(70, 140, 255),
                                            QColor(255, 210, 50), themed(0xe6eaf2)};
            const int ci = comp ? std::clamp(int(comp->parameter("color").value_or(0)), 0, 4) : 0;
            const QColor col = colors[ci];
            if (lit) {
                QRadialGradient glow(P(0, 0, u), 2.6 * u);
                glow.setColorAt(0, QColor(col.red(), col.green(), col.blue(), 210));
                glow.setColorAt(1, QColor(col.red(), col.green(), col.blue(), 0));
                p.save();
                p.setPen(Qt::NoPen);
                p.setBrush(glow);
                p.drawEllipse(P(0, 0, u), 2.6 * u, 2.6 * u);
                p.restore();
                p.setBrush(col);
            }
            diodeBody(0, 0, true, 0);
            p.setBrush(Qt::NoBrush);
            p.save();
            QPen pen = p.pen();
            pen.setColor(col);
            p.setPen(pen);
            line(-0.1, -1.1, 0.6, -1.9);
            arrow(-0.1, -1.1, 0.6, -1.9);
            line(0.6, -0.9, 1.3, -1.7);
            arrow(0.6, -0.9, 1.3, -1.7);
            p.restore();
            return;
        }
        diodeBody(0, 0, true, k == "zener" ? 1 : k == "schottky" ? 2 : 0);
        return;
    }
    if (k == "diac") {
        line(-3, 0, -0.8, 0);
        line(0.8, 0, 3, 0);
        line(-0.8, -1.3, -0.8, 1.3);
        line(0.8, -1.3, 0.8, 1.3);
        QPainterPath a(P(-0.8, -1.2, u));
        a.lineTo(P(0.8, -0.6, u));
        a.lineTo(P(-0.8, 0.0, u));
        a.closeSubpath();
        QPainterPath b(P(0.8, 0.0, u));
        b.lineTo(P(-0.8, 0.6, u));
        b.lineTo(P(0.8, 1.2, u));
        b.closeSubpath();
        p.drawPath(a);
        p.drawPath(b);
        return;
    }
    if (k == "scr") {
        line(-3, 0, -0.8, 0);
        line(0.8, 0, 3, 0);
        diodeBody(0, 0, true, 0);
        line(0.8, 0.6, 1, 1);
        line(1, 1, 1, 3);
        return;
    }
    if (k == "triac") {
        // Two antiparallel triangles between two bars, gate from the MT1 side.
        line(-3, 0, -0.8, 0);
        line(0.8, 0, 3, 0);
        line(-0.8, -1.4, -0.8, 1.4);
        line(0.8, -1.4, 0.8, 1.4);
        QPainterPath a(P(-0.8, -1.3, u));
        a.lineTo(P(0.8, -0.65, u));
        a.lineTo(P(-0.8, 0.0, u));
        a.closeSubpath();
        QPainterPath b(P(0.8, 0.0, u));
        b.lineTo(P(-0.8, 0.65, u));
        b.lineTo(P(0.8, 1.3, u));
        b.closeSubpath();
        p.drawPath(a);
        p.drawPath(b);
        line(0.8, 1.0, 1, 1.5);
        line(1, 1.5, 1, 3);
        text(-1.6, -1.8, QStringLiteral("2"), Qt::AlignHCenter, 0.7);
        text(1.6, -1.8, QStringLiteral("1"), Qt::AlignHCenter, 0.7);
        return;
    }
    if (k == "bridge") {
        QPainterPath dia(P(0, -3, u));
        dia.lineTo(P(3, 0, u));
        dia.lineTo(P(0, 3, u));
        dia.lineTo(P(-3, 0, u));
        dia.closeSubpath();
        p.drawPath(dia);
        line(0, -4, 0, -3);
        line(0, 3, 0, 4);
        line(3, 0, 4, 0);
        line(-4, 0, -3, 0);
        // Small diodes on each side, all pointing to "+" (right).
        auto small = [&](double x, double y, double dx, double dy) {
            const double l = std::hypot(dx, dy);
            const double ux = dx / l, uy = dy / l;
            QPainterPath t(P(x - 0.4 * ux - 0.4 * uy, y - 0.4 * uy + 0.4 * ux, u));
            t.lineTo(P(x + 0.4 * ux, y + 0.4 * uy, u));
            t.lineTo(P(x - 0.4 * ux + 0.4 * uy, y - 0.4 * uy - 0.4 * ux, u));
            t.closeSubpath();
            p.drawPath(t);
            line(x + 0.4 * ux - 0.4 * uy, y + 0.4 * uy + 0.4 * ux, x + 0.4 * ux + 0.4 * uy, y + 0.4 * uy - 0.4 * ux);
        };
        small(1.5, -1.5, 1, 1);
        small(1.5, 1.5, 1, -1);
        small(-1.5, -1.5, 1, -1);
        small(-1.5, 1.5, 1, 1);
        text(3.1, -0.9, QStringLiteral("+"), Qt::AlignLeft, 0.9);
        text(-3.1, -0.9, QStringLiteral("−"), Qt::AlignRight, 0.9);
        text(0.4, -3.4, QStringLiteral("~"), Qt::AlignLeft, 0.9);
        text(0.4, 3.4, QStringLiteral("~"), Qt::AlignLeft, 0.9);
        return;
    }
    if (k == "opamp") {
        QPainterPath tri(P(-3, -2.5, u));
        tri.lineTo(P(3, 0, u));
        tri.lineTo(P(-3, 2.5, u));
        tri.closeSubpath();
        p.drawPath(tri);
        line(-4, -1, -3, -1);
        line(-4, 1, -3, 1);
        line(3, 0, 4, 0);
        line(0, -3, 0, -1.25);
        line(0, 1.25, 0, 3);
        text(-2.5, -1, QStringLiteral("−"), Qt::AlignLeft, 1.0);
        text(-2.5, 1, QStringLiteral("+"), Qt::AlignLeft, 1.0);
        return;
    }
    if (k == "regulator") {
        p.drawRect(QRectF(P(-2, -1, u), P(2, 1.5, u)));
        line(-4, 0, -2, 0);
        line(2, 0, 4, 0);
        line(0, 1.5, 0, 3);
        text(0, -0.1, QStringLiteral("REG"), Qt::AlignHCenter, 0.8);
        text(-1.9, 0.9, QStringLiteral("IN"), Qt::AlignLeft, 0.6);
        text(1.9, 0.9, QStringLiteral("OUT"), Qt::AlignRight, 0.6);
        return;
    }
    if (k == "transformer") {
        line(-3, -2, -1.2, -2);
        line(-3, 2, -1.2, 2);
        line(1.2, -2, 3, -2);
        line(1.2, 2, 3, 2);
        for (int i = 0; i < 4; ++i) {
            p.drawArc(QRectF(P(-1.7, -2 + i, u), P(-0.7, -1 + i, u)), 90 * 16, -180 * 16);
            p.drawArc(QRectF(P(0.7, -2 + i, u), P(1.7, -1 + i, u)), 90 * 16, 180 * 16);
        }
        line(-0.25, -2, -0.25, 2);
        line(0.25, -2, 0.25, 2);
        p.drawEllipse(P(-1.6, -2.4, u), 0.15 * u, 0.15 * u);
        p.drawEllipse(P(1.6, -2.4, u), 0.15 * u, 0.15 * u);
        return;
    }
    if (k == "ecap") {
        line(-3, 0, -0.35, 0);
        line(0.6, 0, 3, 0);
        line(-0.35, -1.3, -0.35, 1.3);
        p.drawArc(QRectF(P(0.35, -1.4, u), P(1.6, 1.4, u)), 110 * 16, 140 * 16);
        text(-1.2, -1.3, QStringLiteral("+"), Qt::AlignHCenter, 0.9);
        return;
    }
    if (k == "lamp") {
        if (lit) {
            QRadialGradient glow(P(0, 0, u), 2.8 * u);
            glow.setColorAt(0, QColor(255, 220, 120, 210));
            glow.setColorAt(1, QColor(255, 220, 120, 0));
            p.save();
            p.setPen(Qt::NoPen);
            p.setBrush(glow);
            p.drawEllipse(P(0, 0, u), 2.8 * u, 2.8 * u);
            p.restore();
        }
        line(-3, 0, -1.3, 0);
        line(1.3, 0, 3, 0);
        p.drawEllipse(P(0, 0, u), 1.3 * u, 1.3 * u);
        line(-0.9, -0.9, 0.9, 0.9);
        line(-0.9, 0.9, 0.9, -0.9);
        return;
    }
    if (k == "crystal") { // the slice of quartz between its two plates
        line(-3, 0, -0.9, 0);
        line(0.9, 0, 3, 0);
        line(-0.9, -1.2, -0.9, 1.2);
        line(0.9, -1.2, 0.9, 1.2);
        p.drawRect(QRectF(P(-0.45, -1.5, u), P(0.45, 1.5, u)));
        return;
    }
    if (k == "spdt") {
        const bool toB = comp && comp->parameter("state").value_or(0) == 1.0;
        line(-3, 0, -1.2, 0);
        line(1.2, -1, 3, -1);
        line(1.2, 1, 3, 1);
        p.drawEllipse(P(-1, 0, u), 0.2 * u, 0.2 * u);
        p.drawEllipse(P(1, -1, u), 0.2 * u, 0.2 * u);
        p.drawEllipse(P(1, 1, u), 0.2 * u, 0.2 * u);
        line(-0.8, 0, 0.85, toB ? 0.9 : -0.9);
        text(2, -1.8, QStringLiteral("A"), Qt::AlignHCenter, 0.7);
        text(2, 1.8, QStringLiteral("B"), Qt::AlignHCenter, 0.7);
        return;
    }
    if (k == "motor-dc" || k == "motor-dcp") {
        p.drawEllipse(P(0, 0, u), 2.4 * u, 2.4 * u);
        line(0, -4, 0, -2.4);
        line(0, 2.4, 0, 4);
        text(0, -0.3, QStringLiteral("M"), Qt::AlignHCenter, 1.6);
        // Ideal motor: "=" (direct current); with parameters: "R L".
        text(0, 1.3, k == "motor-dc" ? QStringLiteral("=") : QStringLiteral("R L"), Qt::AlignHCenter, 0.7);
        text(0.5, -3.3, QStringLiteral("+"), Qt::AlignLeft, 0.8);
        return;
    }
    if (isDisplayKind(k) && comp) {
        const SymbolShape s = symbolShape(k);
        const QPen outline = p.pen();
        const QRectF body(P(s.bodyMin.x, s.bodyMin.y, u), P(s.bodyMax.x, s.bodyMax.y, u));
        const bool leds = isSegmentKind(k) || isLedMatrixKind(k);
        const int look = std::max(0, int(comp->parameter(leds ? "color" : "screen").value_or(0)));
        static const QColor kLedColours[] = {QColor(0xff, 0x3b, 0x30), QColor(0x3d, 0xf0, 0x6a), QColor(0x4c, 0x9b, 0xff),
                                             QColor(0xff, 0xd0, 0x2e), QColor(0xf4, 0xf7, 0xff)};
        p.setBrush(onPaper(leds ? QColor(0x15, 0x17, 0x1c) : QColor(0x10, 0x3a, 0x33)));
        p.drawRect(body);
        p.setBrush(Qt::NoBrush);
        const auto& pins = comp->pins();
        for (size_t i = 0; i < pins.size() && i < s.pins.size(); ++i) {
            const GridPoint pp = s.pins[i];
            const QString name = QString::fromStdString(pins[i].name);
            p.setPen(outline);
            if (pp.x < s.bodyMin.x) line(pp.x, pp.y, s.bodyMin.x, pp.y);
            else line(pp.x, pp.y, pp.x, pp.y < 0 ? s.bodyMin.y : s.bodyMax.y);
            p.setPen(onPaper(QColor(0xc9, 0xd3, 0xe2)));
            if (pp.x < s.bodyMin.x) text(s.bodyMin.x + 0.25, pp.y, name, Qt::AlignLeft, 0.7);
            else text(pp.x, pp.y < 0 ? s.bodyMin.y + 0.7 : s.bodyMax.y - 0.7, name, Qt::AlignHCenter, 0.7);
        }
        if (isSegmentKind(k)) {
            const int digits = k == "seg7" ? 1 : 4;
            const std::vector<double> none(size_t(digits) * 8, 0.0);
            const auto& levels = frame && frame->segments.size() == none.size() ? frame->segments : none;
            for (int d = 0; d < digits; ++d)
                drawDigit(p, P(digits == 1 ? 0 : -10.5 + 7.0 * d, 0, u), 8.4 * u, &levels[size_t(d) * 8], kLedColours[std::min(look, 4)], true);
        } else if (isLedMatrixKind(k)) {
            const int modules = k == "matrix8x8" ? 1 : 4, columns = 8 * modules;
            const double dot = (modules == 1 ? 1.5 : 1.15) * u;
            const QPointF middle = P((s.bodyMin.x + s.bodyMax.x) / 2.0 + 1.0, 0, u);
            const QRectF face(middle - QPointF(columns * dot / 2, 4 * dot), QSizeF(columns * dot, 8 * dot));
            p.setPen(Qt::NoPen);
            p.setBrush(onPaper(QColor(0x05, 0x06, 0x08)));
            p.drawRect(face);
            const QColor dark = onPaper(QColor(0x2a, 0x2d, 0x33)), on = kLedColours[std::min(look, 4)];
            const bool some = frame && frame->width == columns && frame->dots.size() == size_t(columns * 8);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < columns; ++x) {
                    const int light = some ? frame->dots[size_t(y * columns + x)] : 0;
                    p.setBrush(light ? blend(dark, on, light / 255.0) : dark);
                    p.drawEllipse(face.topLeft() + QPointF((x + 0.5) * dot, (y + 0.5) * dot), 0.41 * dot, 0.41 * dot);
                }
            p.setPen(QPen(onPaper(QColor(0x3a, 0x3e, 0x46)), 0.06 * u));
            for (int m = 1; m < modules; ++m) p.drawLine(face.topLeft() + QPointF(8 * m * dot, 0), face.bottomLeft() + QPointF(8 * m * dot, 0));
        } else if (const auto [columns, rows] = colourSize(k); columns > 0) {
            const QRectF glass = body.adjusted(1.0 * u, 2.0 * u, -1.0 * u, -1.0 * u);
            const double dot = std::min(glass.width() / columns, glass.height() / rows);
            const QRectF face(glass.center() - QPointF(columns * dot / 2, rows * dot / 2), QSizeF(columns * dot, rows * dot));
            p.setPen(Qt::NoPen);
            const QColor off = onPaper(QColor(0x0b, 0x0c, 0x0f));
            p.setBrush(off);
            p.drawRect(glass);
            if (frame && frame->colours && frame->width == columns && frame->height == rows && frame->backlight > 0) {
                const int light = int(std::lround(std::sqrt(frame->backlight) * 256));
                QImage image(columns, rows, QImage::Format_RGB32);
                for (int y = 0; y < rows; ++y) {
                    auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
                    const std::uint32_t* from = &(*frame->colours)[size_t(y) * size_t(columns)];
                    for (int x = 0; x < columns; ++x) {
                        const auto part = [&](int shift, int least) { return least + (int(from[x] >> shift & 255) - least) * light / 256; };
                        row[x] = light >= 256 ? 0xFF000000u | from[x]
                                              : qRgb(std::max(0, part(16, off.red())), std::max(0, part(8, off.green())), std::max(0, part(0, off.blue())));
                    }
                }
                drawImage(p, face, image);
            }
        } else if (k == "oled12864" || k == "oled12864spi") {
            const QRectF glass(P(-13, -7, u), P(13, 7, u));
            p.setPen(Qt::NoPen);
            p.setBrush(onPaper(QColor(0x05, 0x06, 0x08)));
            p.drawRect(glass);
            if (frame && frame->width > 0) {
                const QColor on = look == 0 ? QColor(0xf2, 0xf8, 0xff) : QColor(0x5a, 0xc0, 0xff);
                QImage image(frame->width, frame->height, QImage::Format_RGB32);
                for (int y = 0; y < image.height(); ++y) {
                    auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
                    for (int x = 0; x < image.width(); ++x)
                        row[x] = blend(QColor(0x05, 0x06, 0x08), on, frame->dots[size_t(y * image.width() + x)] / 255.0).rgb();
                }
                drawImage(p, QRectF(P(-12.5, -6.25, u), P(12.5, 6.25, u)), image);
            }
        } else {
            const auto [columns, lines] = lcdSize(k);
            const int w = columns * 6 - 1, h = lines * 9 - 1;
            const bool side = s.pins.front().x < s.bodyMin.x; // I2C: pins on the left
            const QPointF middle = P((s.bodyMin.x + s.bodyMax.x) / 2.0 + (side ? 1.0 : 0.0), side ? 0 : 0.7, u);
            const double dot = (columns == 16 ? 0.345 : 0.305) * u;
            const QRectF text(middle - QPointF(w * dot / 2, h * dot / 2), QSizeF(w * dot, h * dot));
            // Blue: light text on blue. Green: dark text on green.
            const double light = frame ? frame->backlight : 0.0;
            const QColor back = onPaper(look == 0 ? blend(QColor(0x14, 0x20, 0x4a), QColor(0x1f, 0x45, 0xe0), light)
                                                  : blend(QColor(0x5d, 0x6b, 0x3a), QColor(0xa6, 0xcf, 0x33), light));
            const QColor ink = look == 0 ? blend(QColor(0x5f, 0x6f, 0x9a), QColor(0xf4, 0xf8, 0xff), light)
                                         : blend(QColor(0x1b, 0x22, 0x14), QColor(0x18, 0x26, 0x0a), light);
            p.setPen(Qt::NoPen);
            p.setBrush(back);
            p.drawRect(text.adjusted(-0.8 * u, -0.7 * u, 0.8 * u, 0.7 * u));
            QImage image(w, h, QImage::Format_RGB32);
            const bool some = frame && frame->width == w && frame->height == h;
            for (int y = 0; y < h; ++y) {
                auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
                for (int x = 0; x < w; ++x) {
                    const bool gap = x % 6 == 5 || y % 9 == 8;
                    const bool on = some && frame->dots[size_t(y * w + x)];
                    const double shade = gap ? 0.0 : std::max(0.05, some ? (on ? frame->contrast : frame->ghost * frame->contrast) : 0.0);
                    row[x] = blend(back, ink, shade).rgb();
                }
            }
            drawImage(p, text, image);
        }
        p.setPen(outline);
        p.setBrush(Qt::NoBrush);
        return;
    }
    if ((k == "servo" || k == "stepper" || k == "stepper-uni") && comp) {
        const SymbolShape s = symbolShape(k);
        p.drawRect(QRectF(P(s.bodyMin.x, s.bodyMin.y, u), P(s.bodyMax.x, s.bodyMax.y, u)));
        const auto& pins = comp->pins();
        for (size_t i = 0; i < pins.size() && i < s.pins.size(); ++i) {
            const GridPoint pp = s.pins[i];
            line(pp.x, pp.y, s.bodyMin.x, pp.y);
            text(s.bodyMin.x + 0.3, pp.y, QString::fromStdString(pins[i].name), Qt::AlignLeft, 0.75);
        }
        p.drawEllipse(P(1.3, 0, u), 1.4 * u, 1.4 * u);
        text(1.3, 0.9, QStringLiteral("M"), Qt::AlignHCenter, 0.6);
        text(0, s.bodyMax.y + 0.8, k == "servo" ? QCoreApplication::translate("SymbolPainter", "SERVO") : QCoreApplication::translate("SymbolPainter", "PASSO"), Qt::AlignHCenter, 0.75);
        return;
    }
    if (k == "joystick" && comp) {
        using J = JoystickShape;
        const SymbolShape s = symbolShape(k);
        p.drawRoundedRect(QRectF(P(s.bodyMin.x, s.bodyMin.y, u), P(s.bodyMax.x, s.bodyMax.y, u)), 0.5 * u, 0.5 * u);
        const auto& pins = comp->pins();
        for (size_t i = 0; i < pins.size() && i < s.pins.size(); ++i) {
            const GridPoint pp = s.pins[i];
            line(pp.x, pp.y, s.bodyMin.x, pp.y);
            text(s.bodyMin.x + 0.3, pp.y, QString::fromStdString(pins[i].name), Qt::AlignLeft, 0.75);
        }
        // The stick moves as on the screen (right = X up, up = Y up) whatever
        // the rotation or mirroring of the part.
        const QTransform w = p.worldTransform();
        const double scale = std::sqrt(std::abs(w.determinant()));
        const QTransform turn(w.m11() / scale, w.m12() / scale, w.m21() / scale, w.m22() / scale, 0, 0);
        const double x = comp->parameter("x").value_or(50.0), y = comp->parameter("y").value_or(50.0);
        const QPointF to = turn.inverted().map(QPointF((x - 50.0) / 50.0 * J::travel, -(y - 50.0) / 50.0 * J::travel));
        p.save();
        QPen thin = p.pen();
        thin.setWidthF(thin.widthF() * 0.5);
        p.setPen(thin);
        p.drawRoundedRect(QRectF(P(J::stickX - J::area, J::stickY - J::area, u), P(J::stickX + J::area, J::stickY + J::area, u)),
                          0.8 * u, 0.8 * u);
        line(J::stickX - J::travel, J::stickY, J::stickX + J::travel, J::stickY);
        line(J::stickX, J::stickY - J::travel, J::stickX, J::stickY + J::travel);
        p.restore();
        p.save();
        const QPointF knob(J::stickX + to.x(), J::stickY + to.y());
        line(J::stickX, J::stickY, knob.x(), knob.y());
        QColor fill = p.pen().color();
        fill.setAlpha(fill.alpha() / 2);
        p.setBrush(fill);
        p.drawEllipse(P(knob.x(), knob.y(), u), 0.95 * u, 0.95 * u);
        const bool pressed = comp->parameter("state").value_or(0) == 1.0;
        if (!pressed) p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(P(J::buttonX - J::buttonW, J::buttonY - J::buttonH, u), P(J::buttonX + J::buttonW, J::buttonY + J::buttonH, u)),
                          0.4 * u, 0.4 * u);
        p.restore();
        text(J::buttonX, J::buttonY, QCoreApplication::translate("SymbolPainter", "botão"), Qt::AlignHCenter, 0.75);
        return;
    }
    if (const ConnectorSpec* conn = Connector::spec(k); conn && comp) {
        const SymbolShape s = symbolShape(*comp);
        const auto& pins = comp->pins();
        const auto name = [&](size_t i) { return QString::fromStdString(pins[i].name); };
        const QRectF body(P(s.bodyMin.x, s.bodyMin.y, u), P(s.bodyMax.x, s.bodyMax.y, u));
        const QColor ink = p.pen().color();
        QColor soft = ink;
        soft.setAlphaF(soft.alphaF() * 0.14);
        p.save();
        p.setBrush(soft);
        p.drawRoundedRect(body, 0.45 * u, 0.45 * u);
        p.restore();
        const bool special = conn->supply || k == "conn-audio";
        for (size_t i = 0; i < pins.size() && i < s.pins.size(); ++i) {
            const double x = s.pins[i].x, y = s.pins[i].y;
            if (special) { // pins on the right
                if (k == "conn-audio") continue;
                line(x, y, s.bodyMax.x, y);
                text(s.bodyMax.x - 0.35, y, name(i) == QLatin1String("-") ? QStringLiteral("−") : name(i), Qt::AlignRight, 0.8);
                continue;
            }
            // Towards the inside of the body: +1 on the left, -1 on the right.
            const double in = x <= s.bodyMin.x ? 1 : -1, edge = in > 0 ? s.bodyMin.x : s.bodyMax.x;
            if (k == "conn-socket" || k == "conn-socket2") {
                // A cup, open towards the pin that comes in.
                line(x, y, edge + in * 0.55, y);
                const double middle = edge + in * 1.15;
                p.drawArc(QRectF(P(middle - 0.6, y - 0.6, u), P(middle + 0.6, y + 0.6, u)), (in > 0 ? 90 : -90) * 16, 180 * 16);
            } else if (k == "conn-screw") {
                line(x, y, edge + in * 0.35, y);
                p.drawEllipse(P(edge + in, y, u), 0.65 * u, 0.65 * u);
                line(edge + in - 0.4, y + 0.4, edge + in + 0.4, y - 0.4);
            } else {
                line(x, y, edge + in * 0.4, y);
                p.save();
                p.setBrush(ink);
                p.drawRoundedRect(QRectF(P(edge + in * 0.4, y - 0.22, u), P(edge + in * 1.4, y + 0.22, u)).normalized(), 0.2 * u, 0.2 * u);
                p.restore();
            }
            if (k == "conn-icsp") text(edge + in * 1.7, y, name(i), in > 0 ? Qt::AlignLeft : Qt::AlignRight, 0.8);
            // Number of the pin, over its wire.
            text(edge - in * 1.0, y - 0.5, QString::fromStdString(pins[i].number), Qt::AlignHCenter, 0.65);
        }
        if (k == "conn-jst") { // the wall with the openings for the key
            const double wall = s.bodyMax.x - 0.35;
            line(wall, s.bodyMin.y + 0.5, wall, s.bodyMax.y - 0.5);
        }
        if (k == "conn-dc") { // the jack as the plug sees it
            p.drawEllipse(P(-1.9, 0, u), 1.45 * u, 1.45 * u);
            p.save();
            p.setBrush(ink);
            p.drawEllipse(P(-1.9, 0, u), 0.45 * u, 0.45 * u);
            p.restore();
        }
        if (k == "conn-usbc") {
            p.drawRoundedRect(QRectF(P(-3.1, -2.3, u), P(-1.3, 2.3, u)), 0.9 * u, 0.9 * u);
            p.save();
            p.setBrush(ink);
            p.drawRoundedRect(QRectF(P(-2.4, -1.4, u), P(-2.0, 1.4, u)), 0.2 * u, 0.2 * u);
            p.restore();
        }
        if (k == "conn-audio") {
            // Tip and ring touch the plug with a spring; the sleeve is the frame.
            p.drawPolyline(QPolygonF{P(4, -2, u), P(-1.7, -2, u), P(-2.3, -1.2, u), P(-2.9, -2, u)});
            p.drawPolyline(QPolygonF{P(4, 0, u), P(0.1, 0, u), P(-0.5, -0.8, u), P(-1.1, 0, u)});
            p.drawPolyline(QPolygonF{P(4, 2, u), P(-3.1, 2, u), P(-3.1, 0.6, u)});
            for (int i = 0; i < 3; ++i) text(2.6, s.pins[size_t(i)].y - 0.55, name(size_t(i)), Qt::AlignRight, 0.75);
        }
        return;
    }
    if ((isKeypadKind(k) || isSensorKind(k) || isBusModuleKind(k) || isSdCardKind(k)) && comp) {
        const SymbolShape s = symbolShape(k);
        const QPen outline = p.pen();
        QPen thin = outline;
        thin.setWidthF(outline.widthF() * 0.6);
        QColor soft = outline.color();
        soft.setAlpha(soft.alpha() / 5);
        p.drawRoundedRect(QRectF(P(s.bodyMin.x, s.bodyMin.y, u), P(s.bodyMax.x, s.bodyMax.y, u)), 0.5 * u, 0.5 * u);
        const auto& pins = comp->pins();
        for (size_t i = 0; i < pins.size() && i < s.pins.size(); ++i) {
            const GridPoint pp = s.pins[i];
            const QString name = QString::fromStdString(pins[i].name);
            if (pp.x < s.bodyMin.x) {
                line(pp.x, pp.y, s.bodyMin.x, pp.y);
                text(s.bodyMin.x + 0.3, pp.y, name, Qt::AlignLeft, 0.7);
            } else {
                line(pp.x, pp.y, pp.x, s.bodyMax.y);
                text(pp.x, s.bodyMax.y - 0.7, name, Qt::AlignHCenter, 0.6);
            }
        }
        p.save();
        p.setPen(thin);
        if (isKeypadKind(k)) {
            using K = KeypadShape;
            const auto down = unsigned(comp->parameter("keys").value_or(0));
            for (int i = 0; i < 16; ++i) {
                const double x = K::x + K::stepX * (i % 4), y = K::y + K::stepY * (i / 4);
                QColor fill = outline.color();
                fill.setAlpha(down >> i & 1 ? fill.alpha() * 3 / 5 : fill.alpha() / 8);
                p.setBrush(fill);
                p.drawRoundedRect(QRectF(P(x - K::half, y - K::half, u), P(x + K::half, y + K::half, u)), 0.4 * u, 0.4 * u);
                text(x, y, QString::fromStdString(keypadLabels()[size_t(i)]), Qt::AlignHCenter, 1.3);
            }
        } else if (k == "hcsr04") {
            // The two transducers, with their mesh.
            for (const double x : {-5.6, 5.6}) {
                p.setBrush(soft);
                p.drawEllipse(P(x, -1.7, u), 2.6 * u, 2.6 * u);
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(P(x, -1.7, u), 1.9 * u, 1.9 * u);
                p.drawEllipse(P(x, -1.7, u), 0.9 * u, 0.9 * u);
            }
        } else if (k == "mpu6050") {
            // A level: the board as the values tilt it.
            const double roll = comp->parameter("roll").value_or(0) * 3.14159265358979 / 180, up = comp->parameter("pitch").value_or(0) / 90 * 1.2;
            p.setBrush(soft);
            p.drawEllipse(P(0, -4.3, u), 1.9 * u, 1.9 * u);
            const double c = 1.9 * std::cos(roll), s2 = 1.9 * std::sin(roll);
            line(-c, -4.3 - up - s2, c, -4.3 - up + s2);
            line(0, -4.6, 0, -4.0);
            line(-0.3, -4.3, 0.3, -4.3);
        } else if (k == "bmp280") {
            p.setBrush(soft);
            p.drawRoundedRect(QRectF(P(-1.6, -6.1, u), P(1.6, -2.9, u)), 0.3 * u, 0.3 * u);
            p.drawEllipse(P(0.8, -5.2, u), 0.3 * u, 0.3 * u);
        } else if (k == "bh1750") {
            p.setBrush(soft);
            p.drawEllipse(P(0, -3.4, u), 1.3 * u, 1.3 * u);
            for (int i = 0; i < 8; ++i) {
                const double a = i * 3.14159265358979 / 4;
                line(1.8 * std::cos(a), -3.4 + 1.8 * std::sin(a), 2.5 * std::cos(a), -3.4 + 2.5 * std::sin(a));
            }
        } else if (k == "ds3231") {
            p.setBrush(soft);
            p.drawEllipse(P(0, -1.6, u), 3.2 * u, 3.2 * u);
            line(0, -1.6, 0, -3.9);
            line(0, -1.6, 1.6, -0.7);
            for (int i = 0; i < 12; ++i) {
                const double a = i * 3.14159265358979 / 6;
                line(2.7 * std::cos(a), -1.6 + 2.7 * std::sin(a), 3.2 * std::cos(a), -1.6 + 3.2 * std::sin(a));
            }
        } else if (isSdCardKind(k)) {
            // The card, with its cut corner and contacts.
            p.setBrush(soft);
            p.drawPolygon(QPolygonF{P(-3.2, 3.6, u), P(-3.2, -5.8, u), P(1.8, -5.8, u), P(3.2, -4.4, u), P(3.2, 3.6, u)});
            for (int i = 0; i < 6; ++i) line(-2.4 + 0.8 * i, -5.2, -2.4 + 0.8 * i, -3.6);
            text(0, -0.6, QStringLiteral("SD"), Qt::AlignHCenter, 1.8);
            text(0, 1.8, QStringLiteral("64 MB"), Qt::AlignHCenter, 0.95);
        } else if (k == "eeprom24c32") {
            // The chip, with its eight pins.
            p.setBrush(soft);
            p.drawRect(QRectF(P(-2.6, -4.2, u), P(2.6, 0.6, u)));
            p.drawEllipse(P(-1.9, -3.5, u), 0.3 * u, 0.3 * u);
            for (int i = 0; i < 4; ++i) {
                line(-3.4, -3.6 + 1.2 * i, -2.6, -3.6 + 1.2 * i);
                line(2.6, -3.6 + 1.2 * i, 3.4, -3.6 + 1.2 * i);
            }
        } else {
            // The grille.
            p.setBrush(soft);
            p.drawRoundedRect(QRectF(P(-3.6, -6.1, u), P(3.6, -2.1, u)), 0.3 * u, 0.3 * u);
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 5; ++column) {
                    const double x = -2.8 + 1.4 * column, y = -5.3 + 1.2 * row;
                    p.drawRect(QRectF(P(x - 0.45, y - 0.35, u), P(x + 0.45, y + 0.35, u)));
                }
        }
        for (const auto& slider : symbolSliders(k)) {
            const double value = comp->parameter(slider.key).value_or(slider.min);
            const double at = slider.place(value);
            p.setPen(thin);
            line(slider.x0, slider.y, slider.x1, slider.y);
            p.setPen(outline);
            line(slider.x0, slider.y, at, slider.y);
            p.setBrush(outline.color());
            p.drawEllipse(P(at, slider.y, u), 0.5 * u, 0.5 * u);
            p.setBrush(Qt::NoBrush);
            text(0, k == "hcsr04" ? -1.7 : slider.y - 1.1, UiText::sensorValue(slider.key, value), Qt::AlignHCenter, k == "hcsr04" ? 0.9 : 0.95);
        }
        if (k == "ds3231") text(0, 3.4, QStringLiteral("DS3231"), Qt::AlignHCenter, 0.95);
        if (k == "eeprom24c32") text(0, 2.6, QStringLiteral("24C32"), Qt::AlignHCenter, 0.95);
        p.restore();
        return;
    }
    if (k == "battery") {
        line(0, -4, 0, -0.6);
        line(0, 0.6, 0, 4);
        line(-1.6, -0.6, 1.6, -0.6);
        line(-0.8, -0.1, 0.8, -0.1);
        line(-1.6, 0.35, 1.6, 0.35);
        line(-0.8, 0.8, 0.8, 0.8);
        line(0.9, -1.6, 1.5, -1.6);
        line(1.2, -1.9, 1.2, -1.3);
        return;
    }
    if (k == "funcgen") {
        p.drawRect(QRectF(P(-2.2, -2.2, u), P(2.2, 2.2, u)));
        line(0, -4, 0, -2.2);
        line(0, 2.2, 0, 4);
        p.drawPath(WavePreview::glyph(waveOf(comp, "sine"), QRectF(P(-1.6, -0.9, u), P(1.6, 0.9, u))));
        line(0.9, -3.4, 1.5, -3.4);
        line(1.2, -3.7, 1.2, -3.1);
        return;
    }
    if (k == "vcvs" || k == "vccs" || k == "cccs" || k == "ccvs") {
        // Diamond source on the output side, control pins on the left.
        QPainterPath dia(P(2, -2, u));
        dia.lineTo(P(3.2, 0, u));
        dia.lineTo(P(2, 2, u));
        dia.lineTo(P(0.8, 0, u));
        dia.closeSubpath();
        p.drawPath(dia);
        line(2, -4, 2, -2);
        line(2, 2, 2, 4);
        const bool voltageOut = k == "vcvs" || k == "ccvs";
        if (voltageOut) {
            text(2, -0.8, QStringLiteral("+"), Qt::AlignHCenter, 0.8);
            text(2, 0.8, QStringLiteral("−"), Qt::AlignHCenter, 0.8);
        } else {
            line(2, 1, 2, -0.8);
            arrow(2, 1, 2, -1.0);
        }
        line(-3, -2, -1, -2);
        line(-3, 2, -1, 2);
        if (k[0] == 'c') {
            line(-1, -2, -1, 2); // the controlling current flows through here
            arrow(-1, -1, -1, 0.6);
        } else {
            text(-1.6, -1.2, QStringLiteral("+"), Qt::AlignHCenter, 0.8);
            text(-1.6, 1.2, QStringLiteral("−"), Qt::AlignHCenter, 0.8);
        }
        return;
    }
    if (k == "switch" || k == "button") {
        const bool closed = comp && comp->parameter("state").value_or(0) == 1.0;
        line(-3, 0, -1.2, 0);
        line(1.2, 0, 3, 0);
        p.drawEllipse(P(-1, 0, u), 0.2 * u, 0.2 * u);
        p.drawEllipse(P(1, 0, u), 0.2 * u, 0.2 * u);
        if (k == "switch") {
            if (closed) line(-0.8, 0, 0.8, 0);
            else line(-0.85, -0.1, 0.9, -1.0);
        } else {
            const double y = closed ? -0.1 : -0.7;
            line(-1.1, y, 1.1, y);
            line(0, y, 0, y - 0.9);
            line(-0.5, y - 0.9, 0.5, y - 0.9);
        }
        return;
    }
    if (k == "npn" || k == "pnp") {
        p.drawEllipse(P(0.2, 0, u), 2.0 * u, 2.0 * u);
        line(-3, 0, -0.7, 0);
        line(-0.7, -1.2, -0.7, 1.2);
        line(-0.7, -0.5, 1, -1.5);
        line(1, -1.5, 1, -3);
        line(-0.7, 0.5, 1, 1.5);
        if (k == "npn") arrow(-0.7, 0.5, 1, 1.5);
        else arrow(1, 1.5, -0.5, 0.6); // PNP: arrow into the base
        line(1, 1.5, 1, 3);
        return;
    }
    if (k == "njf" || k == "pjf") {
        line(-3, 0, -0.6, 0);
        if (k == "njf") arrow(-3, 0, -0.6, 0);
        else arrow(-0.6, 0, -2.0, 0);
        line(-0.6, -1.4, -0.6, 1.4);
        line(-0.6, -1, 1, -1);
        line(1, -1, 1, -3);
        line(-0.6, 1, 1, 1);
        line(1, 1, 1, 3);
        return;
    }
    if (k == "nmos" || k == "pmos") {
        line(-3, 0, -1.2, 0);
        line(-1.2, -1.2, -1.2, 1.2);
        line(-0.6, -1.4, -0.6, -0.6);
        line(-0.6, -0.3, -0.6, 0.3);
        line(-0.6, 0.6, -0.6, 1.4);
        line(-0.6, -1, 1, -1);
        line(1, -1, 1, -3);
        line(-0.6, 1, 1, 1);
        line(1, 1, 1, 3);
        line(1, 0, 1, 1);
        line(1, 0, -0.5, 0);
        if (k == "nmos") arrow(1, 0, -0.5, 0);
        else arrow(-0.5, 0, 0.9, 0);
        return;
    }
    if (k == "voltmeter" || k == "ammeter") {
        line(-3, 0, -1.6, 0);
        line(1.6, 0, 3, 0);
        p.drawEllipse(P(0, 0, u), 1.6 * u, 1.6 * u);
        // Letters stay upright whatever the rotation or mirroring of the part.
        auto upright = [&](double x, double y, const QString& t, double size, bool bold) {
            const QTransform w = p.worldTransform();
            const double angle = std::atan2(w.m12(), w.m11()) * 180.0 / M_PI;
            const bool flipped = w.determinant() < 0;
            p.save();
            p.translate(P(x, y, u));
            if (flipped) p.scale(-1, 1);
            p.rotate(flipped ? angle : -angle);
            QFont f = p.font();
            f.setBold(bold);
            p.setFont(f);
            text(0, 0, t, Qt::AlignHCenter, size);
            p.restore();
        };
        upright(0, 0, k == "voltmeter" ? QStringLiteral("V") : QStringLiteral("A"), 1.4, true);
        upright(-2.4, -1.0, QStringLiteral("+"), 1.0, false);
        upright(2.4, -1.0, QStringLiteral("−"), 1.0, false);
        return;
    }
    if (k == "potentiometer") {
        QPainterPath path(P(-3, 0, u));
        path.lineTo(P(-2, 0, u));
        for (int i = 0; i < 6; ++i) path.lineTo(P(-2 + (i + 0.5) * 4.0 / 6, i % 2 ? 0.7 : -0.7, u));
        path.lineTo(P(2, 0, u));
        path.lineTo(P(3, 0, u));
        p.drawPath(path);
        // Wiper: arrow from pin W down to the track, at the current position.
        const double pos = comp ? comp->parameter("position").value_or(50.0) / 100.0 : 0.5;
        const double x = -2 + 4 * pos;
        line(0, -3, 0, -2);
        line(0, -2, x, -2);
        line(x, -2, x, -0.8);
        QPainterPath head;
        head.moveTo(P(x, -0.7, u));
        head.lineTo(P(x - 0.35, -1.3, u));
        head.lineTo(P(x + 0.35, -1.3, u));
        head.closeSubpath();
        p.save();
        p.setBrush(p.pen().color());
        p.drawPath(head);
        p.restore();
        return;
    }
    if (k == "resistor") {
        QPainterPath path(P(-3, 0, u));
        path.lineTo(P(-2, 0, u));
        const int peaks = 6;
        for (int i = 0; i < peaks; ++i) {
            const double x = -2 + (i + 0.5) * 4.0 / peaks;
            path.lineTo(P(x, i % 2 ? 0.7 : -0.7, u));
        }
        path.lineTo(P(2, 0, u));
        path.lineTo(P(3, 0, u));
        p.drawPath(path);
    } else if (k == "capacitor") {
        line(-3, 0, -0.35, 0);
        line(0.35, 0, 3, 0);
        line(-0.35, -1.3, -0.35, 1.3);
        line(0.35, -1.3, 0.35, 1.3);
    } else if (k == "inductor") {
        line(-3, 0, -2, 0);
        line(2, 0, 3, 0);
        for (int i = 0; i < 4; ++i)
            p.drawArc(QRectF(P(-2 + i, -0.5, u), P(-1 + i, 0.5, u)), 0, 180 * 16);
    } else if (k == "vterm") {
        // Power terminal: a stem and a bar, the voltage is written above it.
        line(0, 0, 0, -1.6);
        line(-1.2, -1.6, 1.2, -1.6);
    } else if (k == "vgen") {
        // Generator: a stem and a label, with the sign of the DC voltage or
        // the shape of the signal in the first cell.
        const QTransform t = p.worldTransform();
        const QPointF pin = t.map(QPointF(0, 0)), tip = t.map(QPointF(0, -1));
        const QPointF up(std::round(tip.x() - pin.x()), std::round(tip.y() - pin.y()));
        const QRectF label = supplyLabel(comp, up);
        line(0, 0, 0, -kSupplyStem);
        const QColor ink = p.pen().color(), paper = themed(0x10151f);
        const double pen = p.pen().widthF(), corner = 0.45 * u;
        p.save();
        p.setWorldTransform(QTransform::fromTranslate(pin.x(), pin.y()));
        const QRectF r(label.topLeft() * u, label.bottomRight() * u);
        QPainterPath outline;
        outline.addRoundedRect(r, corner, corner);
        p.fillPath(outline, blend(paper, ink, 0.18));
        // The cell of the sign, in the colour of the part.
        const QRectF cell(r.topLeft(), QSizeF(supplyCell(comp) * u, r.height()));
        p.save();
        p.setClipRect(cell, Qt::IntersectClip);
        p.fillPath(outline, ink);
        p.restore();
        p.setPen(QPen(ink, pen, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(outline);
        p.setPen(QPen(paper, pen, Qt::SolidLine, Qt::RoundCap));
        const QPointF c = cell.center();
        const double arm = 0.3 * u;
        const std::string wave = waveOf(comp, "dc");
        if (wave != "dc") {
            p.setPen(QPen(paper, pen * 0.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(WavePreview::glyph(wave, cell.adjusted(0.32 * u, 0.42 * u, -0.28 * u, -0.42 * u)));
        } else {
            p.drawLine(c - QPointF(arm, 0), c + QPointF(arm, 0));
        }
        if (wave == "dc" && supplyVolts(comp) >= 0) p.drawLine(c - QPointF(0, arm), c + QPointF(0, arm));
        p.setFont(supplyFont(u));
        p.setPen(themed(0xe6eaf2));
        writeText(p, QRectF(QPointF(cell.right(), r.top()), r.bottomRight()), Qt::AlignCenter, supplyText(comp));
        p.restore();
    } else if (k == "ground") {
        line(0, 0, 0, 0.8);
        line(-1.2, 0.8, 1.2, 0.8);
        line(-0.75, 1.3, 0.75, 1.3);
        line(-0.3, 1.8, 0.3, 1.8);
    } else if (k.size() > 1 && (k[0] == 'v' || k[0] == 'i')) {
        const double r = 2.5;
        p.drawEllipse(P(0, 0, u), r * u, r * u);
        line(0, -4, 0, -r);
        line(0, r, 0, 4);
        const std::string w = k.substr(1);
        if (k[0] == 'i') {
            // Arrow along the direction SPICE current flows inside the source.
            line(0, -1.5, 0, 1.5);
            QPainterPath head(P(0, 1.6, u));
            head.lineTo(P(-0.6, 0.6, u));
            head.lineTo(P(0.6, 0.6, u));
            head.closeSubpath();
            p.save();
            p.setBrush(p.pen().color());
            p.drawPath(head);
            p.restore();
        } else if (w == "dc") {
            line(-0.6, -1.2, 0.6, -1.2);
            line(0, -1.8, 0, -0.6);
            line(-0.6, 1.2, 0.6, 1.2);
        } else if (w == "ac") {
            QPainterPath s(P(-1.6, 0, u));
            for (int i = 1; i <= 32; ++i) {
                const double x = -1.6 + 3.2 * i / 32.0;
                s.lineTo(P(x, -0.9 * std::sin(M_PI * (x + 1.6) / 1.6), u));
            }
            p.drawPath(s);
        } else { // pulse
            QPainterPath s(P(-1.6, 0.9, u));
            s.lineTo(P(-0.6, 0.9, u));
            s.lineTo(P(-0.6, -0.9, u));
            s.lineTo(P(0.6, -0.9, u));
            s.lineTo(P(0.6, 0.9, u));
            s.lineTo(P(1.6, 0.9, u));
            p.drawPath(s);
        }
        if (k[0] == 'v') {
            // Polarity mark next to the "+" pin.
            line(0.9, -3.4, 1.5, -3.4);
            line(1.2, -3.7, 1.2, -3.1);
        }
    } else {
        p.drawRect(QRectF(P(-2, -1, u), P(2, 1, u)));
    }
}

void SymbolPainter::segmentNames(QPainter& p, const std::string& k, double u, QPointF centre, int rotation, const QString& reference,
                                 const QString& value) {
    const SymbolShape s = symbolShape(k);
    const bool turned = rotation % 2 != 0; // the body lies on its side
    // Upright: between the pin names and the digits. Turned: at the free ends
    // of one digit, or past the first and the last of four.
    const double y = !turned ? 5.05 : k == "seg7" ? 4.0 : 14.0;
    const double half = !turned ? s.bodyMax.x - 0.4 : 5.0;
    QFont f(QStringLiteral("monospace"));
    f.setPixelSize(std::max(1, int(0.75 * u)));
    p.setFont(f);
    p.setPen(onPaper(QColor(0xe6, 0xec, 0xf5)));
    const auto write = [&](double at, const QString& t) {
        const QRectF r(centre + QPointF(-half * u, (at - 0.6) * u), QSizeF(2 * half * u, 1.2 * u));
        p.drawText(r, Qt::AlignCenter, p.fontMetrics().elidedText(t, Qt::ElideRight, int(r.width())));
    };
    write(-y, reference);
    write(y, value);
}

QRectF SymbolPainter::supplyLabel(const Component* component, QPointF up) {
    constexpr double kRuler = 40; // measured large, so that every zoom gets the same box
    const double text = QFontMetricsF(supplyFont(kRuler)).horizontalAdvance(supplyText(component)) / kRuler;
    const QSizeF size(supplyCell(component) + text + 0.8, kSupplyHeight);
    const double away = kSupplyStem + (up.x() != 0 ? size.width() : size.height()) / 2;
    const QPointF centre = up * away;
    return QRectF(centre - QPointF(size.width() / 2, size.height() / 2), size);
}

} // namespace simc::ui

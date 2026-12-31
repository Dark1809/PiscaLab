// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "BoardExport.h"

#include "BoardText.h"

#include "simc/library/Library.h"
#include "simc/pcb/BoardShape.h"
#include "simc/pcb/CopperFill.h"
#include "simc/pcb/Gerber.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <functional>

namespace simc::ui {

using namespace pcb;

namespace {

QPolygonF polygon(const std::vector<Pt>& pts) {
    QPolygonF p;
    for (Pt q : pts) p << QPointF(q.x, q.y);
    return p;
}

void fail(QString* error, const QString& path, const QString& why) {
    if (error) *error = BoardExport::tr("Não foi possível gravar em %1: %2.").arg(path, why);
}

constexpr double kDotsPerUm = 1200 / 25400.0;

// QPdfWriter only tells about a bad path when it is too late.
bool writable(const QString& path, QString* error) {
    QFile probe(path);
    if (probe.open(QIODevice::WriteOnly)) return true;
    fail(error, path, probe.errorString());
    return false;
}

void preparePage(QPdfWriter& pdf, const QString& title) {
    pdf.setTitle(title);
    pdf.setResolution(1200);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageMargins(QMarginsF(10, 10, 10, 10), QPageLayout::Millimeter);
}

// 50 mm, with a mark at each 10.
void drawRuler(QPainter& p) {
    const double u = kDotsPerUm;
    p.fillRect(QRectF(0, 0, 50000 * u, 200 * u), Qt::black);
    for (int i = 0; i <= 5; ++i) p.fillRect(QRectF(i * 10000 * u - 50 * u, 0, 100 * u, 1500 * u), Qt::black);
}

} // namespace

bool BoardExport::fabricationZip(const Board& b, const QString& name, const QString& path, QString* error) {
    QTemporaryDir folder;
    // The name of the project may have signs that a factory refuses.
    QString plain;
    for (QChar c : name.normalized(QString::NormalizationForm_D))
        if (c.unicode() < 128 && (c.isLetterOrNumber() || c == '-' || c == '_')) plain += c;
        else if (c == ' ') plain += '_';
    if (plain.isEmpty()) plain = QStringLiteral("placa");
    for (const auto& [file, text] : fabricationFiles(b, plain.toStdString())) {
        QFile f(folder.filePath(QString::fromStdString(file)));
        const QByteArray data = QByteArray::fromStdString(text);
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) {
            fail(error, f.fileName(), f.errorString());
            return false;
        }
    }
    const QString temporary = path + QStringLiteral(".tmp");
    QFile::remove(temporary);
    std::string why;
    if (!library::LibraryManager::exportZip(folder.path().toStdString(), temporary.toStdString(), &why, false)) {
        fail(error, path, QString::fromStdString(why));
        return false;
    }
    QFile::remove(path);
    if (!QFile::rename(temporary, path)) {
        fail(error, path, QString::fromLatin1("rename"));
        return false;
    }
    return true;
}

bool BoardExport::homePdf(const Board& b, const QString& name, const QString& path, QString* error) {
    const bool wide = b.outline.width() > b.outline.height();
    if (std::max(b.outline.width(), b.outline.height()) > mm(wide ? 277 : 255) || std::min(b.outline.width(), b.outline.height()) > mm(wide ? 165 : 190)) {
        if (error) *error = tr("A placa é maior que uma folha A4, então não cabe no PDF em tamanho real. Diminua a placa ou exporte para a fábrica.");
        return false;
    }
    if (!writable(path, error)) return false;
    QPdfWriter pdf(path);
    preparePage(pdf, name);
    pdf.setPageOrientation(wide ? QPageLayout::Landscape : QPageLayout::Portrait);
    QPainter p(&pdf);
    p.setRenderHint(QPainter::Antialiasing);
    const double unit = kDotsPerUm;
    const auto copper = b.copper();
    const auto fill = computeFill(b, copper);

    // One page: the title, and the board below it at real size.
    bool first = true;
    auto page = [&](const QString& title, bool mirrored, const std::function<void()>& draw) {
        if (!first) pdf.newPage();
        first = false;
        p.save();
        QFont f = p.font();
        f.setPointSizeF(9);
        p.setFont(f);
        p.setPen(Qt::black);
        const int line = p.fontMetrics().height();
        const QRect text(0, 0, pdf.width(), 4 * line);
        p.drawText(text, Qt::TextWordWrap, name + QStringLiteral(" · ") + title + QLatin1Char('\n') +
                       tr("Imprima em tamanho real (100 %, sem ajustar à página). A régua deve medir 50 mm."));
        p.translate(0, 4.5 * line);
        drawRuler(p);
        p.translate(0, 4000 * unit);
        p.scale(unit, unit);
        if (mirrored) {
            p.translate(b.outline.width(), 0);
            p.scale(-1, 1);
        }
        p.translate(-b.outline.x0, -b.outline.y0);
        draw();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::black, 100));
        QPolygonF edge;
        for (Pt q : boardEdge(b)) edge << QPointF(q.x, q.y);
        if (!b.bare) p.drawPolygon(edge);
        p.restore();
    };
    auto drawCopper = [&](Side side) {
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        for (const auto& a : fill)
            if (a.side == side)
                for (const auto& island : a.islands) {
                    QPainterPath path;
                    path.setFillRule(Qt::OddEvenFill);
                    path.addPolygon(polygon(island.outer));
                    path.closeSubpath();
                    for (const auto& h : island.holes) {
                        path.addPolygon(polygon(h));
                        path.closeSubpath();
                    }
                    p.drawPath(path);
                }
        for (const auto& c : copper)
            if ((c.sides & maskOf(side)) && c.plated) p.drawPolygon(polygon(c.shape.polygon()));
        // A small white dot guides the drill to the middle.
        p.setBrush(Qt::white);
        for (const auto& c : copper)
            if (c.drill) {
                const double r = c.plated ? std::min(c.drill / 2.0, 300.0) : c.drill / 2.0;
                p.drawPolygon(polygon(Shape::line(c.at - c.slot, c.at + c.slot, Coord(2 * r)).polygon()));
            }
    };
    // The paper is turned over onto the copper: the bottom, seen through the
    // board, comes out right, and the top has to be printed mirrored.
    if (b.rules.hasCopper(Side::Bottom))
        page(tr("Cobre de baixo, para transferência térmica (não espelhe)"), false, [&] { drawCopper(Side::Bottom); });
    if (b.rules.hasCopper(Side::Top))
        page(tr("Cobre de cima, para transferência térmica (já está espelhado)"), true, [&] { drawCopper(Side::Top); });
    page(tr("Onde vai cada peça, visto de cima"), false, [&] {
        p.setBrush(QColor(225, 225, 225));
        p.setPen(Qt::NoPen);
        for (const auto& c : copper)
            if (c.kind == Copper::Kind::Pad) p.drawPolygon(polygon(c.shape.polygon()));
        p.setBrush(Qt::NoBrush);
        for (Side side : {Side::Bottom, Side::Top})
            for (const auto& l : silkLines(b, side)) {
                p.setPen(QPen(side == Side::Top ? Qt::black : Qt::gray, l.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawPolyline(polygon(l.points));
            }
        if (b.rules.layers == 1) {
            // Pieces of wire that cross over by the side without copper.
            p.setPen(QPen(Qt::black, 400, Qt::SolidLine, Qt::RoundCap));
            for (const auto& t : b.tracks)
                if (t.side != b.rules.copper) p.drawLine(QPointF(t.a.x, t.a.y), QPointF(t.b.x, t.b.y));
        }
        QFont f = p.font();
        f.setPixelSize(900);
        p.setFont(f);
        p.setPen(Qt::black);
        for (const auto& part : b.parts) {
            const Box c = part.toBoard(footprintOf(part).courtyard);
            p.drawText(QRectF(c.x0 - 5000, (c.y0 + c.y1) / 2.0 - 700, c.width() + 10000, 1400), Qt::AlignCenter, QString::fromStdString(part.value));
        }
    });
    if (!p.end()) {
        fail(error, path, QStringLiteral("PDF"));
        return false;
    }
    return true;
}

QString BoardExport::askTestSheet(QWidget* parent, const QString& name) {
    QString file = tr("%1 - folha de teste.pdf").arg(name);
    file.replace('/', '-');
    QString path = QFileDialog::getSaveFileName(parent, tr("Folha de teste em tamanho real"),
                                                QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(file), tr("PDF (*.pdf)"));
    if (!path.isEmpty() && !path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) path += QStringLiteral(".pdf");
    return path;
}

bool BoardExport::testSheet(const Footprint& f, const QString& name, const QString& path, QString* error) {
    const Box all = f.courtyard.united(f.body);
    if (all.width() > mm(185) || all.height() > mm(235)) {
        if (error) *error = tr("Esta peça é maior que uma folha A4.");
        return false;
    }
    if (!writable(path, error)) return false;
    QPdfWriter pdf(path);
    preparePage(pdf, name);
    QPainter p(&pdf);
    p.setRenderHint(QPainter::Antialiasing);
    QFont font = p.font();
    font.setPointSizeF(10);
    p.setFont(font);
    p.setPen(Qt::black);
    const int line = p.fontMetrics().height();
    p.drawText(QRect(0, 0, pdf.width(), 8 * line), Qt::TextWordWrap,
               tr("%1 em tamanho real, visto de cima").arg(name) + QStringLiteral("\n\n") +
                   tr("1. Imprima em 100 %, sem ajustar à página. A régua abaixo deve medir 50 mm.\n"
                      "2. Espete a peça no papel, ou apoie se for SMD: as pernas têm de cair no meio dos furos e dos pads.\n"
                      "3. Confira também o contorno do corpo e qual é o pino 1."));
    p.translate(0, 8.5 * line);
    drawRuler(p);
    p.translate(0, 6000 * kDotsPerUm);
    p.scale(kDotsPerUm, kDotsPerUm);
    p.translate(2000 - all.x0, -all.y0);
    p.setPen(QPen(Qt::gray, 80, Qt::DashLine));
    p.drawRect(QRectF(f.body.x0, f.body.y0, f.body.width(), f.body.height()));
    p.setPen(QPen(Qt::black, 120, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    for (const auto& l : f.silk) p.drawPolyline(polygon(l));
    for (const Pad& pad : f.pads) {
        p.setPen(QPen(Qt::black, 50));
        p.setBrush(QColor(205, 205, 205));
        p.drawPolygon(polygon(pad.shape().polygon()));
        if (pad.drill) {
            p.setBrush(Qt::white);
            p.drawPolygon(polygon(pad.hole().polygon()));
            const double r = pad.drill / 2.0;
            p.drawLine(QPointF(pad.pos.x - r, pad.pos.y), QPointF(pad.pos.x + r, pad.pos.y));
            p.drawLine(QPointF(pad.pos.x, pad.pos.y - r), QPointF(pad.pos.x, pad.pos.y + r));
        }
    }
    if (!p.end()) {
        fail(error, path, QStringLiteral("PDF"));
        return false;
    }
    return true;
}

bool BoardExport::partsList(const Board& b, const QString& path, QString* error) {
    Board named = b;
    // Words instead of the ids of the footprints.
    for (auto& p : named.parts)
        if (p.footprint != "HOLE-3.2") p.footprint = BoardWords::footprint(p.footprint).toStdString();
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        fail(error, path, f.errorString());
        return false;
    }
    f.write("\xEF\xBB\xBF"); // so that spreadsheets read the accents
    f.write(QByteArray::fromStdString(pcb::partsList(named, {tr("Peças").toStdString(), tr("Quantidade").toStdString(),
                                                             tr("Valor").toStdString(), tr("Encapsulamento").toStdString()})));
    if (!f.commit()) {
        fail(error, path, f.errorString());
        return false;
    }
    return true;
}

} // namespace simc::ui

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "SchematicPrint.h"

#include "SchematicView.h"
#include "SheetPainter.h"
#include "Theme.h"

#include <QBuffer>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>

#include <memory>

namespace simc::ui {

void SchematicPrint::paint(QPainter& p, const Schematic& s, const QRectF& target, DrawingSheet::Paper paper, bool colour) {
    const PrintColours colours(colour);
    const DrawingSheet& sheet = s.sheet();
    const double mm = target.width() / sheet.size().w;
    p.save();
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    p.fillRect(target, Qt::white);
    SheetPainter::paint(p, sheet, target.topLeft(), mm, paper);
    // What is out of the page stays out of the paper.
    p.setClipRect(target);
    const double step = mm * sheet.step;
    p.translate(target.topLeft() - QPointF(sheet.x, sheet.y) * step);
    SchematicView::print(p, s, step);
    p.restore();
}

QImage SchematicPrint::preview(const Schematic& s, QSize size, double pixelRatio, DrawingSheet::Paper paper, bool colour) {
    const DrawingSheet::Size page = s.sheet().size();
    const QSizeF fitted = QSizeF(page.w, page.h).scaled(QSizeF(size) * pixelRatio, Qt::KeepAspectRatio);
    QImage image(fitted.toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter p(&image);
    paint(p, s, image.rect(), paper, colour);
    p.end();
    image.setDevicePixelRatio(pixelRatio);
    return image;
}

double SchematicPrint::enlargement(const DrawingSheet& s, DrawingSheet::Paper paper) {
    return DrawingSheet::paperSize(paper, true).w / DrawingSheet::paperSize(s.paper, true).w;
}

bool SchematicPrint::pdf(const Schematic& s, std::optional<DrawingSheet::Paper> paper, bool colour, const QString& name, const QString& path, QString* error) {
    // Written whole or not at all: a file that was there is not lost halfway.
    QByteArray data;
    {
        static const QPageSize::PageSizeId kSizes[DrawingSheet::kPapers] = {QPageSize::A4, QPageSize::A3, QPageSize::A2, QPageSize::A1, QPageSize::A0};
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        QPdfWriter pdf(&buffer);
        pdf.setTitle(name);
        pdf.setCreator(QStringLiteral("PiscaLab"));
        pdf.setResolution(1200);
        std::unique_ptr<QPainter> p;
        for (const auto& page : s.pages()) {
            const Schematic one = s.only({page.slot});
            const DrawingSheet sheet = one.sheet();
            const auto size = paper.value_or(sheet.paper);
            pdf.setPageLayout(QPageLayout(QPageSize(kSizes[int(size)]), sheet.landscape ? QPageLayout::Landscape : QPageLayout::Portrait, QMarginsF()));
            if (p) pdf.newPage();
            else p = std::make_unique<QPainter>(&pdf);
            paint(*p, one, QRectF(0, 0, pdf.width(), pdf.height()), size, colour);
        }
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        if (error) *error = tr("Não foi possível gravar em %1: %2.").arg(path, file.errorString());
        return false;
    }
    return true;
}

} // namespace simc::ui

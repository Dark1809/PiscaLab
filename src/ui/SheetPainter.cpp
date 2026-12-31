// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "SheetPainter.h"

#include "Theme.h"

#include <QBuffer>
#include <QDate>
#include <QFontDatabase>
#include <QImageReader>
#include <QLocale>
#include <QPainter>

#include <algorithm>
#include <cmath>

namespace simc::ui {

namespace {

// Everything is drawn in tenths of a millimetre, so that texts keep their
// proportions at any zoom.
constexpr double kUnit = 10;

QRectF units(const DrawingSheet::Box& b) { return {b.x * kUnit, b.y * kUnit, b.w * kUnit, b.h * kUnit}; }

QFont textFont(double mm, bool bold) {
    QFont f = withoutLigatures(QFontDatabase::systemFont(QFontDatabase::GeneralFont));
    f.setPixelSize(std::max(1, int(std::lround(mm * kUnit))));
    f.setBold(bold);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

// One line, smaller when it does not fit and cut when it is still too long.
void line(QPainter& p, const QRectF& r, const QString& text, double mm, bool bold, int align) {
    if (text.isEmpty()) return;
    double size = mm;
    QFont f = textFont(size, bold);
    while (size > mm * 0.55 && QFontMetricsF(f).horizontalAdvance(text) > r.width()) f = textFont(size -= 0.1, bold);
    p.setFont(f);
    p.drawText(r, align | Qt::TextSingleLine, QFontMetricsF(f).elidedText(text, Qt::ElideRight, r.width()));
}

// The zones: numbers along the page and letters down it, to find a part
// ("R7 is in B3").
void zones(QPainter& p, const DrawingSheet& s, const QRectF& frame) {
    constexpr double kStrip = 5 * kUnit;
    const QRectF outer = frame.adjusted(-kStrip, -kStrip, kStrip, kStrip);
    p.setPen(QPen(themed(0x9aa4b5), 0.25 * kUnit));
    p.drawRect(outer);
    auto count = [](double mm) { return std::max(2, 2 * int(std::lround(mm / 100))); }; // even, about 50 mm each
    const int columns = count(s.size().w), rows = count(s.size().h);
    for (int i = 0; i < columns; ++i) {
        const double w = frame.width() / columns, x = frame.left() + i * w;
        for (double y : {outer.top(), frame.bottom()}) {
            if (i) p.drawLine(QPointF(x, y), QPointF(x, y + kStrip));
            line(p, {x, y, w, kStrip}, QString::number(i + 1), 2.5, false, Qt::AlignCenter);
        }
    }
    for (int i = 0; i < rows; ++i) {
        const double h = frame.height() / rows, y = frame.top() + i * h;
        for (double x : {outer.left(), frame.right()}) {
            if (i) p.drawLine(QPointF(x, y), QPointF(x + kStrip, y));
            line(p, {x, y, kStrip, h}, QString(QChar('A' + i)), 2.5, false, Qt::AlignCenter);
        }
    }
}

} // namespace

QString SheetPainter::dateText(const std::string& iso) {
    const QDate d = QDate::fromString(QString::fromStdString(iso), Qt::ISODate);
    if (!d.isValid()) return {};
    QString format = QLocale().dateFormat(QLocale::ShortFormat);
    if (!format.contains(QLatin1String("yyyy"))) format.replace(QLatin1String("yy"), QLatin1String("yyyy"));
    return QLocale().toString(d, format);
}

QImage SheetPainter::logo(const DrawingSheet& s) {
    if (!s.logo) return {};
    // The last one read: painting asks for it again and again.
    static std::shared_ptr<const std::string> bytes;
    static QImage image;
    if (bytes != s.logo) {
        bytes = s.logo;
        image = QImage::fromData(QByteArray::fromStdString(*s.logo));
    }
    return image;
}

std::shared_ptr<const std::string> SheetPainter::readLogo(const QString& path, QString* error) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull()) {
        if (error) *error = tr("Não consegui ler a imagem %1. Use um arquivo PNG ou JPG.").arg(path);
        return nullptr;
    }
    // Enough for the paper, without a heavy circuit file.
    constexpr int kLargest = 1000;
    if (std::max(image.width(), image.height()) > kLargest)
        image = image.scaled(kLargest, kLargest, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return std::make_shared<const std::string>(png.toStdString());
}

void SheetPainter::paint(QPainter& p, const DrawingSheet& s, QPointF corner, double mm) { paint(p, s, corner, mm, s.paper); }

void SheetPainter::paint(QPainter& p, const DrawingSheet& s, QPointF corner, double mm, DrawingSheet::Paper paper) {
    p.save();
    p.translate(corner);
    p.scale(mm / kUnit, mm / kUnit);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.setBrush(Qt::NoBrush);

    const QRectF frame = units(s.frame()), block = units(s.titleBlock());
    zones(p, s, frame);

    const QColor strong = themed(0xcfd6e4), text = themed(0xe6eaf2), caption = themed(0x9aa4b5);
    const QPen thick(strong, 0.7 * kUnit, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin), thin(strong, 0.25 * kUnit);

    // Left: the logo and the company. Right: the title over two rows of data.
    const double left = 50 * kUnit, row = 11 * kUnit, pad = 1.5 * kUnit;
    const QRectF brand(block.left(), block.top(), left, block.height());
    const QRectF data(brand.right(), block.top(), block.width() - left, block.height());
    const QRectF title(data.left(), data.top(), data.width(), data.height() - 2 * row);

    p.fillRect(block, themed(0x10151f));
    const QString company = QString::fromStdString(s.company);
    if (const QImage image = logo(s); !image.isNull()) {
        // The colours of a logo are made for white paper.
        if (!Theme::isLight()) p.fillRect(brand, Qt::white);
        const double name = company.isEmpty() ? 0 : 7 * kUnit;
        const QRectF room = brand.adjusted(3 * kUnit, 3 * kUnit, -3 * kUnit, -3 * kUnit - (name > 0 ? name - 1 * kUnit : 0));
        const QSizeF size = QSizeF(image.size()).scaled(room.size(), Qt::KeepAspectRatio);
        // In black and white the logo turns grey, on the white of the paper.
        const auto grey = [](const QImage& from) {
            QImage flat(from.size(), QImage::Format_RGB32);
            flat.fill(Qt::white);
            QPainter(&flat).drawImage(0, 0, from);
            return flat.convertToFormat(QImage::Format_Grayscale8);
        };
        p.drawImage(QRectF(room.center() - QPointF(size.width(), size.height()) / 2, size), PrintColours::blackOnly() ? grey(image) : image);
        p.setPen(Qt::black);
        line(p, QRectF(brand.left() + pad, brand.bottom() - name - 0.5 * kUnit, brand.width() - 2 * pad, name), company, 3.2, true, Qt::AlignCenter);
    } else if (!company.isEmpty()) {
        p.setPen(text);
        line(p, brand.adjusted(2 * pad, 0, -2 * pad, 0), company, 5, true, Qt::AlignCenter);
    }

    auto cell = [&](const QRectF& r, const QString& name, const QString& value, double size, bool bold) {
        p.setPen(caption);
        line(p, r.adjusted(pad, 0.8 * kUnit, -pad, 0), name, 2.0, false, Qt::AlignLeft | Qt::AlignTop);
        p.setPen(text);
        line(p, r.adjusted(pad, 3.2 * kUnit, -pad, -0.6 * kUnit), value, size, bold, Qt::AlignLeft | Qt::AlignVCenter);
    };
    cell(title, tr("Título"), QString::fromStdString(s.title), 6.5, true);
    const double widths[] = {0.44, 0.30, 0.26};
    const std::pair<QString, QString> cells[2][3] = {
        {{tr("Desenhado por"), QString::fromStdString(s.author)},
         {tr("Data"), dateText(s.date)},
         {tr("Papel"), QString::fromLatin1(DrawingSheet::paperName(paper))}},
        {{tr("Número do documento"), QString::fromStdString(s.number)},
         {tr("Revisão"), QString::fromStdString(s.revision)},
         {tr("Folha"), QStringLiteral("%1/%2").arg(std::max(1, s.place)).arg(std::max(1, s.total))}},
    };
    double y = title.bottom();
    for (const auto& r : cells) {
        double x = data.left();
        for (int c = 0; c < 3; ++c) {
            const QRectF box(x, y, data.width() * widths[c], row);
            cell(box, r[c].first, r[c].second, 3.6, false);
            p.setPen(thin);
            if (c) p.drawLine(box.topLeft(), box.bottomLeft());
            x += box.width();
        }
        p.setPen(thin);
        p.drawLine(QPointF(data.left(), y), QPointF(data.right(), y));
        y += row;
    }
    p.drawLine(data.topLeft(), data.bottomLeft());
    p.setPen(thick);
    p.drawLine(block.topLeft(), block.topRight());
    p.drawLine(block.topLeft(), block.bottomLeft());
    p.drawRect(frame);
    p.restore();
}

} // namespace simc::ui

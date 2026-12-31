// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#pragma once

#include "simc/core/Sheet.h"

#include <QCoreApplication>
#include <QImage>
#include <QPointF>

class QPainter;

namespace simc::ui {

// Draws the frame of a sheet, with its zones, and the title block. The same
// drawing serves the screen and the paper.
class SheetPainter {
    Q_DECLARE_TR_FUNCTIONS(SheetPainter)
public:
    // `corner` is the top left corner of the page and `mm` the length of a
    // millimetre, both in the coordinates of `p`. `paper` is the one written
    // in the title block, when the page comes out on another.
    static void paint(QPainter& p, const DrawingSheet& s, QPointF corner, double mm);
    static void paint(QPainter& p, const DrawingSheet& s, QPointF corner, double mm, DrawingSheet::Paper paper);
    static QString dateText(const std::string& iso); // as written in the language in use
    static QImage logo(const DrawingSheet& s);
    // The bytes to keep in the sheet for an image file; null if it is not one.
    static std::shared_ptr<const std::string> readLogo(const QString& path, QString* error);
};

} // namespace simc::ui

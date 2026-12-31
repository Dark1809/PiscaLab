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

#include "simc/core/Schematic.h"

#include <QCoreApplication>
#include <QImage>
#include <QRectF>

#include <optional>

class QPainter;

namespace simc::ui {

// A schematic with its sheet, on paper. Every size of the A series has the
// same shape, so a sheet can also come out on another one, enlarged or
// reduced as a whole.
class SchematicPrint {
    Q_DECLARE_TR_FUNCTIONS(SchematicPrint)
public:
    // The whole page inside `target`; without `colour`, in black and white.
    static void paint(QPainter& p, const Schematic& s, const QRectF& target, DrawingSheet::Paper paper, bool colour);
    static QImage preview(const Schematic& s, QSize size, double pixelRatio, DrawingSheet::Paper paper, bool colour);
    // How much larger the sheet comes out on this paper (1 = its own).
    static double enlargement(const DrawingSheet& s, DrawingSheet::Paper paper);
    // Every sheet of `s`, one per page, on this paper or each one on its own.
    static bool pdf(const Schematic& s, std::optional<DrawingSheet::Paper> paper, bool colour, const QString& name, const QString& path, QString* error);
};

} // namespace simc::ui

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

#include "simc/core/Note.h"

#include <QColor>
#include <QRectF>
#include <QString>

class QPainter;
class QFont;

namespace simc::ui {

// Draws the rectangles and texts of a schematic, on screen and on paper.
class NotePainter {
public:
    // The space it takes, in grid units. `font` is the one of the canvas.
    static QRectF box(const Note& n, const QFont& font);
    // The space of the title inside a box; empty without one.
    static QRectF title(const Note& n, const QFont& font);
    static QColor color(Note::Color c);
    // `origin` is where the origin of the grid is and `step` the length of a
    // grid step, in the coordinates of `p`.
    static void paint(QPainter& p, const Note& n, QPointF origin, double step, const QColor& color, const QFont& font);
};

} // namespace simc::ui

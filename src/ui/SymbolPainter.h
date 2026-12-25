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

#include <QPainter>
#include <QRectF>

#include <string>

namespace simc {
struct DisplayFrame;
class Component;
}

namespace simc::ui {

// Where the moving parts of the joystick symbol are, in grid units from the
// centre of the part: the drawing and the mouse use the same numbers.
struct JoystickShape {
    static constexpr double stickX = 1.6, stickY = -1.2; // centre of the stick
    static constexpr double travel = 2.2;                // from the centre to each end
    static constexpr double area = 3.0;                  // half side of the stick area
    static constexpr double buttonX = 1.6, buttonY = 3.5;
    static constexpr double buttonW = 1.7, buttonH = 0.8; // half sizes
};

// Draws schematic symbols. Coordinates are local grid units scaled by
// `unit` pixels; the caller has already applied position, rotation and
// mirroring to the painter. Symbols are original drawings in the usual
// IEC/ANSI style.
struct SymbolPainter {
    // Label of the DC generator, in grid units from its pin. It stays upright
    // when the part is turned; `up` is where the stem points (one unit long).
    static QRectF supplyLabel(const Component* component, QPointF up);
    // `component` (optional) supplies pin names and state (switch level);
    // `lit` lights a logic LED; `light` is the colour an RGB LED shows;
    // `frame` is what a display shows (off without it).
    static void draw(QPainter& p, const std::string& kindId, double unit,
                     const Component* component = nullptr, bool lit = false,
                     const QColor& light = QColor(), const DisplayFrame* frame = nullptr);
};

} // namespace simc::ui

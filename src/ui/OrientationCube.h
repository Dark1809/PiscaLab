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

#include "Render3D.h"

#include <QCoreApplication>
#include <QPainter>

namespace simc::ui {

// A cube in the corner of the 3D view that turns with the board, as in
// technical drawing programs: its faces, edges and corners are the views.
class OrientationCube {
    Q_DECLARE_TR_FUNCTIONS(simc::ui::OrientationCube)
public:
    struct Spot {
        enum class Kind { None, View, Home, Left, Right, Up, Down, SpinLeft, SpinRight } kind = Kind::None;
        int x = 0, y = 0, z = 0; // View: towards which face, edge or corner
        explicit operator bool() const { return kind != Kind::None; }
        bool operator==(const Spot& o) const { return kind == o.kind && x == o.x && y == o.y && z == o.z; }
    };
    struct View {
        double yaw, pitch;
    };
    static constexpr View kHome{-28, 42};

    // `area`: the size of the whole 3D view; the cube is at its top right.
    static Spot spotAt(QSize area, const Camera3D& c, QPointF at);
    static void paint(QPainter& p, QSize area, const Camera3D& c, Spot hot);
    // Where the camera goes with a click there.
    static View viewOf(Spot spot, const Camera3D& c);
    static QString describe(Spot spot);
};

} // namespace simc::ui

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

#include "simc/pcb/Model3D.h"

#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QThreadPool>

#include <optional>
#include <vector>

namespace simc::ui {

// Flat picture in the scene: a face of the board, with its drawing. Clear
// pixels are holes.
struct Picture3D {
    QRectF area; // mm, as on the board
    float z = 0;
    bool up = true; // seen from above or from below
    std::vector<QImage> levels; // each half the size of the one before
    static Picture3D make(const QImage& image, QRectF area, float z, bool up);
};

struct Scene3D {
    pcb::Mesh mesh;
    std::vector<Picture3D> pictures;
    pcb::Vec3 middle;
    float radius = 1; // everything fits in this ball
};

// Where it is seen from. Angles in degrees: pitch 90 = from above, -90 =
// from below; yaw turns the board.
struct Camera3D {
    double yaw = -28, pitch = 42;
    double zoom = 1;     // fit() gives the one that shows everything
    pcb::Vec3 pan;       // from the middle of the scene
};

// Draws a scene with the processor alone, so that it looks the same on every
// computer, with or without a video card.
class Renderer3D {
public:
    // `fine`: smooth edges, four times the work.
    QImage render(const Scene3D& scene, const Camera3D& camera, QSize size, QColor above, QColor below, bool fine);

    // Directions on the screen, in the axes of the board.
    struct Axes {
        pcb::Vec3 right, up, back; // back: towards who looks
    };
    static Axes axes(const Camera3D& c);
    // Pixels per mm at the middle of the picture.
    static double scale(const Scene3D& scene, const Camera3D& c, QSize size);
    // Zoom that shows the whole scene from there, as large as possible.
    static double fit(const Scene3D& scene, Camera3D camera, QSize size);
    // Part drawn at this point; 0 = the board, nothing = the background.
    static std::optional<int> partAt(const Scene3D& scene, const Camera3D& c, QSize size, QPointF at);

private:
    QThreadPool pool_;
    std::vector<float> depth_;
};

} // namespace simc::ui

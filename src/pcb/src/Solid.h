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

#include <utility>
#include <vector>

namespace simc::pcb {

// Builds solids out of a few simple shapes. The colour and the surface set
// last apply to what comes next.
class Solid {
public:
    Mesh mesh;
    std::uint32_t rgb = 0x808080;
    std::uint8_t alpha = 255;
    Surface surface = Surface::Dull;

    Solid& paint(std::uint32_t colour, Surface s = Surface::Dull, int opacity = 255) {
        rgb = colour, surface = s, alpha = std::uint8_t(opacity);
        return *this;
    }

    // Flat faces; `out` says which way they look.
    void face(const std::vector<Vec3>& convex, Vec3 out);
    // Upright box; the top is smaller by `inset` on every side.
    void block(double x0, double y0, double z0, double x1, double y1, double z1, double inset = 0);
    // Column on a convex outline.
    void prism(const std::vector<std::pair<double, double>>& outline, double z0, double z1);
    // Box with a round hole along its y axis.
    void drilledPlate(double x0, double y0, double z0, double x1, double y1, double z1, double hx, double hz, double radius);

    struct Ring {
        double r, h;
    };
    // Turned shape around an axis: rings (radius, distance along the axis)
    // from one end to the other. `from` and `to`: part of the turn, 0..1.
    void lathe(Vec3 origin, Vec3 axis, const std::vector<Ring>& rings, int steps = 20, double from = 0, double to = 1);
    void cylinder(Vec3 a, Vec3 b, double radius, int steps = 16);
    // Round wire along the points.
    void wire(const std::vector<Vec3>& points, double radius, int steps = 8);
    // Flat leg: `path` is (distance along `dir`, height), `width` goes across.
    void strip(Vec3 origin, Vec3 dir, const std::vector<std::pair<double, double>>& path, double width, double thick);
    // Text on a flat face: `right` and `down` as it is read. Shrinks to fit.
    void text(const std::string& s, Vec3 middle, Vec3 right, Vec3 down, double height, double room);
    // Thin mark on a flat face, a to b.
    void stroke(Vec3 a, Vec3 b, Vec3 out, double width);
};

} // namespace simc::pcb

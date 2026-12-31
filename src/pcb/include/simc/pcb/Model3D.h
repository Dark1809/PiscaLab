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

#include "simc/pcb/Board.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace simc::pcb {

// The board as solids, for the 3D view. Millimetres; x and y as on the board
// (y downwards) and z up, from 0 at the bottom of the board.
constexpr double kBoardThickness = 1.6;

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float k) const { return {x * k, y * k, z * k}; }
    float dot(Vec3 o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(Vec3 o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
    float length() const;
    Vec3 unit() const;
};

enum class Surface : std::uint8_t { Dull, Plastic, Metal };

// Seen only from the side its normals point to.
struct Triangle3 {
    Vec3 p[3];
    Vec3 n[3];
    std::uint32_t rgb = 0;
    std::uint8_t alpha = 255; // the lens of an LED lets light through
    Surface surface = Surface::Dull;
    int part = 0; // BoardPart::id, 0 = the board itself
};
using Mesh = std::vector<Triangle3>;

// What the drawing knows about a part and shows on its body.
struct PartLook {
    std::optional<double> value; // ohms or farads: colour bands, codes
    int colour = 0;              // LED: red, green, blue, yellow, white
    std::string mark;            // printed on chips and transistors
};

// One part standing on the surface z = 0, in the axes of its footprint. Known
// packages have their real shape; the ones drawn by the user become a box on
// the outline of the body, as footprints do not say how tall a part is.
Mesh partModel(const BoardPart& p, const PartLook& look = {});

struct ModelOptions {
    bool parts = true; // with their solder
    std::function<PartLook(const BoardPart&)> look;
};
// Everything but the two faces of the board: its edge, the holes, the parts
// and the wires of a one-sided board.
Mesh boardModel(const Board& b, const ModelOptions& options = {});

// Top of the tallest part above the board and of the deepest thing below it.
struct ModelHeights {
    double above = 0, below = 0;
};
ModelHeights modelHeights(const Mesh& m);

// Rings of a resistor, from the end where reading starts: two digits (three
// if the value needs them), zeros and tolerance. Empty when there is no such
// resistor.
std::vector<std::uint32_t> resistorBands(double ohms);
// Codes printed on small parts: 10 kΩ = "103", 4.7 Ω = "4R7"; 100 nF = "104".
std::string resistorCode(double ohms);
std::string capacitorCode(double farads);

} // namespace simc::pcb

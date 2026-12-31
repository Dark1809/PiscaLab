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

#include <string>

namespace simc {

// A rectangle or a text that explains the drawing ("Alimentação" around the
// supply). It is only ink: no pin, no net, nothing for the simulation.
struct Note {
    enum class Kind { Box, Text };
    enum class Color { Ink, Grey, Blue, Green, Yellow, Orange, Red, Purple };
    static constexpr int kColors = 8;
    enum class Line { Solid, Dashed, Dotted };
    static constexpr int kLines = 3;
    static constexpr int kMinSize = 6, kMaxSize = 200;

    int id = 0;
    Kind kind = Kind::Box;
    int x = 0, y = 0;          // top left corner, in grid units
    int width = 0, height = 0; // of a box; a text takes the room it needs
    std::string text;          // the title of a box, or the text itself
    Color color = Color::Blue;
    int size = 14; // of the letters; 12 is one step of the grid
    bool bold = false;
    int rotation = 0; // of a text, clockwise quarter turns
    Line line = Line::Dashed;
    int thickness = 1; // 1 to 4
    bool filled = false;

    bool operator==(const Note& o) const {
        return id == o.id && kind == o.kind && x == o.x && y == o.y && width == o.width && height == o.height && text == o.text &&
               color == o.color && size == o.size && bold == o.bold && rotation == o.rotation && line == o.line &&
               thickness == o.thickness && filled == o.filled;
    }
};

} // namespace simc

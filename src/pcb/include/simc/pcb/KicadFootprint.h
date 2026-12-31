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

#include "simc/pcb/Footprint.h"

#include <optional>
#include <string>
#include <vector>

namespace simc::pcb {

// What a KiCad footprint has and the board editor does not.
enum class FootprintNote {
    PadShape,  // free form pad: became a rectangle of the same size
    PadAngle,  // pad turned by an odd angle: became the box around it
    BottomPad, // copper only on the bottom: left out
};

struct KicadFootprint {
    Footprint footprint; // without an id: registerFootprint() gives one
    std::vector<FootprintNote> notes;
};

// Reads a .kicad_mod file (KiCad 4 or later; an open text format). Nothing
// when it is not one, or has no pads.
std::optional<KicadFootprint> readKicadFootprint(const std::string& text);

// The same format, which is how the footprints of the user are kept: KiCad
// opens them too.
std::string writeKicadFootprint(const Footprint& f);

// Between the id used on the boards and what files hold: the name of a
// footprint of the app, or the whole drawing of one of the user. Empty when
// the text is not a footprint.
std::string footprintText(const std::string& id);
std::string footprintId(const std::string& text);

} // namespace simc::pcb

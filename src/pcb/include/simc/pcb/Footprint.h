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

#include "simc/pcb/Geometry.h"

#include <optional>
#include <string>
#include <vector>

namespace simc::pcb {

// One piece of copper of a footprint, where a leg is soldered.
struct Pad {
    enum class Form { Rect, Oval }; // Oval with the same width and height is round
    std::string number;             // "1", "2"... several pads may share one
    Pt pos;
    Coord w = 0, h = 0;
    Form form = Form::Oval;
    Coord drill = 0;    // 0: surface mount, copper only on the side of the part
    bool plated = true; // false: a plain hole (screw), without copper
    Pt slot;            // long holes (USB, power jacks): from pos - slot to pos + slot
    Shape shape() const { return form == Form::Rect ? Shape::rect(pos, w, h) : Shape::oval(pos, w, h); }
    Shape hole() const { return Shape::line(pos - slot, pos + slot, drill); }
};

// Drawing of a part on the board, seen from the top. The origin is the
// middle of the pads, so parts turn in place and stay on the grid.
struct Footprint {
    std::string id;
    std::string name;        // only of the ones made or imported by the user
    std::string description; // where it came from, as its author wrote
    std::vector<Pad> pads;
    std::vector<std::vector<Pt>> silk; // lines printed on the board
    Box body;                          // the part itself
    Box courtyard;                     // room it needs, pads included
    Pt opening;                        // where the plug or the wire comes in: {0, 1} = from below; {0, 0} = from above
    Box antenna;                       // no copper here (radio modules); empty when equal corners
    bool hasAntenna() const { return antenna.width() > 0; }
    bool surfaceMount() const { return !pads.empty() && pads.front().drill == 0; }
    std::vector<std::string> padNumbers() const; // in order, without repeats
};

// Every footprint is computed from its name and a few published dimensions
// (package outlines and lead pitch), so there are no footprint files to
// license. Some names are fixed (fixedFootprints()) and others carry a number
// of pins: DIP-8 (DIP-24W is the wide one, DIP-8S has a socket), SOIC-8
// (SOIC-20W), HEADER-4, HEADERA-4 (pins sideways), SOCKET-4, HEADER2-10 and
// SOCKET2-10 (two rows), TERMINAL-2, TERMINAL35-2 (3.5 mm), JST-XH-2, JST-PH-2
// and MODULE-38-25.4 (two rows of 19, 25.4 mm apart). docs/pcb.md lists all.
// An id may also be one that was registered with registerFootprint().
std::optional<Footprint> makeFootprint(const std::string& id);

// Moves the origin to the middle of the pads.
void centerFootprint(Footprint& f);

// Footprints made or imported by the user. The id ("@" and a code) comes from
// the contents: the same id is always the same drawing, so boards, the undo
// history and other threads can hold on to it.
std::string registerFootprint(Footprint f);
inline bool isOwnFootprint(const std::string& id) { return !id.empty() && id[0] == '@'; }

// Ids without a number of pins, for lists.
const std::vector<std::string>& fixedFootprints();

} // namespace simc::pcb

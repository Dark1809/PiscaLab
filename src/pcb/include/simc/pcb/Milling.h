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

#include <string>
#include <vector>

namespace simc::pcb {

// Making the board on a milling machine (CNC): the tool goes around the
// copper of each net and leaves it alone in the middle of the sheet, then
// the holes are drilled, then the board is cut out. Millimetres here.
struct MillSettings {
    // Tool that isolates. The V one cuts wider the deeper it goes.
    bool vBit = true;
    double tip = 0.1;      // V: width of its point
    double angle = 30;     // V: whole angle, in degrees
    double flat = 0.2;     // straight: its diameter
    double depth = 0.1;    // into the copper
    int passes = 2;        // each one makes the gap wider
    double isolateFeed = 200, plungeFeed = 60; // mm/min

    std::vector<double> bits; // drills the user has; empty: any, by 0.1 mm
    double drillFeed = 60;

    double cutter = 2.0;   // straight tool that cuts the board out
    double cutFeed = 150;
    double stepDown = 0.4; // deeper by this much on each turn
    int tabs = 4;          // bridges that hold the board to the sheet
    double tabWidth = 3, tabHeight = 0.6;

    double thickness = 1.6;
    double through = 0.2;  // past the other side
    double travel = 2;     // height to go from one place to another
    int spindle = 10000;   // rpm

    double isolationWidth() const; // what the tool takes at that depth
};

// One straight move of the tool. x to the right and y up, from the corner
// at the bottom left of the board as it lies on the machine; z = 0 on top of
// the copper.
struct MillMove {
    double x = 0, y = 0, z = 0;
    double feed = 0; // mm/min; 0 = as fast as the machine goes, in the air
};

// Everything that is done with one tool, without stopping: one file.
struct MillJob {
    enum class Kind { Align, Isolate, Drill, Cut } kind = Kind::Isolate;
    Side side = Side::Bottom; // the side turned up on the machine
    double tool = 0;          // width it takes
    int holes = 0;
    std::vector<MillMove> moves;
    double minutes() const;
};

// Copper of two nets with less room between them than the tool takes: the
// sheet stays whole there, and the nets joined.
struct MillIssue {
    std::string a, b; // nets; "" = a pad connected to nothing
    Side side = Side::Bottom;
    Pt at;
};

struct MillPlan {
    std::vector<MillJob> jobs; // in the order they are done
    std::vector<MillIssue> tight;
    // Holes that will be more than 0.2 mm off, for want of the right drill.
    struct Bit { double hole = 0, used = 0; };
    std::vector<Bit> wrongBits;
    // Notches of the outline that the cutter is too wide for.
    std::vector<Pt> closed;
};

// A board of one side is milled from the side of its copper. One of two sides starts with
// two holes outside it for pins; the bottom comes first, then the sheet is
// turned over (left to right) on the same pins.
MillPlan planMilling(const Board& b, const MillSettings& s);

// Where a point of the board is on the machine, and back.
struct MachinePoint { double x = 0, y = 0; };
MachinePoint toMachine(const Board& b, Side up, Pt p);
Pt fromMachine(const Board& b, Side up, double x, double y);

// How a kind of machine wants its files. A new one is a new entry in
// millControllers().
struct MillController {
    std::string id, name, extension;
    std::string (*comment)(const std::string&);
    std::string (*begin)(const MillSettings&); // units, spindle on, tool up
    std::string (*end)(const MillSettings&);   // tool up, spindle off
};
const std::vector<MillController>& millControllers();

// The text of a job. `notes`: lines for the person who opens the file.
std::string millFile(const MillController& c, const MillJob& job, const MillSettings& s, const std::vector<std::string>& notes);

} // namespace simc::pcb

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

#include <memory>
#include <string>

namespace simc {

// The page a schematic is drawn on, with a frame and a title block, ready to
// be printed. The page stays put on the grid and the drawing goes over it;
// it changes nothing in the circuit. Sizes on paper are in millimetres.
struct DrawingSheet {
    enum class Paper { A4, A3, A2, A1, A0 };
    static constexpr int kPapers = 5;
    struct Size {
        double w = 0, h = 0;
    };
    struct Box { // from the top left corner of the page
        double x = 0, y = 0, w = 0, h = 0;
        double right() const { return x + w; }
        double bottom() const { return y + h; }
    };
    static const char* paperName(Paper p); // "A4"
    static bool readPaper(const std::string& name, Paper& out);
    static Size paperSize(Paper p, bool landscape);

    bool shown = false;
    Paper paper = Paper::A4;
    bool landscape = true;
    double step = 2.0; // paper between two points of the grid
    int x = 0, y = 0;  // top left corner of the page, in grid units

    std::string title, company, author, number, revision;
    std::string date;                        // yyyy-mm-dd, empty for none
    std::shared_ptr<const std::string> logo; // a PNG file; null without one

    // "2/3" in the title block. Filled by the Schematic, never saved.
    int place = 0, total = 0;

    bool operator==(const DrawingSheet& o) const {
        return shown == o.shown && paper == o.paper && landscape == o.landscape && step == o.step && x == o.x && y == o.y &&
               title == o.title && company == o.company && author == o.author && number == o.number && revision == o.revision &&
               date == o.date && logo == o.logo;
    }

    Size size() const { return paperSize(paper, landscape); }
    Box frame() const;      // where the drawing goes
    Box titleBlock() const; // in the bottom right corner of the frame

    // Whether a drawing of this size (grid units) fits without touching the
    // title block.
    bool fits(double w, double h) const;
    // The smallest paper where it fits; the largest one when none does.
    Paper smallestPaper(double w, double h) const;
    // Moves the page so that a drawing, a box in grid units, is centred.
    void centreOn(double left, double top, double w, double h);
};

} // namespace simc

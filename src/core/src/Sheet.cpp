// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Sheet.h"

#include <algorithm>
#include <cmath>

namespace simc {

namespace {
struct PaperInfo {
    const char* name;
    double w, h; // upright (ISO 216)
};
constexpr PaperInfo kPaper[DrawingSheet::kPapers] = {{"A4", 210, 297}, {"A3", 297, 420}, {"A2", 420, 594}, {"A1", 594, 841}, {"A0", 841, 1189}};

// As in ISO 5457: more room on the left, for the binder.
constexpr double kLeft = 20, kMargin = 10;
constexpr double kBlockWidth = 180, kBlockHeight = 40;
} // namespace

const char* DrawingSheet::paperName(Paper p) { return kPaper[int(p)].name; }

bool DrawingSheet::readPaper(const std::string& name, Paper& out) {
    for (int i = 0; i < kPapers; ++i)
        if (name == kPaper[i].name) {
            out = Paper(i);
            return true;
        }
    return false;
}

DrawingSheet::Size DrawingSheet::paperSize(Paper p, bool landscape) {
    const PaperInfo& i = kPaper[int(p)];
    return landscape ? Size{i.h, i.w} : Size{i.w, i.h};
}

DrawingSheet::Box DrawingSheet::frame() const {
    const Size s = size();
    return {kLeft, kMargin, s.w - kLeft - kMargin, s.h - 2 * kMargin};
}

DrawingSheet::Box DrawingSheet::titleBlock() const {
    const Box f = frame();
    const double w = std::min(kBlockWidth, f.w);
    return {f.right() - w, f.bottom() - kBlockHeight, w, kBlockHeight};
}

bool DrawingSheet::fits(double w, double h) const {
    const Box f = frame(), t = titleBlock();
    w *= step;
    h *= step;
    return w <= f.w && h <= f.h - t.h;
}

DrawingSheet::Paper DrawingSheet::smallestPaper(double w, double h) const {
    DrawingSheet s = *this;
    for (int i = 0; i < kPapers; ++i) {
        s.paper = Paper(i);
        if (s.fits(w, h)) break;
    }
    return s.paper;
}

void DrawingSheet::centreOn(double left, double top, double w, double h) {
    const Box f = frame();
    // Above the title block, unless the drawing needs the whole frame.
    const double room = h * step <= f.h - titleBlock().h ? f.h - titleBlock().h : f.h;
    x = int(std::lround(left + w / 2 - (f.x + f.w / 2) / step));
    y = int(std::lround(top + h / 2 - (f.y + room / 2) / step));
}

} // namespace simc

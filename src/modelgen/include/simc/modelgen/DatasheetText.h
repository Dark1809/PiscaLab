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

#include <optional>
#include <string>
#include <vector>

namespace simc::modelgen {

// Reading a datasheet PDF without typing. The words of each page, with
// their positions, are put back into table rows; the Min/Typ/Max/Unit
// header tells what each number is. Every value found is only a
// suggestion, shown next to the line it came from, for the user to
// confirm. Graphs are pictures: their points always come from the user's
// clicks (see AxisCalibration).

enum class DeviceKind { Diode, Bjt, Mosfet, Jfet };

struct TextWord {
    std::string text;                  // UTF-8
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0; // points (1/72 in), y grows downwards
};

struct Suggestion {
    // "vmax", "imax", "pmax", "tjmax", "cjo", "trr", "vf", "hfe", "vth", "rdson"
    std::string key;
    std::optional<double> min, typ, max; // SI units (V, A, W, °C, F, s, Ω)
    std::optional<double> atCurrent;     // test current in the condition (IF, IC, ID), A
    std::optional<double> atVoltage;     // VR, VCE or VGS in the condition, V
    std::string condition;               // "IF = 10 mA", as printed
    std::string part;                    // part number of the row or column, when the table covers several
    std::string line;                    // the row, as in the PDF
    int page = 0;                        // 1-based
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0; // where the row is on the page

    // The number to use: typical when there is one, else the only limit
    // given. Empty when the table gives only a range (min and max): the
    // app never makes up a middle value.
    std::optional<double> value() const;
};

// One page of the PDF. `page` is copied to the suggestions.
std::vector<Suggestion> findDatasheetValues(const std::vector<TextWord>& words, DeviceKind kind, int page = 1);

// Puts the pages together: repeated rows removed, best source of each key first.
std::vector<Suggestion> mergeSuggestions(std::vector<Suggestion> all);

// Does a row marked "BC546B/547B" speak of this part number? 2 = yes,
// 1 = of a more specific one (BC547B when BC547 was asked), 0 = no.
int partCoverage(const std::string& rowPart, const std::string& part);

// What the first page says about the datasheet itself. Empty = not found.
struct DatasheetInfo {
    std::string manufacturer;
    std::string revision; // "Rev. 5" or a date
    std::vector<std::string> parts; // part numbers seen, most frequent first
    std::string kind;     // "diode", "schottky", "zener", "led", "npn", "pnp", "nmos", "pmos", "njf", "pjf"
};
DatasheetInfo findDatasheetInfo(const std::string& text);

// The number printed next to a point of the page (an axis label), to fill
// in the value while calibrating a graph. Understands "10" with a raised
// exponent.
std::optional<double> numberNear(const std::vector<TextWord>& words, double x, double y, double radius);

// One axis of a graph in the PDF: two clicks on known values (pixel ->
// value), linear or logarithmic (decades, as in the Vf × If curves).
struct AxisCalibration {
    double pixel1 = 0, value1 = 0;
    double pixel2 = 0, value2 = 0;
    bool log = false;
    bool valid() const;
    double valueAt(double pixel) const;
    double pixelAt(double value) const;
};

} // namespace simc::modelgen

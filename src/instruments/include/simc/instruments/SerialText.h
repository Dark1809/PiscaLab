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

#include <cstddef>
#include <string>
#include <vector>

namespace simc::instruments {

// Turns the bytes of a serial port into text for the screen: no colour codes
// (ESP-IDF sends them), no carriage returns or other control characters. A
// code may come cut in two pieces, so each port needs a filter of its own.
class SerialFilter {
public:
    std::string clean(const std::string& bytes);

private:
    enum class State { Text, Escape, Sequence } state_ = State::Text;
};

struct SerialValue {
    std::string label; // empty when the program gave no name
    double value = 0.0;
};

// The numbers of a line made to be plotted, as in the Arduino plotter:
// "512", "512,300", "10 20 30", "pot:512, limite:300", "Temperatura = 25.3 C".
// Empty when anything else is on the line: it is a message, not data. The
// mark of an ESP_LOG ("I (312) main: ") is skipped, and the messages with
// which the ESP32 starts are never data.
std::vector<SerialValue> serialValues(const std::string& line);

// The curves of a program, one for each label (or position on the line).
class SerialSeries {
public:
    // Every point needs a value in every curve: a curve that is not on a line
    // keeps its last value, and one that begins later starts from its first.
    struct Curve {
        std::string label; // empty: `position` tells which one it is
        int position = 0;  // 1, 2...
        std::vector<double> y;
    };

    // Text as it comes; a line counts when it ends. Returns whether there are
    // new points.
    bool add(double time, const std::string& text);
    void clear();
    const std::vector<double>& times() const { return times_; }
    const std::vector<Curve>& curves() const { return curves_; }

    static constexpr std::size_t kMaxPoints = 20000; // the oldest go away
    static constexpr std::size_t kMaxCurves = 8;

private:
    bool addLine(double time, const std::string& line);
    std::string pending_;
    std::vector<double> times_;
    std::vector<Curve> curves_;
};

} // namespace simc::instruments

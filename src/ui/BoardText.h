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

#include "simc/pcb/BoardCheck.h"
#include "simc/pcb/FootprintChoice.h"
#include "simc/pcb/FootprintPlan.h"

#include <QCoreApplication>
#include <QString>

namespace simc::ui {

// Words for what is on the board.
class BoardWords {
    Q_DECLARE_TR_FUNCTIONS(BoardWords)
public:
    // "DIP-28 (chip com pernas)", "Resistor comum, deitado"...
    static QString footprint(const std::string& id);
    // With the pin order and the part numbers that have it.
    static QString choice(const pcb::FootprintChoice& c);
    // What is wrong and how to fix it.
    static QString issue(const pcb::BoardIssue& i, const pcb::Board& b);
    static QString warning(const pcb::FootprintWarning& w);
    static QString side(pcb::Side s);
    // "0,25 mm" with the decimal sign of the language.
    static QString millimetres(double micrometres, int decimals = 2);
};

} // namespace simc::ui

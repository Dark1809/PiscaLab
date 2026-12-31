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

#include <QCoreApplication>
#include <QString>

class QPainter;
class QWidget;

namespace simc::ui {

// Writes the board to files the user asked for.
class BoardExport {
    Q_DECLARE_TR_FUNCTIONS(BoardExport)
public:
    // Gerber and drill files in one .zip, as factories ask for.
    static bool fabricationZip(const pcb::Board& b, const QString& name, const QString& path, QString* error);
    // Real size, to print and transfer to the copper at home: the copper
    // sides, and where each part goes.
    static bool homePdf(const pcb::Board& b, const QString& name, const QString& path, QString* error);
    // One footprint at real size, to lay the part on the paper before
    // ordering the board.
    static bool testSheet(const pcb::Footprint& f, const QString& name, const QString& path, QString* error);
    static QString askTestSheet(QWidget* parent, const QString& name); // empty: gave up
    static bool partsList(const pcb::Board& b, const QString& path, QString* error);
};

} // namespace simc::ui

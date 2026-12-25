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

#include <QColor>
#include <QIcon>
#include <QRectF>
#include <QString>

class QPainter;

namespace simc::ui {

// The one place with the name, slogan and logo shown by the interface.
// To rename the application on screen, change Brand.cpp only. (The id used
// in folders and in the executable name is SIMC_APP_ID, in CMakeLists.txt.)
struct Brand {
    static QString name();
    static QString tagline();
    // Page of the project on GitHub (SIMC_REPOSITORY, in CMakeLists.txt).
    static QString repository();
    // The two approved drawings: Chip is the main one, Traces the second.
    enum class Style { Chip, Traces };
    // Colours of the logo in one theme (docs/marca.md).
    struct Colors {
        QColor glassTop, glassBottom, boltTop, boltBottom, legs, pads;
        QColor letters;   // "Pisca"
        QColor lab;       // "Lab" written as traces
        QColor chip, ink; // the chip and what is written on it
    };
    static Colors colors(const QString& themeId);
    // The flask (square) inside `box`, in the colours of the current theme.
    static void paintLogo(QPainter& p, const QRectF& box, Style style = Style::Chip);
    // "PiscaLab" drawn as circuit traces, left-aligned in `box`.
    static void paintName(QPainter& p, const QRectF& box, Style style = Style::Chip);
    static double nameRatio(Style style = Style::Chip); // width / height
    // Icon of the window: always on its dark tile, whatever the theme.
    static QIcon icon();
    static QColor accent();
};

} // namespace simc::ui

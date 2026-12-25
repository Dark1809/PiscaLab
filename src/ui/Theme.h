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
#include <QString>
#include <QVector>

namespace simc::ui {

// Colour themes. Every colour in the interface is written as it is in the
// reference theme (the dark one of telas/) and goes through themed() or
// themedCss(), which translate it to the theme in use:
//   - greys and blue-greys (backgrounds, borders, texts) follow the ramp of
//     the theme, from the plot background to the main text;
//   - the other colours keep their hue and get darker or lighter until they
//     can be read over the background of the theme.
// Do not keep the result in a static: the theme can change.
class Theme {
public:
    struct Info {
        QString id;
        QString name; // translated
    };
    static QVector<Info> all();
    static QString current();
    static void setCurrent(const QString& id); // an unknown id means the dark theme
    static bool isLight();
    // The colour of a reference colour in a given theme (for the samples).
    static QColor colorIn(const QString& id, QRgb reference);
    // Gives the application palette the colours of the theme.
    static void applyPalette();
};

// 0xRRGGBB of the reference theme -> colour of the current theme.
QColor themed(QRgb reference, int alpha = 255);
// The same for every "#rrggbb" of a style sheet or rich text.
QString themedCss(QString css);

} // namespace simc::ui

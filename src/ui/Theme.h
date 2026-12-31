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
#include <QFont>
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

// While it lives, themed() gives the colours for paper: dark lines on white, or
// only black and white. For drawing something to be printed.
class PrintColours {
public:
    explicit PrintColours(bool colour);
    ~PrintColours();
    PrintColours(const PrintColours&) = delete;
    PrintColours& operator=(const PrintColours&) = delete;

    static bool blackOnly(); // printing without colours

private:
    const void* before_;
};

// A colour that the themes do not change (the glass of a display): as it is on
// screen, and light instead of dark on paper, to save ink.
QColor onPaper(const QColor& screen);

// The same letters without ligatures: joined into one sign, the "fi" of
// "Oficina" could not be searched for or copied from the PDF.
QFont withoutLigatures(QFont font);

// 0xRRGGBB of the reference theme -> colour of the current theme.
QColor themed(QRgb reference, int alpha = 255);
// The same for every "#rrggbb" of a style sheet or rich text.
QString themedCss(QString css);

} // namespace simc::ui

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "Theme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QPalette>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace simc::ui {

namespace {

// Reference greys, from the darkest to the lightest. Each theme gives the
// colour that takes the place of each one; the ones in between are mixed.
constexpr std::array<QRgb, 13> kRamp = {
    0x0b0f17, // plot background
    0x0d1119, // bars, side panels, input fields
    0x10151f, // drawing area
    0x111621, // window
    0x151b27, // cards, menus
    0x1a2130, // buttons
    0x1e2a40, // selected item
    0x2a3344, // borders, grid dots
    0x3a4455, // strong borders
    0x5b6577, // disabled text
    0x9aa4b5, // secondary text
    0xcfd6e4, // icons, cursors
    0xe6eaf2, // main text
};

struct Palette {
    const char* id;
    const char* name;
    bool light;
    double contrast; // smallest contrast of the coloured items over the drawing area
    std::array<QRgb, 13> ramp;
};

const Palette kThemes[] = {
    {"escuro", QT_TRANSLATE_NOOP("Theme", "Escuro"), false, 0, kRamp},
    {"claro", QT_TRANSLATE_NOOP("Theme", "Claro"), true, 3.6,
     {0xffffff, 0xffffff, 0xfbfcfe, 0xf1f4f9, 0xffffff, 0xe6ebf3, 0xd5e3fb, 0xc6cfdc, 0xa3aebf, 0x8e98a8, 0x586375, 0x36404f,
      0x18202c}},
    {"papel", QT_TRANSLATE_NOOP("Theme", "Papel"), true, 4.0,
     {0xfdf8ea, 0xfbf5e4, 0xfaf3df, 0xf1e8d0, 0xfcf7e8, 0xe7dbbd, 0xe3d3a6, 0xd0c19b, 0xb09f77, 0x9b8c6b, 0x6a5c40, 0x4a3f2a,
      0x2e2617}},
    {"violeta", QT_TRANSLATE_NOOP("Theme", "Violeta"), false, 3.6,
     {0x120c1f, 0x150e25, 0x1a122d, 0x1c1430, 0x251a3e, 0x2e214c, 0x45307a, 0x443463, 0x5c4a80, 0x786a96, 0xb3a5cc, 0xdcd2ee,
      0xf1ebfb}},
    {"contraste", QT_TRANSLATE_NOOP("Theme", "Alto contraste"), false, 7.0,
     {0x000000, 0x000000, 0x000000, 0x000000, 0x0a0a0a, 0x1a1a1a, 0x1f3f7a, 0x8a8a8a, 0xb0b0b0, 0xa0a0a0, 0xe0e0e0, 0xffffff,
      0xffffff}},
};

// For paper; not in the list of themes.
const Palette kPrint = {"impressao", "", true, 4.5,
                        {0xffffff, 0xffffff, 0xffffff, 0xffffff, 0xffffff, 0xf0f0f0, 0xe4e4e4, 0xc8c8c8, 0x909090, 0x707070, 0x505050, 0x202020,
                         0x000000}};
const Palette kPrintBlack = {"impressao-pb", "", true, 21.0, kPrint.ramp};

const Palette* g_theme = &kThemes[0];

const Palette& find(const QString& id) {
    for (const auto& t : kThemes)
        if (id == QLatin1String(t.id)) return t;
    return kThemes[0];
}

double luma(const QColor& c) { return 0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue(); }

// Relative luminance and contrast ratio, as defined by WCAG.
double luminance(const QColor& c) {
    auto channel = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}

double contrast(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

bool isGrey(const QColor& c) {
    const int hi = std::max({c.red(), c.green(), c.blue()}), lo = std::min({c.red(), c.green(), c.blue()});
    if (hi - lo <= 12) return true;
    return hi - lo <= 40 && c.hslHue() >= 205 && c.hslHue() <= 235; // the blue-greys of the reference
}

QColor onRamp(const Palette& t, const QColor& c) {
    const double l = luma(c);
    if (l <= luma(QColor::fromRgb(kRamp.front()))) return QColor::fromRgb(t.ramp.front());
    for (std::size_t i = 1; i < kRamp.size(); ++i) {
        const double a = luma(QColor::fromRgb(kRamp[i - 1])), b = luma(QColor::fromRgb(kRamp[i]));
        if (l > b) continue;
        const double f = (l - a) / (b - a);
        const QColor from = QColor::fromRgb(t.ramp[i - 1]), to = QColor::fromRgb(t.ramp[i]);
        auto mix = [f](int x, int y) { return int(std::lround(x + (y - x) * f)); };
        return QColor(mix(from.red(), to.red()), mix(from.green(), to.green()), mix(from.blue(), to.blue()));
    }
    return QColor::fromRgb(t.ramp.back());
}

QColor translate(const Palette& t, QRgb reference) {
    const QColor c = QColor::fromRgb(reference);
    if (&t == &kThemes[0]) return c;
    if (isGrey(c)) return onRamp(t, c);
    float h, s, l;
    c.getHslF(&h, &s, &l);
    // Dark tints are backgrounds of notices and pressed buttons.
    if (&t == &kPrintBlack && l < 0.25) return Qt::white;
    if (l < 0.25 || reference == 0x1e3a66 || reference == 0x2b4a80)
        return t.light ? QColor::fromHslF(h, std::min(1.0f, s + 0.2f), 0.88f) : c;
    // Lines, symbols and coloured texts: readable over the drawing area.
    if (&t == &kPrintBlack) return Qt::black;
    const QColor back = QColor::fromRgb(t.ramp[2]);
    QColor out = c;
    while (contrast(out, back) < t.contrast && l > 0.02 && l < 0.98) {
        l += t.light ? -0.02f : 0.02f;
        out = QColor::fromHslF(h, s, std::clamp(l, 0.0f, 1.0f));
    }
    return out;
}

} // namespace

QVector<Theme::Info> Theme::all() {
    QVector<Info> out;
    for (const auto& t : kThemes) out.push_back({QString::fromLatin1(t.id), QCoreApplication::translate("Theme", t.name)});
    return out;
}

QString Theme::current() { return QString::fromLatin1(g_theme->id); }

void Theme::setCurrent(const QString& id) { g_theme = &find(id); }

bool Theme::isLight() { return g_theme->light; }

QColor Theme::colorIn(const QString& id, QRgb reference) { return translate(find(id), reference & 0xffffff); }

void Theme::applyPalette() {
    QPalette p;
    p.setColor(QPalette::Window, themed(0x111621));
    p.setColor(QPalette::Base, themed(0x0d1119));
    p.setColor(QPalette::AlternateBase, themed(0x151b27));
    p.setColor(QPalette::Button, themed(0x1a2130));
    p.setColor(QPalette::ToolTipBase, themed(0x151b27));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText})
        p.setColor(role, themed(0xe6eaf2));
    p.setColor(QPalette::PlaceholderText, themed(0x9aa4b5));
    p.setColor(QPalette::Link, themed(0x8fb8ff));
    p.setColor(QPalette::Highlight, QColor(0x2f, 0x6f, 0xd6));
    p.setColor(QPalette::HighlightedText, Qt::white);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, themed(0x5b6577));
    QApplication::setPalette(p);
}

PrintColours::PrintColours(bool colour) : before_(g_theme) { g_theme = colour ? &kPrint : &kPrintBlack; }

PrintColours::~PrintColours() { g_theme = static_cast<const Palette*>(before_); }

bool PrintColours::blackOnly() { return g_theme == &kPrintBlack; }

QFont withoutLigatures(QFont font) {
    // Qt only joins letters that have no spacing: this one is not seen.
    font.setLetterSpacing(QFont::AbsoluteSpacing, 0.02);
    return font;
}

QColor onPaper(const QColor& screen) {
    if (g_theme != &kPrint && g_theme != &kPrintBlack) return screen;
    float h, s, l;
    screen.getHslF(&h, &s, &l);
    return QColor::fromHslF(std::max(h, 0.0f), PrintColours::blackOnly() ? 0.0f : s, l < 0.5f ? 1 - 0.5f * l : 1 - l);
}

QColor themed(QRgb reference, int alpha) {
    QColor c = translate(*g_theme, reference & 0xffffff);
    c.setAlpha(alpha);
    return c;
}

QString themedCss(QString css) {
    static const QRegularExpression hex(QStringLiteral("#([0-9a-fA-F]{6})\\b"));
    if (g_theme == &kThemes[0]) return css;
    qsizetype from = 0;
    for (auto m = hex.match(css, from); m.hasMatch(); m = hex.match(css, from)) {
        css.replace(m.capturedStart(), m.capturedLength(), themed(m.captured(1).toUInt(nullptr, 16)).name());
        from = m.capturedEnd();
    }
    return css;
}

} // namespace simc::ui

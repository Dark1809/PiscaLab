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

#include <QChar>
#include <QSettings>
#include <QString>
#include <QVector>

namespace simc::ui {

// ~/.config/<app>/inicio.ini: recent projects, theme and language.
QSettings appSettings();

// Languages of the interface. The texts in the code are in Portuguese; the
// translations are in data/idiomas/*.ts (Qt Linguist) and go inside the
// executable. See docs/traducao.md to add a language.
class Language {
public:
    struct Info {
        QString code;
        QString name; // in the language itself
    };
    static QVector<Info> all();
    static QString current();
    // The choice saved by the user, or else the language of the system
    // (English when it is not one of ours).
    static QString preferred();
    // Loads the texts and the number format. Windows already open keep the
    // old texts: MainWindow::rebuild() makes them again.
    static void apply(const QString& code);
    static QChar decimalPoint();
    // Names, categories and descriptions of the basic library, which come
    // from its files in Portuguese. What the user wrote comes back as it is.
    static QString libraryText(const std::string& text);
    // The user's manual (PDF) in the current language: beside the installed
    // program or in the source folder. Empty when it is not there.
    static QString manualFile();
};

} // namespace simc::ui

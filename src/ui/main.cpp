// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "UpdateCheck.h"
#include "Brand.h"
#include "Language.h"
#include "MainWindow.h"
#include "Theme.h"

#include <clocale>
#include <QApplication>

#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    // Before there is a window: also tells whether the program runs here at all.
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::puts(SIMC_VERSION);
        return 0;
    }
    QApplication app(argc, argv);
    // Numbers for the simulator always use a decimal point (see NgspiceEngine).
    std::setlocale(LC_NUMERIC, "C");
    QApplication::setApplicationName(QStringLiteral(SIMC_APP_ID));
    QApplication::setApplicationDisplayName(simc::ui::Brand::name());
    QApplication::setWindowIcon(simc::ui::Brand::icon());
    QApplication::setApplicationVersion(QStringLiteral(SIMC_VERSION));
    using simc::ui::Language;
    using simc::ui::Theme;
    Language::apply(Language::preferred());
    Theme::setCurrent(simc::ui::appSettings().value(QStringLiteral("aparencia/tema")).toString());
    Theme::applyPalette();

    // On the heap: changing theme or language makes a new window.
    auto* w = new simc::ui::MainWindow;
    w->setAttribute(Qt::WA_DeleteOnClose);
    // The start screen comes first; "simcircuito circuito.simc" goes
    // straight to that file.
    w->showStartPage();
    // Fills the screen, whatever its size, keeping the system panel and the
    // title bar.
    w->showMaximized();
    const QStringList args = QApplication::arguments();
    for (const QString& path : args.mid(1)) w->openFile(path);
    simc::ui::UpdateCheck::instance().start();
    return app.exec();
}

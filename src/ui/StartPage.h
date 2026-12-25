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

#include "ExampleCatalog.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QVBoxLayout;

namespace simc::ui {

class CardGrid;
class ProjectCard;

// First screen of the application: create a project, open one, recent
// projects and ready-made examples. The circuit editor opens from here.
class StartPage : public QWidget {
    Q_OBJECT
public:
    explicit StartPage(const QVector<ExampleInfo>& examples, QWidget* parent = nullptr);

    // Reads the recent projects again (files may have changed or moved).
    void refresh();

    CardGrid* recentCards() const { return recent_; }
    CardGrid* exampleCards() const { return examples_; }

signals:
    void newProjectRequested();
    void openRequested();
    void blankRequested();
    void librariesRequested();
    void createComponentRequested();
    void projectChosen(const QString& path);
    void exampleChosen(const QString& id);
    void themeChosen(const QString& id);
    void languageChosen(const QString& code);

private:
    QWidget* buildSideBar();

    CardGrid* recent_ = nullptr;
    CardGrid* examples_ = nullptr;
    QWidget* empty_ = nullptr;
};

} // namespace simc::ui

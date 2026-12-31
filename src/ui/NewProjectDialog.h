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

#include <QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace simc::ui {

// "Novo projeto": name, folder and what the drawing starts with.
class NewProjectDialog : public QDialog {
    Q_OBJECT
public:
    explicit NewProjectDialog(const QVector<ExampleInfo>& examples, QWidget* parent = nullptr);

    QString name() const;
    QString folder() const;
    // The empty drawing or the example picked as the starting point, on a
    // sheet when asked.
    Schematic startingCircuit() const;
    bool startsLive() const; // the example is one to see in interactive mode

private:
    void check();

    QVector<ExampleInfo> examples_;
    QLineEdit* name_ = nullptr;
    QLineEdit* folder_ = nullptr;
    QListWidget* start_ = nullptr;
    QCheckBox* sheet_ = nullptr;
    QLabel* message_ = nullptr;
    QPushButton* create_ = nullptr;
};

} // namespace simc::ui

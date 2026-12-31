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

#include "simc/pcb/Milling.h"

#include <QDialog>

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTimer;

namespace simc::ui {

class MillView;

// Making the board on a CNC: the tools of the user, how the sheet comes out,
// and the G-code files, one for each tool.
class MillDialog : public QDialog {
    Q_OBJECT
public:
    MillDialog(const pcb::Board& board, const QString& name, QWidget* parent = nullptr);

    pcb::MillSettings settings() const;
    const pcb::MillPlan& plan() const { return plan_; }
    // Writes the files in a new folder inside `parent`, never over others.
    // Returns the folder; empty, with `error`, when it could not.
    QString save(const QString& parent, QString* error);
    // Where the files went, after the window closed.
    QString savedIn() const { return saved_; }
    // Works again with what is typed now, without the short wait.
    void refresh();

private:
    void showSettings(const pcb::MillSettings& s);
    void keepSettings() const;
    QString jobName(const pcb::MillJob& job) const;
    QString fileName(int job) const;
    std::string instructions() const;

    pcb::Board board_;
    QString name_, saved_;
    pcb::MillPlan plan_;
    MillView* view_;
    QTimer* timer_;
    QComboBox *controller_, *toolType_;
    QDoubleSpinBox *tip_, *angle_, *flat_, *depth_, *passes_, *isolateFeed_, *plungeFeed_, *drillFeed_, *cutter_, *cutFeed_, *stepDown_, *tabs_, *tabWidth_,
        *thickness_, *travel_, *spindle_;
    QLineEdit* bits_;
    QFormLayout* toolForm_;
    QLabel *width_, *problems_;
    QListWidget* steps_;
    bool filling_ = false;
};

} // namespace simc::ui

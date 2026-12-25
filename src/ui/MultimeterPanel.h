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

#include "simc/instruments/Multimeter.h"

#include <QWidget>

class QButtonGroup;
class QComboBox;
class QLabel;
class QPushButton;

namespace simc::ui {

// Multimeter of telas/Imagem 1: display, range, six modes and the two
// leads (DMM+ red, DMM− black) placed on the drawing. The panel only shows
// what MainWindow computes from the simulation.
class MultimeterPanel : public QWidget {
    Q_OBJECT
public:
    explicit MultimeterPanel(QWidget* parent = nullptr);

    instruments::DmmMode mode() const { return mode_; }
    void setMode(instruments::DmmMode m);
    // 0 = auto range, 1.. = instruments::dmmRanges(mode())[i - 1].
    int rangeIndex() const;

    // Display and the lines under it.
    void setDisplay(const instruments::DmmDisplay& d);
    void setLeads(const QString& red, const QString& black);
    void setNote(const QString& text, bool warning = false);

    QString displayText() const;           // "3,30 V", for tests
    QPushButton* modeButton(instruments::DmmMode m) const;

signals:
    void settingsChanged();
    void placeRedLead();
    void placeBlackLead();

private:
    void fillRanges();

    instruments::DmmMode mode_ = instruments::DmmMode::VoltsDc;
    QLabel* digits_ = nullptr;
    QLabel* unit_ = nullptr;
    QComboBox* range_ = nullptr;
    QButtonGroup* modes_ = nullptr;
    QLabel* red_ = nullptr;
    QLabel* black_ = nullptr;
    QLabel* note_ = nullptr;
};

} // namespace simc::ui

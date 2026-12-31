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

#include "simc/pcb/FootprintPlan.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTableWidget;

namespace simc::ui {

class FootprintView;

// Makes the footprint of a real part: from the measures of its datasheet,
// pad by pad, or from a KiCad file of the user. Nothing here blocks: what
// looks wrong is a warning.
class FootprintDialog : public QDialog {
    Q_OBJECT
public:
    // pins: how many the part has. current: what it uses now.
    FootprintDialog(const QString& part, int pins, const pcb::Footprint& current, QWidget* parent = nullptr);

    pcb::Footprint footprint() const;
    bool keep() const; // in the footprints of the user

    enum class Type { DipRows, HoleRow, SmdRows, SmdFourSides, Free };
    void setType(Type t);
    Type type() const;
    pcb::FootprintPlan plan() const;
    void setPlan(const pcb::FootprintPlan& plan);
    // Loads one that is ready, to change pad by pad.
    void edit(const pcb::Footprint& f, const QString& notice);
    // An empty path asks for it.
    bool importKicad(QString path = {});
    bool saveTestSheet(QString path = {});

private:
    void typeChanged();
    void planChanged();
    void showResult(bool refillTable);
    void tableChanged();
    void padsEdited();
    void addPad();
    void removePads();

    pcb::Footprint made_;
    pcb::Footprint current_;
    int pins_;
    bool filling_ = false;
    bool smd_ = false;
    bool drawnOutside_ = false; // its lines came with it: keep them

    QLineEdit* name_;
    QComboBox* type_;
    QFormLayout* form_;
    QSpinBox* count_;
    QDoubleSpinBox *pitch_, *span_, *lead_, *foot_, *bodyWidth_, *bodyHeight_, *thermalWidth_, *thermalHeight_;
    QLabel *computed_, *notice_, *warnings_;
    FootprintView* view_;
    QTableWidget* table_;
    QCheckBox* keep_;
};

} // namespace simc::ui

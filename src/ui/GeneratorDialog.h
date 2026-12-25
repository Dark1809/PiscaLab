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

#include "simc/library/Library.h"
#include "simc/modelgen/ModelGen.h"

#include <QDialog>

#include <optional>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace simc::ui {

class FitCurveView;

// "Gerar modelo a partir do datasheet" (telas/Imagem 6): the user types
// points read off the Vf × If curve of the datasheet (3 or more), and the
// optional Cjo, trr and Vr max; the app fits Is, N and Rs, draws the curve
// over the points and shows the error at each one.
class GeneratorDialog : public QDialog {
    Q_OBJECT
public:
    // title: what is being edited ("Diodo de sinal"); libs may be null.
    // canApply: show "Usar no editor" (opened from the model editor).
    GeneratorDialog(library::LibraryManager* libs, const QString& title, bool canApply, QWidget* parent = nullptr);

    // Fills the table (tests, screenshots): current in A, voltage in V.
    void setPoints(const std::vector<std::pair<double, double>>& points);
    void setOptional(std::optional<double> cjo, std::optional<double> trr, std::optional<double> vrMax);
    void setSource(const QString& text);
    void setTemperature(int celsius);
    const modelgen::DiodeFit& fit() const { return fit_; }
    QString modelText() const;
    QTableWidget* resultTable() const { return result_; }
    QTableWidget* errorTable() const { return errors_; }

    // Writes the fitted values into a variant (what "Usar no editor" does).
    void applyTo(library::Variant& v) const;
    // The component "Salvar como modelo genérico" writes.
    library::ComponentDef makeComponent(const QString& name) const;

signals:
    void librarySaved();

private:
    void refit();
    void addRow(const QString& current = {}, const QString& voltage = {});
    void saveGeneric();
    void fromPdf();

    library::LibraryManager* libs_;
    modelgen::DiodeFit fit_;
    std::optional<double> cjo_, trr_, vr_;
    bool filling_ = false;

    QLineEdit* source_ = nullptr;
    QSpinBox* temperature_ = nullptr;
    QTableWidget* points_ = nullptr;
    QLineEdit* cjoEdit_ = nullptr;
    QLineEdit* trrEdit_ = nullptr;
    QLineEdit* vrEdit_ = nullptr;
    FitCurveView* curve_ = nullptr;
    QLabel* note_ = nullptr;
    QTableWidget* result_ = nullptr;
    QTableWidget* errors_ = nullptr;
    QPlainTextEdit* model_ = nullptr;
    QComboBox* license_ = nullptr;
    QPushButton* applyButton_ = nullptr;
    QPushButton* saveButton_ = nullptr;
};

} // namespace simc::ui

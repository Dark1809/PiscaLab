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

#include <QDialog>

#include <memory>
#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QButtonGroup;

namespace simc {
class Component;
}

namespace simc::ui {

class CurveView;

// "Editar modelo de semicondutor" (telas/Imagem 3). The semiconductors of
// every active library on the left; on the right the parameters of the
// chosen variant (value, min, max, test condition, "não informado"), the
// datasheet data, the limits, the pins, the I×V curve and the .model text.
// Nothing is written to a library unless the user presses "Salvar como meu
// componente"; with a part of the circuit open, "Usar no circuito" puts
// the edited model on it.
class SemiconductorEditor : public QDialog {
    Q_OBJECT
public:
    // part: a component of the circuit to edit (may be null).
    SemiconductorEditor(library::LibraryManager* libs, const Component* part, QWidget* parent = nullptr);

    // The component the edited model makes (what "Usar no circuito" applies).
    std::unique_ptr<Component> result(const std::string& reference) const;
    bool hasPart() const { return hasPart_; }

    // For tests and for MainWindow.
    QListWidget* list() const { return list_; }
    QComboBox* variantBox() const { return variant_; }
    QTableWidget* parameterTable() const { return params_; }
    CurveView* curveView() const { return curve_; }
    QPlainTextEdit* modelText() const { return model_; }
    const library::ComponentDef& current() const { return entries_.at(std::size_t(currentEntry_)).work; }
    void selectVariant(int index);
    // Adds a copy of the current variant (what "Nova variante" does without asking).
    void addVariant(const QString& partNumber);
    std::vector<library::VariantDiff> comparison(int a, int b) const;
    void setValue(const std::string& key, std::optional<double> value);

signals:
    // A component was saved to "Minha biblioteca".
    void librarySaved();

private:
    struct Entry {
        library::ComponentDef original;
        library::ComponentDef work;
        bool fromPart = false;
    };
    void fillList();
    void filterList();
    void showEntry(int index);
    void refresh();
    void rejectText(const QString& text);         // everything that depends on the variant
    void refreshPreview();  // curve, .model, limits
    library::Variant& variant();
    const library::Variant& variant() const;
    std::unique_ptr<Component> build() const;
    void compareDialog();
    void saveAsMine();
    void restore();
    void newVariant();
    void generate();
    void importModel();
    void readPdf();

    library::LibraryManager* libs_;
    bool hasPart_ = false;
    std::vector<Entry> entries_;
    int currentEntry_ = -1;
    int currentVariant_ = 0;
    bool filling_ = false;

    QLineEdit* search_ = nullptr;
    QButtonGroup* chips_ = nullptr;
    QListWidget* list_ = nullptr;
    QLabel* title_ = nullptr;
    QLabel* subtitle_ = nullptr;
    QComboBox* variant_ = nullptr;
    QCheckBox* levels_[3] = {};
    QTableWidget* params_ = nullptr;
    QLineEdit* sheet_[6] = {};
    QLineEdit* limitEdits_[4] = {};
    QTableWidget* pins_ = nullptr;
    CurveView* curve_ = nullptr;
    QLabel* curveTitle_ = nullptr;
    QSpinBox* temperature_ = nullptr;
    QPlainTextEdit* model_ = nullptr;
    QLabel* limitTiles_[4] = {};
    QLabel* warning_ = nullptr;
    QPushButton* useButton_ = nullptr;
    QPushButton* genButton_ = nullptr;
};

} // namespace simc::ui

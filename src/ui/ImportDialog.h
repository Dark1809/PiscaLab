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

#include "simc/importer/Importer.h"
#include "simc/library/Library.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;

namespace simc::ui {

class SymbolPreview;

// "Importar modelo de componente" (telas/Imagem 5): 1 · the user's SPICE
// file (.lib, .model, .subckt, .txt) and the model to use; 2 · which node
// of the model each pin of the symbol goes to, with the polarity test;
// 3 · where it came from and its licence. The file is copied into the
// user's library folder only; it never goes into the app or the repository.
class ImportDialog : public QDialog {
    Q_OBJECT
public:
    ImportDialog(library::LibraryManager* libs, QWidget* parent = nullptr);

    // Opens a file (the "Escolher arquivo" button does this with a dialog).
    bool openFile(const QString& path);
    void selectModel(int index);
    void setBase(const std::string& kindId);
    // Symbol pin index -> model node index (0-based).
    void setNode(int symbolPin, int node);
    void runTest();
    const importer::PolarityResult& testResult() const { return test_; }
    const importer::ScanResult& scan() const { return scan_; }
    library::ComponentDef makeComponent() const;
    // Writes it to Minha biblioteca (what "Importar modelo" does).
    bool importNow(QString* error = nullptr);
    QLineEdit* nameEdit() const { return name_; }

signals:
    void imported(const QString& id);

private:
    void refreshModel();
    void refreshPins();
    void refreshLicense();
    std::vector<int> nodeOrder() const; // per model node, the symbol pin

    library::LibraryManager* libs_;
    QString path_;
    std::string text_;
    importer::ScanResult scan_;
    int model_ = -1;
    std::string base_;
    importer::PolarityResult test_;
    bool filling_ = false;

    QLabel* file_ = nullptr;
    QLabel* found_ = nullptr;
    QListWidget* models_ = nullptr;
    QPlainTextEdit* preview_ = nullptr;
    QLabel* checks_ = nullptr;
    QComboBox* kind_ = nullptr;
    SymbolPreview* symbol_ = nullptr;
    QTableWidget* pins_ = nullptr;
    QLabel* pinNote_ = nullptr;
    QLabel* polarity_ = nullptr;
    QLineEdit* maker_ = nullptr;
    QLineEdit* name_ = nullptr;
    QLineEdit* url_ = nullptr;
    QComboBox* license_ = nullptr;
    QCheckBox* localOnly_ = nullptr;
    QLabel* licenseInfo_ = nullptr;
    QPushButton* importButton_ = nullptr;
};

} // namespace simc::ui

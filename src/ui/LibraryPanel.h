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

#include <QWidget>

class QLabel;
class QPushButton;
class QTreeWidget;
class QUndoView;
class QTreeWidgetItem;

namespace simc::library {
class LibraryManager;
}

namespace simc::ui {

class EditorDocument;
class LibraryPicker;
class SchematicView;

// Left side bar, kept small: the library button (opens the component
// picker, like Proteus), the components used in the circuit grouped by type
// (click a type to place another one like it, click an item to select it)
// and the undo history.
class LibraryPanel : public QWidget {
    Q_OBJECT
public:
    LibraryPanel(EditorDocument* doc, SchematicView* view, library::LibraryManager* libs,
                 QWidget* parent = nullptr);

    LibraryPicker* picker() const { return picker_; }
    QTreeWidget* circuitTree() const { return circuit_; }

    // Another open circuit came to the front.
    void setDocument(EditorDocument* doc);

public slots:
    // Opens the component picker with the cursor in its search box (key A).
    void focusSearch();
    // Rebuilds the component list after the libraries changed.
    void reloadLibrary();
    // While simulating the lists can be browsed, but nothing is placed.
    void setSimulating(bool on);

signals:
    // "Bibliotecas…": open the library manager.
    void manageRequested();

private:
    void refreshCircuitList();
    void placeLike(int partId);

    EditorDocument* doc_;
    QUndoView* history_ = nullptr;
    SchematicView* view_;
    library::LibraryManager* libs_;
    bool simulating_ = false;
    LibraryPicker* picker_ = nullptr;
    QPushButton* open_ = nullptr;
    QLabel* help_ = nullptr;
    QLabel* count_ = nullptr;
    QTreeWidget* circuit_ = nullptr;
};

} // namespace simc::ui

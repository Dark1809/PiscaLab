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

#include <QDialog>

#include <memory>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace simc {
class Component;
}
namespace simc::library {
class LibraryManager;
}

namespace simc::ui {

class SchematicView;

// "Escolher componente" (like the device picker of Proteus): search,
// categories, the list of components of every active library and a preview
// of the symbol. Colocar (or Enter, or a double click) closes it and the
// component follows the mouse to be placed.
class LibraryPicker : public QDialog {
    Q_OBJECT
public:
    LibraryPicker(library::LibraryManager* libs, SchematicView* view, QWidget* parent = nullptr);

    // Opens with the cursor in the search box.
    void open();
    void reloadLibrary();
    void setSimulating(bool on);
    QTreeWidget* list() const { return list_; }

signals:
    void manageRequested();
    // A component was chosen ("kind:<id>" or "lib:<id>").
    void picked(const QString& key);

private:
    void filter();
    void preview(QTreeWidgetItem* item);
    void place(QTreeWidgetItem* item);
    std::unique_ptr<Component> prototype(const QString& key) const;

    library::LibraryManager* libs_;
    SchematicView* view_;
    bool simulating_ = false;
    QLineEdit* search_ = nullptr;
    QListWidget* categories_ = nullptr;
    QTreeWidget* list_ = nullptr;
    QWidget* symbol_ = nullptr;
    QLabel* title_ = nullptr;
    QLabel* details_ = nullptr;
    QPushButton* placeButton_ = nullptr;
};

} // namespace simc::ui

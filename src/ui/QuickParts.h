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

#include "FloatingBox.h"

#include <QList>
#include <QString>

class QGridLayout;
class QToolButton;

namespace simc::library {
class LibraryManager;
}

namespace simc::ui {

class SchematicView;

// The parts every drawing needs (supply, ground, R, C, L), one click away in
// a box that the user drags anywhere over the drawing. A click starts placing the part: each click on the drawing
// puts a copy, Esc ends. The button stays pressed while its part is placed.
class QuickParts : public FloatingBox {
    Q_OBJECT
public:
    QuickParts(library::LibraryManager* libs, SchematicView* view, QWidget* toolBox);

    // Button of a built-in kind ("resistor"), or nullptr.
    QToolButton* button(const QString& kind) const;
    // Shown or not, as the user chose in the menu.
    void setWanted(bool on);
    // Nothing is placed while simulating: the box leaves the drawing free.
    void setSimulating(bool on);

protected:
    void arrange(int lanes) override;
    bool eventFilter(QObject* watched, QEvent* e) override;

private:
    // Until the user drags it, the box stays beside the tool box.
    void placeBesideTools();
    struct Item {
        QString libraryId; // component of the basic library
        QString kind;      // built-in part when that library is not there
        QString name;      // full name, for the tooltip and the status bar
        QToolButton* button = nullptr;
    };
    void place(const Item& item);

    library::LibraryManager* libs_;
    SchematicView* view_;
    QWidget* tools_;
    QGridLayout* box_ = nullptr;
    QList<Item> items_;
    bool wanted_ = true;
    bool simulating_ = false;
};

} // namespace simc::ui

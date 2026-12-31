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
class QTabBar;
class QToolButton;

namespace simc::ui {

class EditorDocument;

// The sheets of the project, under the drawing: one tab for each, "+" for
// another one, and the button that links them.
class PageBar : public QWidget {
    Q_OBJECT
public:
    explicit PageBar(EditorDocument* doc, QWidget* parent = nullptr);
    void setDocument(EditorDocument* doc);
    // While it runs the sheets can only be looked at.
    void setSimulating(bool on);

    void addPage(); // with the same paper and title block as the one in front
    void removePage(int slot, bool ask = true);
    void renamePage(int slot);
    void link(int slot, bool on); // with the one in front
    void linkAll();

signals:
    void propertiesRequested(); // of the sheet in front

private:
    void refresh();
    void tabMenu(QPoint at);
    int slotAt(int tab) const;

    EditorDocument* doc_;
    QTabBar* tabs_;
    QToolButton* add_;
    QToolButton* link_;
    bool filling_ = false;
};

} // namespace simc::ui

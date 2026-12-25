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

class QAction;
class QGridLayout;
class QToolButton;

namespace simc::ui {

// Floating tool box over the drawing (like EasyEDA): a small panel with
// the editing tools that the user drags anywhere on the canvas by its grip.
// It stays inside the canvas when the window is resized, and can be laid
// out vertically or horizontally. On a small canvas the tools take two or
// more columns (or rows), so that none is left out of reach.
class ToolBox : public FloatingBox {
    Q_OBJECT
public:
    explicit ToolBox(QWidget* canvas);

    // Adds a tool button for an action (icon from lineIcon(icon)); an empty
    // action adds a separator.
    void addTool(QAction* action, const QString& icon);
    void addSeparator();
    QToolButton* button(QAction* action) const;

protected:
    void arrange(int lanes) override;

private:
    struct Entry {
        QAction* action = nullptr; // nullptr = separator
        QString icon;
        QWidget* widget = nullptr;
    };
    QList<Entry> entries_;
    QGridLayout* box_ = nullptr;
};

} // namespace simc::ui

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "ToolBox.h"

#include "Icons.h"

#include <QAction>
#include <QGridLayout>
#include <QToolButton>

namespace simc::ui {

ToolBox::ToolBox(QWidget* canvas) : FloatingBox(QStringLiteral("toolbox"), true, canvas) {
    box_ = new QGridLayout(this);
    box_->setContentsMargins(4, 4, 4, 4);
    box_->setSpacing(2);
    relayout();
    show();
}

void ToolBox::addTool(QAction* action, const QString& icon) {
    auto* b = new QToolButton;
    b->setDefaultAction(action);
    b->setIcon(lineIcon(icon));
    b->setIconSize(QSize(24, 24));
    b->setToolButtonStyle(Qt::ToolButtonIconOnly);
    QString tip = action->text().remove(QLatin1Char('&'));
    if (!action->shortcut().isEmpty() && !tip.contains(QLatin1Char('(')))
        tip += QStringLiteral(" (%1)").arg(action->shortcut().toString());
    b->setToolTip(tip);
    // The action keeps its own text for the menus; the button only shows
    // the icon and the tooltip.
    connect(action, &QAction::changed, b, [b, icon, tip] {
        b->setIcon(lineIcon(icon));
        b->setToolTip(tip);
    });
    entries_.push_back({action, icon, b});
    relayout();
}

void ToolBox::addSeparator() {
    auto* line = new QWidget;
    line->setObjectName("sep");
    entries_.push_back({nullptr, {}, line});
    relayout();
}

QToolButton* ToolBox::button(QAction* action) const {
    for (const auto& e : entries_)
        if (e.action == action) return qobject_cast<QToolButton*>(e.widget);
    return nullptr;
}

void ToolBox::arrange(int lanes) {
    while (QLayoutItem* item = box_->takeAt(0)) delete item;
    // `along` runs down the box when it stands and across when it lies.
    auto put = [this](QWidget* w, int along, int lane, int span) {
        if (vertical()) box_->addWidget(w, along, lane, 1, span, Qt::AlignCenter);
        else box_->addWidget(w, lane, along, span, 1, Qt::AlignCenter);
    };
    int along = 0, lane = 0;
    put(grip(), along++, 0, lanes);
    for (auto& e : entries_) {
        if (!e.action) {
            // With several lanes the groups run together, to save room.
            e.widget->setVisible(lanes == 1);
            if (lanes > 1) continue;
            if (vertical()) e.widget->setFixedSize(26, 1);
            else e.widget->setFixedSize(1, 26);
        }
        put(e.widget, along, lane, 1);
        if (++lane == lanes) {
            lane = 0;
            ++along;
        }
    }
    if (lane) ++along;
    put(flip(), along, 0, lanes);
    box_->activate();
    adjustSize();
}

} // namespace simc::ui

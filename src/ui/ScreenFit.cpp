// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "ScreenFit.h"

#include <QDialog>
#include <QEvent>
#include <QGuiApplication>
#include <QScreen>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QWidget>

namespace simc::ui {

namespace {
// Room for the title bar and the borders that the system adds.
QSize usable(const QWidget* window) { return screenArea(window).size() - QSize(30, 40); }

// Works when the dialog is first shown: only then its contents are complete.
class ScrollWhenSmall : public QObject {
public:
    explicit ScrollWhenSmall(QDialog* dialog) : QObject(dialog) { dialog->installEventFilter(this); }

    bool eventFilter(QObject* o, QEvent* e) override {
        if (e->type() == QEvent::Show) {
            auto* dialog = static_cast<QDialog*>(o);
            dialog->removeEventFilter(this);
            deleteLater();
            fit(dialog);
        }
        return false;
    }

private:
    static void fit(QDialog* dialog) {
        const QSize space = usable(dialog);
        if (!dialog->layout()) return;
        const QSize least = dialog->layout()->totalMinimumSize();
        if (least.width() <= space.width() && least.height() <= space.height()) return;
        auto* contents = new QWidget;
        contents->setLayout(dialog->layout()); // takes the widgets along
        auto* scroll = new QScrollArea;
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setWidget(contents);
        auto* outer = new QVBoxLayout(dialog);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->addWidget(scroll);
        outer->activate();
        dialog->resize(dialog->size().boundedTo(space));
    }
};
} // namespace

QRect screenArea(const QWidget* w) {
    const QScreen* screen = nullptr;
    if (w) screen = w->parentWidget() ? w->parentWidget()->window()->screen() : w->screen();
    if (!screen) screen = QGuiApplication::primaryScreen();
    return screen ? screen->availableGeometry() : QRect(0, 0, 1366, 768);
}

void resizeToScreen(QWidget* window, QSize preferred) {
    window->resize(preferred.boundedTo(usable(window)));
    if (auto* dialog = qobject_cast<QDialog*>(window)) new ScrollWhenSmall(dialog);
}

} // namespace simc::ui

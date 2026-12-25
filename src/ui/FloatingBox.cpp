// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "FloatingBox.h"

#include "Icons.h"
#include "Theme.h"

#include <QEvent>
#include <QMouseEvent>
#include <QSettings>
#include <QToolButton>

#include <algorithm>

namespace simc::ui {

FloatingBox::FloatingBox(const QString& key, bool verticalByDefault, QWidget* canvas) : QFrame(canvas), key_(key) {
    setObjectName(key);
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    const QColor back = themed(0x141924);
    setStyleSheet(themedCss(QStringLiteral(
        "#%1 { background: rgba(%2, %3, %4, 235); border: 1px solid #2c3546; border-radius: 8px; }"
        "#%1 QToolButton { border: none; border-radius: 5px; padding: 3px; background: transparent; }"
        "#%1 QToolButton:hover { background: #243049; }"
        "#%1 QToolButton:checked { background: #2b4a80; }"
        "#%1 QToolButton:disabled { background: transparent; }"
        "#%1 #sep { background: #2c3546; }")).arg(key).arg(back.red()).arg(back.green()).arg(back.blue()));
    grip_ = new QToolButton(this);
    grip_->setIcon(lineIcon(QStringLiteral("grip")));
    grip_->setIconSize(QSize(18, 18));
    grip_->setToolTip(tr("Arraste para mover esta caixa"));
    grip_->setCursor(Qt::SizeAllCursor);
    grip_->setAttribute(Qt::WA_TransparentForMouseEvents); // the frame handles the drag
    flip_ = new QToolButton(this);
    flip_->setIcon(lineIcon(QStringLiteral("flip-layout")));
    flip_->setIconSize(QSize(18, 18));
    flip_->setToolTip(tr("Deixar a caixa em pé ou deitada"));
    connect(flip_, &QToolButton::clicked, this, [this] { setVertical(!vertical_); });
    canvas->installEventFilter(this);
    QSettings settings;
    vertical_ = settings.value(key_ + QStringLiteral("/vertical"), verticalByDefault).toBool();
    placedByUser_ = settings.contains(key_ + QStringLiteral("/pos"));
    home_ = settings.value(key_ + QStringLiteral("/pos"), QPoint(10, 10)).toPoint();
    move(home_);
}

void FloatingBox::setVertical(bool on) {
    vertical_ = on;
    QSettings().setValue(key_ + QStringLiteral("/vertical"), on);
    relayout();
}

void FloatingBox::relayout() {
    arrange(1);
    // Not enough room: the tools share more lanes, until the box fits.
    if (parentWidget()) {
        const QSize space = parentWidget()->size();
        auto tooLong = [&] { return vertical_ ? height() > space.height() : width() > space.width(); };
        for (int lanes = 2; lanes <= 4 && tooLong(); ++lanes) arrange(lanes);
    }
    // Back to its place when a small canvas (as while the window opens) had
    // pushed it away.
    move(home_);
    keepInside();
}

void FloatingBox::setHome(QPoint p) {
    home_ = p;
    move(home_);
    keepInside();
}

void FloatingBox::keepInside() {
    if (!parentWidget()) return;
    const QRect area = parentWidget()->rect();
    QPoint p = pos();
    p.setX(std::clamp(p.x(), 0, std::max(0, area.width() - width())));
    p.setY(std::clamp(p.y(), 0, std::max(0, area.height() - height())));
    if (p != pos()) move(p);
}

void FloatingBox::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    dragging_ = true;
    dragOffset_ = e->position().toPoint();
    setCursor(Qt::ClosedHandCursor);
}

void FloatingBox::mouseMoveEvent(QMouseEvent* e) {
    if (!dragging_) return;
    move(mapToParent(e->position().toPoint()) - dragOffset_);
    keepInside();
}

void FloatingBox::mouseReleaseEvent(QMouseEvent*) {
    if (!dragging_) return;
    dragging_ = false;
    unsetCursor();
    placedByUser_ = true;
    home_ = pos();
    QSettings().setValue(key_ + QStringLiteral("/pos"), pos());
}

bool FloatingBox::eventFilter(QObject* watched, QEvent* e) {
    if (watched == parentWidget() && e->type() == QEvent::Resize) relayout();
    return QFrame::eventFilter(watched, e);
}

} // namespace simc::ui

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

#include <QFrame>
#include <QPoint>

class QToolButton;

namespace simc::ui {

// A small panel floating over the drawing: the user drags it by its grip (or
// by any free spot) to anywhere on the canvas, and lays it down or stands it
// up. It never leaves the canvas, and it comes back where it was left.
// Without room for one lane, the content is shared by more.
class FloatingBox : public QFrame {
    Q_OBJECT
public:
    // `key` names the box in the settings and in the style sheet.
    FloatingBox(const QString& key, bool verticalByDefault, QWidget* canvas);

    bool vertical() const { return vertical_; }
    void setVertical(bool on);
    // Keeps the box inside the canvas (after a resize or a move).
    void keepInside();
    // The user put it somewhere, now or in an earlier session.
    bool placedByUser() const { return placedByUser_; }

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    bool eventFilter(QObject* watched, QEvent* e) override;

    // Fits the content to the canvas; call it when the content changes.
    void relayout();
    // Where the box goes until the user drags it.
    void setHome(QPoint p);
    // Lays grip(), the content and flip() out in so many lanes.
    virtual void arrange(int lanes) = 0;
    QToolButton* grip() const { return grip_; }
    QToolButton* flip() const { return flip_; }

private:
    QString key_;
    QToolButton* grip_ = nullptr;
    QToolButton* flip_ = nullptr;
    bool vertical_ = true;
    bool dragging_ = false;
    bool placedByUser_ = false;
    QPoint dragOffset_;
    QPoint home_; // where it belongs, even if the canvas is too small now
};

} // namespace simc::ui

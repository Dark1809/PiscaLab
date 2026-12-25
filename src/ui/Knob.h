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

#include "Theme.h"

#include <QColor>
#include <QWidget>

namespace simc::ui {

// Rotary knob of a bench instrument. It has a fixed number of positions
// (index 0 .. count-1) spread over 270 degrees. Turn it by dragging up or
// down (or sideways), with the mouse wheel, the arrow keys, or a click on
// its left (-1) or right (+1) half. The owner shows the value below it.
class Knob : public QWidget {
    Q_OBJECT
public:
    explicit Knob(const QString& title, QWidget* parent = nullptr);

    void setCount(int n);
    int count() const { return count_; }
    // Moves the knob without emitting indexChanged.
    void setIndex(int i);
    int index() const { return index_; }
    void setValueText(const QString& t);
    QString valueText() const { return text_; }
    void setAccent(const QColor& c);
    // Turns the knob by some positions, as the user does (emits).
    void turn(int steps);

    QSize sizeHint() const override { return {70, 86}; }
    QSize minimumSizeHint() const override { return {62, 80}; }

signals:
    void indexChanged(int index);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    QString title_, text_;
    QColor accent_ = themed(0x7fa8f5);
    int count_ = 2;
    int index_ = 0;
    bool pressed_ = false;
    bool dragged_ = false;
    double pressX_ = 0, pressY_ = 0, carry_ = 0;
};

} // namespace simc::ui

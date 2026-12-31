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

#include "simc/pcb/CopperFill.h"
#include "simc/pcb/Milling.h"

#include <QPainterPath>
#include <QWidget>

namespace simc::ui {

// The sheet as it lies on the machine, already milled: what each tool takes
// away, and the way of the chosen one.
class MillView : public QWidget {
public:
    explicit MillView(QWidget* parent = nullptr);
    void set(const pcb::Board& b, const pcb::MillPlan& plan);
    void setJob(int job); // the one whose way shows; also chooses the side
    int job() const { return job_; }
    void showSpot(pcb::Side side, pcb::Pt at);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void wheelEvent(QWheelEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;

private:
    void fit();
    QPointF place(double x, double y) const { return {origin_.x() + x * scale_, origin_.y() - y * scale_}; }

    pcb::Board board_;
    pcb::MillPlan plan_;
    QPainterPath copper_[2]; // of each side, in machine millimetres
    int job_ = 0;
    pcb::Side side_ = pcb::Side::Bottom;
    double scale_ = 10; // pixels per millimetre
    QPointF origin_, grabbed_;
    bool fitted_ = true; // follows the size of the window until the user zooms
};

} // namespace simc::ui

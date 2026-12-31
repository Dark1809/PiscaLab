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

#include "simc/pcb/Footprint.h"

#include <QTransform>
#include <QWidget>

#include <functional>

namespace simc::ui {

// A footprint from the top, with its main measures.
class FootprintView : public QWidget {
public:
    explicit FootprintView(QWidget* parent = nullptr);
    void set(const pcb::Footprint& f);
    void setChosen(int pad);
    std::function<void(int)> clicked; // index of the pad

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void paintEvent(QPaintEvent*) override;

private:
    QTransform place() const;
    void paintMeasures(QPainter& p, const QTransform& t);

    pcb::Footprint f_;
    int chosen_ = -1;
};

} // namespace simc::ui

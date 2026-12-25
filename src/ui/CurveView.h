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

#include "simc/core/DeviceCurves.h"

#include <QWidget>

#include <optional>

namespace simc::ui {

// Characteristic curves of a semiconductor (telas/Imagem 3): the diode
// I×V curve or the output families of a transistor. The mouse shows the
// value under it; a marked point (the datasheet test point) gets dashed
// guide lines and a label.
class CurveView : public QWidget {
    Q_OBJECT
public:
    explicit CurveView(QWidget* parent = nullptr);
    void setCurve(DeviceCurve curve);
    const DeviceCurve& curve() const { return curve_; }
    // A point to mark, in the curve units (V, A).
    void setMarker(std::optional<QPointF> p);
    QSize sizeHint() const override { return {420, 220}; }

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent*) override;

private:
    QRectF plotRect() const;
    QPointF toScreen(QPointF v) const;
    DeviceCurve curve_;
    double xMin_ = 0, xMax_ = 1, yMin_ = 0, yMax_ = 1;
    std::optional<QPointF> marker_;
    std::optional<QPointF> hover_; // value under the mouse, on the nearest curve
    int hoverFamily_ = -1;
};

} // namespace simc::ui

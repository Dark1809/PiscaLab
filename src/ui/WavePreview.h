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

#include "simc/core/SignalWave.h"

#include <QIcon>
#include <QPainterPath>
#include <QRectF>
#include <QWidget>

#include <map>

namespace simc {
class Component;
}

namespace simc::ui {

// Small graph of the signal of a generator, with the values it has now, so
// the user sees what each field does before simulating.
class WavePreview : public QWidget {
    Q_OBJECT
public:
    explicit WavePreview(const Component& generator, QWidget* parent = nullptr);

    // The shape of a signal as a small drawing that fills the box.
    static QPainterPath glyph(const std::string& wave, const QRectF& box);
    static QIcon icon(const std::string& wave);
    QSize sizeHint() const override { return {200, 96}; }

protected:
    void paintEvent(QPaintEvent* e) override;

private:
    std::string wave_;
    std::map<std::string, double> values_;
};

} // namespace simc::ui

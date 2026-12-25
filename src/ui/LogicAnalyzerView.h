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

#include "simc/core/Logic.h"

#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>

namespace simc::ui {

// Logic analyzer (telas/Imagem 4): one row per digital signal, plus a bus
// row for each group of signals that share a name and differ by a final
// number (Q0..Q3 become Q[3:0], shown in hexadecimal). A cursor follows
// the mouse and shows the time and the value of every row.
class LogicAnalyzerView : public QWidget {
    Q_OBJECT
public:
    struct Signal {
        QString name;
        LogicTrace trace;
    };
    struct Row {
        QString name;
        QVector<int> bits; // signal indices, most significant first; size 1 for a single signal
    };

    explicit LogicAnalyzerView(QWidget* parent = nullptr);

    // Shows the signals from startTime to stopTime.
    void setData(QVector<Signal> signalList, double stopTime, double startTime = 0.0);
    void clear();
    void setPlaceholder(const QString& text);

    const QVector<Row>& rows() const { return rows_; }
    // Text of a row at time t: "0", "1", "Z", "X" or a hex value for a bus.
    QString valueText(const Row& row, double t) const;

    QSize sizeHint() const override { return {600, 240}; }

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    QRectF plotRect() const;
    double xOf(double t) const;
    void updateMinimumHeight();

    QVector<Signal> signals_;
    QVector<Row> rows_;
    double start_ = 0.0;
    double stop_ = 0.0;
    QString placeholder_;
    int cursorX_ = -1;
};

} // namespace simc::ui

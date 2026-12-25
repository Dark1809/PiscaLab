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

#include "simc/core/Analysis.h"

#include <QLineEdit>
#include <QSpinBox>
#include <QWidget>

#include <optional>

class QComboBox;
class QLabel;
class QStackedWidget;

namespace simc::ui {

// Line edit for a physical value: accepts "100m", "10 kHz", "4,7u", "1E-3"...
// and turns red while the text cannot be read. When the user leaves the
// field, the value is rewritten in the short form (10000 becomes 10 kΩ).
class ValueEdit : public QLineEdit {
    Q_OBJECT
public:
    ValueEdit(double value, QString unit, QWidget* parent = nullptr);
    std::optional<double> value() const;
    void setValue(double v);

signals:
    void valueEdited();

private:
    QString unit_;
    // What setValue() wrote: until the user edits it, value() is exact and
    // not the rounded number on screen.
    QString shown_;
    double exact_ = 0;
};

// Spin box for a whole number that also accepts "10k", "1M" and "1E6".
class CountEdit : public QSpinBox {
    Q_OBJECT
public:
    explicit CountEdit(QWidget* parent = nullptr);

protected:
    QValidator::State validate(QString& text, int& pos) const override;
    int valueFromText(const QString& text) const override;
    QString textFromValue(int value) const override;
};

// Analysis selector plus the settings of each analysis. For the transient
// the user gives the total time and how many samples they want; the step
// comes from those two.
class AnalysisPanel : public QWidget {
    Q_OBJECT
public:
    explicit AnalysisPanel(QWidget* parent = nullptr);

    // Empty when a field is invalid; `problem` then says which one.
    std::optional<Analysis> analysis(QString* problem = nullptr) const;
    AnalysisKind kind() const;
    // Transient with this total time and number of samples.
    void setTransient(double stop, int samples);
    // Sources that the DC sweep can vary (references such as "V1").
    void setSources(const QStringList& refs);

    // How digital parts are simulated (telas/Imagem 4). Rápido: event
    // driven, logic only. Preciso: everything in SPICE (XSPICE models).
    enum class DigitalMode { Fast, Accurate };
    DigitalMode digitalMode() const;
    void setDigitalMode(DigitalMode m);
    // The mode selector is shown only when the circuit has digital parts.
    void setHasDigital(bool has);
    // The computed step beside the fields; hidden where the row is short.
    void setHintsVisible(bool on);

    // Everything the user chose here: each open circuit has its own.
    struct State {
        int kind = 0, digital = 0;
        double tranStop = 0, acStart = 0, acStop = 0, dcStart = 0, dcStop = 0;
        int tranSamples = 0, acPoints = 0, dcPoints = 0;
        QString dcSource;
    };
    State state() const;
    // The sources of the circuit (setSources) come first.
    void setState(const State& s);

signals:
    // Another analysis was chosen: the panel got longer or shorter.
    void lengthChanged();

private:
    void updateHints();

    QComboBox* kindBox_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    // Transient
    ValueEdit* tranStop_ = nullptr;
    QSpinBox* tranSamples_ = nullptr;
    QLabel* tranHint_ = nullptr;
    QWidget* digitalBox_ = nullptr;
    QComboBox* digitalMode_ = nullptr;
    // AC
    ValueEdit* acStart_ = nullptr;
    ValueEdit* acStop_ = nullptr;
    QSpinBox* acPoints_ = nullptr;
    // DC sweep
    QComboBox* dcSource_ = nullptr;
    ValueEdit* dcStart_ = nullptr;
    ValueEdit* dcStop_ = nullptr;
    QSpinBox* dcPoints_ = nullptr;
    QLabel* dcHint_ = nullptr;
};

} // namespace simc::ui

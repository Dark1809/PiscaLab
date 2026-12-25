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

#include "WaveformView.h"

#include <QWidget>

class QButtonGroup;
class QComboBox;
class QGridLayout;
class QPushButton;

namespace simc::ui {

class Knob;

// Front panel of the oscilloscope (telas/Imagem 1), with rotary knobs like
// a bench instrument: volts (or amps) per division and position of each
// channel, time per division and trigger level; AC/DC coupling, trigger
// source and edge, Auto / Único and "Ajustar", which picks every scale
// from the signals. The cursor buttons show the measuring lines: two for
// time (vertical) and two for level (horizontal, on one channel).
class ScopePanel : public QWidget {
    Q_OBJECT
public:
    explicit ScopePanel(QWidget* parent = nullptr);

    // Rebuilds the channel rows. Units are "V" or "A".
    void setChannels(const QStringList& names, const QStringList& units, const QVector<QColor>& colors);
    QStringList channelNames() const { return names_; }

    WaveformView::ScopeSettings settings() const { return settings_; }
    void setSettings(const WaveformView::ScopeSettings& s);

    QPushButton* autosetButton() const { return autoset_; }
    QPushButton* timeCursorsButton() const { return timeCursors_; }
    QPushButton* levelCursorsButton() const { return levelCursors_; }
    void setTimeCursorsChecked(bool on);
    void setLevelCursorsChecked(bool on);
    // Knobs, in this order: per channel V/div then position, then time/div
    // and trigger level.
    Knob* perDivKnob(int channel) const { return perDiv_.value(channel); }
    Knob* positionKnob(int channel) const { return position_.value(channel); }
    Knob* timeKnob() const { return timePerDiv_; }
    Knob* delayKnob() const { return delay_; }
    Knob* levelKnob() const { return trigLevel_; }

signals:
    void settingsChanged();
    void autosetRequested();
    void timeCursorsToggled(bool on);
    void levelCursorsChanged(bool on, int channel);

private:
    void rebuild();
    void sync();
    double levelStep() const;

    WaveformView::ScopeSettings settings_;
    QStringList names_, units_;
    QVector<QColor> colors_;
    bool updating_ = false;

    QPushButton* autoset_ = nullptr;
    QButtonGroup* mode_ = nullptr;
    QGridLayout* rows_ = nullptr;
    QWidget* rowsHost_ = nullptr;
    QVector<Knob*> perDiv_;
    QVector<Knob*> position_;
    QVector<QPushButton*> coupling_;
    Knob* timePerDiv_ = nullptr;
    Knob* delay_ = nullptr;
    QComboBox* trigSource_ = nullptr;
    QPushButton* trigEdge_ = nullptr;
    Knob* trigLevel_ = nullptr;
    QPushButton* timeCursors_ = nullptr;
    QPushButton* levelCursors_ = nullptr;
    QComboBox* levelChannel_ = nullptr;
};

} // namespace simc::ui

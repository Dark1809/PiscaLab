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

#include "simc/instruments/SerialText.h"

#include <QStringDecoder>
#include <QWidget>

#include <map>
#include <memory>

class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTextDocument;
class QTimer;

namespace simc::ui {

class WaveformView;

// Serial monitor, under the drawing: what the program of a chip writes, a
// line to type for it, and a graph of the numbers it writes. The panel knows
// nothing of the simulation: MainWindow brings the text and takes what is typed.
class SerialPanel : public QWidget {
    Q_OBJECT
public:
    explicit SerialPanel(QWidget* parent = nullptr);

    // A run begins with these chips (references): the old text goes away.
    // `live`: what is typed reaches the program.
    void begin(const QStringList& chips, bool live);
    // The run is over: the text stays, and there is nobody to type for.
    void end();
    // No circuit, or another one.
    void reset();
    void receive(const QString& chip, double time, const std::string& bytes);

    QString chip() const; // the one on screen
    void showChip(const QString& reference);
    QString text() const; // of that chip
    bool hasText() const { return anyText_; }
    // Curves of that chip, brought up to date at once (they follow the
    // program a few times a second).
    WaveformView* graph();

    QLineEdit* input() const { return input_; }
    QComboBox* lineEnding() const { return ending_; }
    QPushButton* graphButton() const { return graphButton_; }
    QPushButton* pauseButton() const { return pause_; }
    QPushButton* clearButton() const { return clear_; }

signals:
    void typed(const QString& chip, const QByteArray& bytes);

protected:
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    struct Port {
        QTextDocument* document = nullptr;
        QStringDecoder decoder{QStringDecoder::Utf8};
        instruments::SerialFilter filter;
        instruments::SerialSeries series;
    };
    Port& port(const QString& chip);
    void showPort();
    void send();
    void clearShown();
    void drawGraph();
    void updateState();

    std::map<QString, std::unique_ptr<Port>> ports_;
    bool live_ = false, anyText_ = false, graphStale_ = false;
    QStringList history_; // what was typed, for the up and down keys
    int historyAt_ = 0;

    QComboBox* chips_ = nullptr;
    QPlainTextEdit* view_ = nullptr;
    QLineEdit* input_ = nullptr;
    QComboBox* ending_ = nullptr;
    QComboBox* span_ = nullptr;
    QPushButton* send_ = nullptr;
    QPushButton* graphButton_ = nullptr;
    QPushButton* pause_ = nullptr;
    QPushButton* clear_ = nullptr;
    WaveformView* graph_ = nullptr;
    QTimer* redraw_ = nullptr;
};

} // namespace simc::ui

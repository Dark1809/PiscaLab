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

#include "simc/pcb/Sketch.h"

#include <QObject>

#include <functional>
#include <optional>

namespace simc::ui {

class BoardView;
class EditorDocument;

// The outline of the board by typed commands, as in technical drawing
// programs: a letter starts one, then come points and measures, typed or
// clicked. Coordinates start at the lower left that the board had when the
// drawing began, y upwards, and angles turn against the clock.
class OutlineCommands : public QObject {
    Q_OBJECT
public:
    explicit OutlineCommands(BoardView* view, QObject* parent = nullptr);
    void setDocument(EditorDocument* doc);

    void run(const QString& text); // one line; empty = Enter alone
    void begin(const QString& command); // by a button: always the command, never an option
    QString active() const;             // the letters of the one in hand
    bool giveUp();                 // a measure that is asked for; false when none is
    QString prompt() const;        // what is wanted now
    QString help() const;          // how the command in hand works, if it is not by points
    // Coordinates as they are typed.
    QPointF typedAt(pcb::Pt p) const;

signals:
    void changed();                                // the prompt is another
    void said(const QString& text, bool problem);  // the answer

private:
    enum class Step { Idle, Pen, Center, Radius, Corner, Opposite, Fillet, Chamfer, From, To, Angle, Factor, MirrorFrom, MirrorTo, Erase, Trim, Extend, Pick };

    void go(Step step);
    void start(const QString& command);
    void take(pcb::Pt at);
    // Changes the figures in one step of the history, and ends the command.
    void finish(const QString& step, std::vector<pcb::Figure> after);
    void change(const QString& step, std::vector<pcb::Figure> after);
    std::vector<pcb::Figure> figures() const;
    // The corner nearest to a point, rounded or cut; the figure it is in, or -1.
    int cut(std::vector<pcb::Figure>& figures, pcb::Pt near) const;
    pcb::Figure circle(double radius) const;
    // The figures of the command, each corner put somewhere else.
    std::vector<pcb::Figure> moved(const std::function<void(pcb::BoardCorner&)>& to, bool onlyThem = false) const;
    std::vector<pcb::Figure> shifted(pcb::Pt by, bool onlyThem = false) const;
    std::vector<pcb::Figure> mirrored(pcb::Pt to, bool onlyThem = false) const;
    pcb::Pt middle() const;
    static QString tooSmall();
    QString state() const; // what the board is now
    std::optional<double> number(QString text) const;
    std::optional<pcb::Pt> point(const QString& text) const;
    std::optional<pcb::Pt> last() const;

    BoardView* view_;
    EditorDocument* doc_ = nullptr;
    Step step_ = Step::Idle;
    Step after_ = Step::Idle; // the one that waits for a figure to be picked
    int which_ = -1;          // the figure, or -1 for all
    bool busy_ = false;       // the tool is changed from here
    bool drawing_ = false;    // the view is at the outline
    pcb::Pt origin_;
    pcb::Pt held_;
    double fillet_ = 3, chamfer_ = 2; // millimetres, kept between commands
    QString before_;                  // repeated by Enter alone
};

} // namespace simc::ui

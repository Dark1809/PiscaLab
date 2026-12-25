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

#include "simc/core/Schematic.h"

#include <QObject>
#include <QUndoCommand>
#include <QUndoStack>

#include <functional>

namespace simc::ui {

// The open schematic plus its undo history. Every change goes through
// edit(), which records a before/after snapshot as one undo step.
class EditorDocument : public QObject {
    Q_OBJECT
public:
    explicit EditorDocument(QObject* parent = nullptr);

    const Schematic& schematic() const { return schematic_; }
    QUndoStack* undoStack() { return &undo_; }

    // Runs `fn` on a copy of the schematic and records it as one step
    // called `text` in the history. Nothing is recorded if `fn` returns false.
    bool edit(const QString& text, const std::function<bool(Schematic&)>& fn);

    // Changes made while the simulation runs (a switch flipped): applied
    // right away, without an undo step and without marking the file as
    // modified. restoreLive() puts back the drawing from before the run.
    bool applyLive(const std::function<bool(Schematic&)>& fn);
    void restoreLive(const Schematic& s) { set(s); }

    // Replaces the whole document (new/open). Clears the history.
    void reset(Schematic s, const QString& filePath = {});

    // Tells the open circuits apart, also between windows (copy and paste).
    const QString& id() const { return id_; }

    const QString& filePath() const { return filePath_; }
    void setFilePath(const QString& p) { filePath_ = p; }
    bool isModified() const { return !undo_.isClean(); }
    void markSaved() { undo_.setClean(); }

signals:
    void changed();

private:
    friend class SnapshotCommand;
    void set(const Schematic& s);

    Schematic schematic_;
    QUndoStack undo_;
    QString filePath_;
    QString id_;
};

} // namespace simc::ui

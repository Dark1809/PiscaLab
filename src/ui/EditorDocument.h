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

#include "simc/core/ChipMemory.h"
#include "simc/core/Schematic.h"
#include "simc/pcb/Board.h"

#include <QObject>
#include <QUndoCommand>
#include <QUndoStack>

#include <functional>
#include <map>
#include <memory>

namespace simc::ui {

// The open schematic plus its undo history. Every change goes through
// edit(), which records a before/after snapshot as one undo step.
class EditorDocument : public QObject {
    Q_OBJECT
public:
    explicit EditorDocument(QObject* parent = nullptr);

    const Schematic& schematic() const { return schematic_; }
    QUndoStack* undoStack() { return &undo_; }

    // The sheet in front, by its slot.
    int page() const { return page_; }
    void setPage(int slot);
    // What is on that sheet.
    const Schematic& pageDrawing() const { return onPage_ ? *onPage_ : schematic_; }
    // The circuit that Rodar simulates: that sheet and the ones linked to it.
    const Schematic& circuit() const { return circuit_ ? *circuit_ : schematic_; }
    // While it runs, circuit() stays the same whatever sheet is looked at.
    void holdCircuit(bool on);
    bool pageInCircuit() const { return schematic_.linked(page_, heldPage_ < 0 ? page_ : heldPage_); }

    // Runs `fn` on a copy of the schematic and records it as one step
    // called `text` in the history. Nothing is recorded if `fn` returns false.
    bool edit(const QString& text, const std::function<bool(Schematic&)>& fn);

    // During changed(): only the rectangles, the texts or the sheet are other
    // ones. The circuit is the same, and so the results are still good.
    bool circuitKept() const { return circuitKept_; }

    // Changes made while the simulation runs (a switch flipped): applied
    // right away, without an undo step and without marking the file as
    // modified. restoreLive() puts back the drawing from before the run.
    bool applyLive(const std::function<bool(Schematic&)>& fn);
    void restoreLive(const Schematic& s) { set(s); }

    // The printed circuit board of this circuit, saved in the same file. It
    // has a history of its own, so that undoing on the board never changes
    // the drawing behind the user's back.
    const pcb::Board& board() const { return board_; }
    QUndoStack* boardStack() { return &boardUndo_; }
    bool editBoard(const QString& text, const std::function<bool(pcb::Board&)>& fn);
    // Without a step in the history (the first time the board is opened).
    void setBoard(pcb::Board b);

    // What the programs wrote in the memory of the chips that lasts without
    // power, by part, saved in the same file. As on a real chip, undoing on
    // the drawing does not bring back what it had before.
    using Memories = std::map<int, ChipMemory>;
    const Memories& memories() const { return memories_; }
    const ChipMemory* memory(int partId) const;
    void setMemory(int partId, ChipMemory m);
    // Counts the circuits that this document has held (see reset()).
    int generation() const { return generation_; }

    // Replaces the whole document (new/open). Clears the history.
    void reset(Schematic s, const QString& filePath = {}, pcb::Board board = {}, Memories memories = {});

    // Tells the open circuits apart, also between windows (copy and paste).
    const QString& id() const { return id_; }

    const QString& filePath() const { return filePath_; }
    void setFilePath(const QString& p) { filePath_ = p; }
    bool isModified() const { return !undo_.isClean() || !boardUndo_.isClean() || memoryModified_; }
    void markSaved() {
        undo_.setClean();
        boardUndo_.setClean();
        memoryModified_ = false;
    }

signals:
    void changed();
    void pageChanged(); // another sheet in front; before changed()
    void boardChanged();
    void memoryChanged();

private:
    friend class SnapshotCommand;
    friend class BoardCommand;
    void set(const Schematic& s, bool circuitKept = false, int page = -1);
    void refreshPages();
    bool circuitKept_ = false;

    Schematic schematic_;
    int page_ = 0;
    int heldPage_ = -1;
    std::unique_ptr<Schematic> onPage_, circuit_; // null: the whole drawing
    QUndoStack undo_;
    pcb::Board board_;
    QUndoStack boardUndo_;
    QString filePath_;
    QString id_;
    Memories memories_;
    bool memoryModified_ = false;
    int generation_ = 0;
};

} // namespace simc::ui

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "EditorDocument.h"

#include "SchematicFile.h"

#include "simc/pcb/BoardShape.h"
#include "simc/pcb/Sketch.h"

#include <QUuid>

#include <algorithm>

namespace simc::ui {

namespace {
// Whether a change was only in what is not the circuit.
bool sameCircuit(const Schematic& a, const Schematic& b) {
    if (a.notes() == b.notes() && a.pages() == b.pages()) return false; // something else changed
    for (const auto& p : a.pages())
        for (const auto& q : a.pages())
            if (b.page(p.slot) && b.page(q.slot) && a.linked(p.slot, q.slot) != b.linked(p.slot, q.slot)) return false;
    if (a.parts().size() != b.parts().size() || a.wires().size() != b.wires().size()) return false;
    auto circuit = [](Schematic s) {
        s.setPages({});
        while (!s.notes().empty()) s.remove({ItemType::Note, s.notes().front().id});
        return SchematicFile::toJson(s);
    };
    return circuit(a) == circuit(b);
}
} // namespace

class SnapshotCommand : public QUndoCommand {
public:
    SnapshotCommand(EditorDocument* doc, const QString& text, Schematic before, Schematic after)
        : QUndoCommand(text), doc_(doc), before_(std::move(before)), after_(std::move(after)),
          circuitKept_(sameCircuit(before_, after_)), page_(doc->page()), newPage_(page_) {
        for (const auto& p : after_.pages())
            if (!before_.page(p.slot)) newPage_ = p.slot;
    }
    void redo() override { doc_->set(after_, circuitKept_, newPage_); }
    void undo() override { doc_->set(before_, circuitKept_, page_); }

private:
    EditorDocument* doc_;
    Schematic before_;
    Schematic after_;
    bool circuitKept_;
    int page_, newPage_; // what was in front, or the sheet that was made: the change is seen
};

class BoardCommand : public QUndoCommand {
public:
    BoardCommand(EditorDocument* doc, const QString& text, pcb::Board before, pcb::Board after)
        : QUndoCommand(text), doc_(doc), before_(std::move(before)), after_(std::move(after)) {}
    void redo() override { doc_->setBoard(after_); }
    void undo() override { doc_->setBoard(before_); }

private:
    EditorDocument* doc_;
    pcb::Board before_;
    pcb::Board after_;
};

EditorDocument::EditorDocument(QObject* parent) : QObject(parent) {
    undo_.setUndoLimit(500);
    boardUndo_.setUndoLimit(500);
    id_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
}

bool EditorDocument::edit(const QString& text, const std::function<bool(Schematic&)>& fn) {
    Schematic after = schematic_;
    if (!fn(after)) return false;
    undo_.push(new SnapshotCommand(this, text, schematic_, std::move(after)));
    return true;
}

bool EditorDocument::editBoard(const QString& text, const std::function<bool(pcb::Board&)>& fn) {
    pcb::Board after = board_;
    if (!fn(after)) return false;
    pcb::followParts(after);
    // The largest closed figure is the board, whatever was changed.
    if (!after.figures.empty()) pcb::setFigures(after, pcb::figuresOf(after));
    boardUndo_.push(new BoardCommand(this, text, board_, std::move(after)));
    return true;
}

void EditorDocument::setBoard(pcb::Board b) {
    board_ = std::move(b);
    emit boardChanged();
}

void EditorDocument::reset(Schematic s, const QString& filePath, pcb::Board board, Memories memories) {
    ++generation_;
    memories_ = std::move(memories);
    memoryModified_ = false;
    undo_.clear();
    boardUndo_.clear();
    board_ = std::move(board);
    filePath_ = filePath;
    heldPage_ = -1;
    set(s, false, s.pages().front().slot);
    emit boardChanged();
    undo_.setClean();
    boardUndo_.setClean();
}

const ChipMemory* EditorDocument::memory(int partId) const {
    const auto it = memories_.find(partId);
    return it == memories_.end() ? nullptr : &it->second;
}

void EditorDocument::setMemory(int partId, ChipMemory m) {
    const ChipMemory* before = memory(partId);
    if (before ? *before == m : m.empty()) return;
    if (m.empty()) memories_.erase(partId);
    else memories_[partId] = std::move(m);
    // A drawing that was never saved (an example) does not ask to be, just
    // because it ran.
    memoryModified_ |= !filePath_.isEmpty();
    emit memoryChanged();
}

bool EditorDocument::applyLive(const std::function<bool(Schematic&)>& fn) {
    if (!fn(schematic_)) return false;
    refreshPages();
    emit changed();
    return true;
}

void EditorDocument::refreshPages() {
    const auto& pages = schematic_.pages();
    if (pages.size() < 2) {
        onPage_.reset();
        circuit_.reset();
        return;
    }
    const int from = heldPage_ < 0 ? page_ : heldPage_;
    // Not a new object each time: who holds a reference sees the change.
    auto put = [](std::unique_ptr<Schematic>& to, Schematic s) {
        if (to) *to = std::move(s);
        else to = std::make_unique<Schematic>(std::move(s));
    };
    put(onPage_, schematic_.only({page_}));
    if (std::all_of(pages.begin(), pages.end(), [&](const auto& p) { return schematic_.linked(from, p.slot); })) circuit_.reset();
    else put(circuit_, schematic_.linkedWith(from));
}

void EditorDocument::setPage(int slot) {
    if (slot == page_ || !schematic_.page(slot)) return;
    page_ = slot;
    refreshPages();
    emit pageChanged();
}

void EditorDocument::holdCircuit(bool on) {
    heldPage_ = on ? page_ : -1;
    refreshPages();
}

void EditorDocument::set(const Schematic& s, bool circuitKept, int page) {
    // When the sheet in front is gone, the one that was beside it.
    int before = 0;
    const auto& old = schematic_.pages();
    for (std::size_t i = 0; i < old.size(); ++i)
        if (old[i].slot == page_) before = int(i);
    schematic_ = s;
    const int was = page_;
    if (page >= 0 && s.page(page)) page_ = page;
    if (!s.page(page_)) page_ = s.pages()[std::clamp(before, 0, int(s.pages().size()) - 1)].slot;
    refreshPages();
    circuitKept_ = circuitKept;
    if (page_ != was) emit pageChanged();
    emit changed();
    circuitKept_ = false;
}

} // namespace simc::ui

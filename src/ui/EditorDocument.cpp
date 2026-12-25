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

#include <QUuid>

namespace simc::ui {

class SnapshotCommand : public QUndoCommand {
public:
    SnapshotCommand(EditorDocument* doc, const QString& text, Schematic before, Schematic after)
        : QUndoCommand(text), doc_(doc), before_(std::move(before)), after_(std::move(after)) {}
    void redo() override { doc_->set(after_); }
    void undo() override { doc_->set(before_); }

private:
    EditorDocument* doc_;
    Schematic before_;
    Schematic after_;
};

EditorDocument::EditorDocument(QObject* parent) : QObject(parent) {
    undo_.setUndoLimit(500);
    id_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
}

bool EditorDocument::edit(const QString& text, const std::function<bool(Schematic&)>& fn) {
    Schematic after = schematic_;
    if (!fn(after)) return false;
    undo_.push(new SnapshotCommand(this, text, schematic_, std::move(after)));
    return true;
}

void EditorDocument::reset(Schematic s, const QString& filePath) {
    undo_.clear();
    filePath_ = filePath;
    set(s);
    undo_.setClean();
}

bool EditorDocument::applyLive(const std::function<bool(Schematic&)>& fn) {
    if (!fn(schematic_)) return false;
    emit changed();
    return true;
}

void EditorDocument::set(const Schematic& s) {
    schematic_ = s;
    emit changed();
}

} // namespace simc::ui

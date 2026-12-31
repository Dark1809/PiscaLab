// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "ProgramWatch.h"

#include <QFileInfo>

namespace simc::ui {

ProgramWatch::ProgramWatch(QObject* parent) : QObject(parent) {
    timer_.setInterval(kEvery);
    connect(&timer_, &QTimer::timeout, this, &ProgramWatch::check);
}

ProgramWatch::State ProgramWatch::look(const QString& file) {
    const QFileInfo info(file);
    return info.exists() ? State{info.lastModified(), info.size()} : State{};
}

void ProgramWatch::add(const QString& file, const QString& reference) {
    auto& w = files_[file];
    if (w.references.isEmpty()) w.used = w.seen = look(file);
    if (!w.references.contains(reference)) w.references << reference;
    timer_.start();
}

void ProgramWatch::clear() {
    timer_.stop();
    files_.clear();
}

void ProgramWatch::check() {
    QStringList references;
    for (auto it = files_.begin(); it != files_.end(); ++it) {
        Watched& w = it.value();
        const State now = look(it.key());
        const bool still = now == w.seen;
        w.seen = now;
        if (!still || now.size <= 0 || now == w.used) continue;
        w.used = now;
        references << w.references;
    }
    references.removeDuplicates();
    if (!references.isEmpty()) emit changed(references);
}

} // namespace simc::ui

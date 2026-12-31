// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "OwnFootprints.h"

#include "simc/pcb/KicadFootprint.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>

#include <algorithm>

namespace simc::ui {

QString OwnFootprints::standardFolder(const library::Paths& paths) {
    return QString::fromStdString((paths.userLibrary() / "encapsulamentos").string());
}

void OwnFootprints::setFolder(const QString& folder) {
    folder_ = folder;
    reload();
}

void OwnFootprints::reload() {
    ids_.clear();
    if (folder_.isEmpty()) return;
    for (const QFileInfo& i : QDir(folder_).entryInfoList({QStringLiteral("*.kicad_mod")}, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
        QFile file(i.filePath());
        if (!file.open(QIODevice::ReadOnly)) continue;
        auto r = pcb::readKicadFootprint(file.readAll().toStdString());
        if (!r) continue;
        if (r->footprint.name.empty()) r->footprint.name = i.completeBaseName().toStdString();
        const std::string id = pcb::registerFootprint(r->footprint);
        if (std::find(ids_.begin(), ids_.end(), id) == ids_.end()) ids_.push_back(id);
    }
}

QString OwnFootprints::save(const pcb::Footprint& f, QString* error) {
    auto fail = [&](const QString& path, const QString& why) {
        if (error) *error = tr("Não foi possível gravar em %1: %2.").arg(path, why);
        return QString();
    };
    if (folder_.isEmpty() || !QDir().mkpath(folder_)) return fail(folder_, tr("a pasta não pôde ser criada"));
    QString base;
    for (QChar c : QString::fromStdString(f.name)) base += c.isLetterOrNumber() || QStringLiteral(" -_.,()+").contains(c) ? c : QLatin1Char('_');
    base = base.trimmed().left(80);
    while (base.startsWith('.')) base.remove(0, 1);
    if (base.isEmpty()) base = QStringLiteral("encapsulamento");
    const QByteArray data = QByteArray::fromStdString(pcb::writeKicadFootprint(f));
    for (int n = 1;; ++n) {
        const QString path = QDir(folder_).filePath((n == 1 ? base : QStringLiteral("%1 (%2)").arg(base).arg(n)) + QStringLiteral(".kicad_mod"));
        if (QFile old(path); old.exists()) {
            if (old.open(QIODevice::ReadOnly) && old.readAll() == data) return path; // already there
            continue;
        }
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) return fail(path, file.errorString());
        reload();
        return path;
    }
}

} // namespace simc::ui

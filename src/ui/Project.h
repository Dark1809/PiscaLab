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

#include <QDateTime>
#include <QString>
#include <QVector>

namespace simc::ui {

// A project is a folder of the user with the circuit inside:
//   <folder>/<name>/<name>.simc
// Programs of microcontrollers, datasheets and notes can go in the same
// folder; the application never touches them.
struct Project {
    // Where new projects go: the last folder used, or Documentos/Circuitos.
    static QString defaultFolder();
    static void setDefaultFolder(const QString& folder);
    // "Projeto 1", or the first number that does not exist in `folder` yet.
    static QString suggestedName(const QString& folder);
    static QString filePath(const QString& folder, const QString& name);
    // Why a project cannot be created there ("" when it can).
    static QString problem(const QString& folder, const QString& name);
    // Creates the folder and the circuit. Never overwrites anything.
    static bool create(const QString& folder, const QString& name, const Schematic& s, QString* path, QString* error);
};

// The list of recently opened circuits. It only remembers where the files
// are: taking one out of the list does not touch the file.
class RecentProjects {
public:
    struct Entry {
        QString path;
        QDateTime opened;
    };
    static constexpr int kMax = 12;

    static QVector<Entry> list(); // most recent first
    static void add(const QString& path);
    static void remove(const QString& path);

private:
    static void write(const QVector<Entry>& entries);
};

} // namespace simc::ui

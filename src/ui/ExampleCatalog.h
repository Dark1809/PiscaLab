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

#include <QString>
#include <QVector>

#ifndef Q_MOC_RUN // the moc of Qt 6.2 cannot read this one
#include <filesystem>
#endif
#include <functional>

namespace simc::ui {

// One example circuit, as listed on the start screen, in the new project
// window and in the Arquivo menu. Add new examples to exampleCatalog() only.
struct ExampleInfo {
    QString id;
    QString title;
    QString description;
    std::function<Schematic()> build;
    bool live = false; // to press, turn and watch: opens in interactive mode
};

// `basicLibrary` is where the programs of the microcontroller examples are.
QVector<ExampleInfo> exampleCatalog(const std::filesystem::path& basicLibrary);

} // namespace simc::ui

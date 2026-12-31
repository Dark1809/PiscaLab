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

#include <QString>

#include <map>

namespace simc::ui {

// Reads and writes schematic files (.simc): plain, readable JSON.
// Format documented in docs/formato-esquema.md.
class SchematicFile {
public:
    using Memories = std::map<int, ChipMemory>; // by part, as in EditorDocument

    // The board goes in the same file, once the user has started one.
    static bool save(const Schematic& s, const QString& path, QString* error, const pcb::Board* board = nullptr,
                     const Memories* memories = nullptr);
    static bool load(Schematic& out, const QString& path, QString* error, pcb::Board* board = nullptr, Memories* memories = nullptr);

    static QByteArray toJson(const Schematic& s, const pcb::Board* board = nullptr, const Memories* memories = nullptr);
    static bool fromJson(const QByteArray& data, Schematic& out, QString* error, pcb::Board* board = nullptr,
                         Memories* memories = nullptr);
};

} // namespace simc::ui

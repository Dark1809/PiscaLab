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

namespace simc::ui {

// Reads and writes schematic files (.simc): plain, readable JSON.
// Format documented in docs/formato-esquema.md.
class SchematicFile {
public:
    static bool save(const Schematic& s, const QString& path, QString* error);
    static bool load(Schematic& out, const QString& path, QString* error);

    static QByteArray toJson(const Schematic& s);
    static bool fromJson(const QByteArray& data, Schematic& out, QString* error);
};

} // namespace simc::ui

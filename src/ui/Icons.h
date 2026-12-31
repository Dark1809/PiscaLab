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

#include <QIcon>
#include <QString>

namespace simc::ui {

// Simple line icons drawn in code (no image files, no third-party icon set):
// select, wire, label, move, rotate, mirror, delete, undo, redo, probe-v,
// probe-i, magnet, library, scope, meter, grip, flip-layout, folder, chip, home,
// bug, update, outline and outline-* (line, arc, rectangle, circle, scale,
// fillet, chamfer, corner, close).
QIcon lineIcon(const QString& name);

} // namespace simc::ui

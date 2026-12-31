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

#include "simc/pcb/Board.h"

#include <QJsonObject>

namespace simc::ui {

// The "placa" section of a .simc file. Positions and sizes are whole
// micrometres. Documented in docs/pcb.md.
class BoardFile {
public:
    static QJsonObject toJson(const pcb::Board& b);
    static pcb::Board fromJson(const QJsonObject& o);
};

} // namespace simc::ui

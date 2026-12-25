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

#include "simc/core/Diagnostics.h"

#include <QCoreApplication>
#include <QString>

namespace simc::ui {

// Translated, user-facing text for a core diagnostic. Every message says
// what is wrong and how to fix it.
class DiagnosticText {
    Q_DECLARE_TR_FUNCTIONS(DiagnosticText)
public:
    static QString describe(const Diagnostic& d);
};

} // namespace simc::ui

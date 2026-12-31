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

#include <QCoreApplication>

#include <string>

class QWidget;

namespace simc::ui {

class OwnFootprints;

class FootprintPicker {
    Q_DECLARE_TR_FUNCTIONS(FootprintPicker)
public:
    // Asks for any footprint, of the user or of the app. Empty: gave up.
    static std::string pick(QWidget* parent, const OwnFootprints& own, const std::string& current);
};

} // namespace simc::ui

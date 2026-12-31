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

#include "simc/library/Library.h"
#include "simc/pcb/Footprint.h"

#include <QCoreApplication>
#include <QString>

#include <string>
#include <vector>

namespace simc::ui {

// The footprints of the user: .kicad_mod files in one folder of theirs. Files
// are written only when they ask, and never over another one.
class OwnFootprints {
    Q_DECLARE_TR_FUNCTIONS(OwnFootprints)
public:
    // Inside the library of the user.
    static QString standardFolder(const library::Paths& paths);
    void setFolder(const QString& folder);
    const QString& folder() const { return folder_; }
    void reload();
    // Ids, in order of name.
    const std::vector<std::string>& ids() const { return ids_; }
    // Returns the path of the file, or empty and the reason.
    QString save(const pcb::Footprint& f, QString* error);

private:
    QString folder_;
    std::vector<std::string> ids_;
};

} // namespace simc::ui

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

#include "simc/core/Component.h"

#include <memory>
#include <string>
#include <vector>

namespace simc {

// Built-in component kinds (until the library of Phase 4 takes over).
// Each kind has a stable id used in files, and a reference prefix.
struct KindInfo {
    std::string id;     // "resistor", "vdc", "vpulse"...
    std::string prefix; // "R", "V", "GND"...
    std::string group;  // "passives", "sources"
};

class ComponentFactory {
public:
    static const std::vector<KindInfo>& kinds();
    static const KindInfo* info(const std::string& kindId);
    // A component with sensible default values, or nullptr if unknown.
    static std::unique_ptr<Component> create(const std::string& kindId, const std::string& reference);
};

} // namespace simc

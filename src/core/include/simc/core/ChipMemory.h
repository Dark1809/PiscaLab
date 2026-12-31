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

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace simc {

// What a program wrote in the memory of its chip that lasts without power:
// the EEPROM of an AVR, or the parts of the flash that are not the program.
struct ChipMemory {
    std::string chip;                                      // it only fits this one
    std::map<std::uint32_t, std::vector<std::uint8_t>> blocks; // by address

    bool empty() const { return blocks.empty(); }
    bool operator==(const ChipMemory& o) const { return chip == o.chip && blocks == o.blocks; }
};

} // namespace simc

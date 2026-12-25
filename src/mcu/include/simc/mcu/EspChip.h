// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// What differs between the chips of the ESP32 family for their simulator.
#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace simc::mcu {

struct EspChip {
    std::string id;      // ChipInfo::id
    std::string label;   // "ESP32-C3"
    std::string board;   // what to choose in the Arduino IDE for this chip
    int imageId;         // chip number in the header of a program
    std::size_t bootloaderAt; // where the bootloader starts in the flash
    int pins;            // GPIO0 .. GPIO<pins - 1>
    std::string program; // QEMU program and machine
    std::string machine;
    std::string rom;     // file in rom/ it needs
    std::string network; // value of -nic
};

const std::vector<EspChip>& espChips();
// The chip with this id, or nullptr.
const EspChip* espChip(const std::string& id);

} // namespace simc::mcu

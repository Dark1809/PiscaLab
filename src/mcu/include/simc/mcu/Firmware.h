// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The program of a chip, from the file the compiler makes: .hex or .elf, and
// also .bin for the STM32.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace simc::mcu {

struct Firmware {
    std::vector<std::uint8_t> flash;
    std::vector<std::uint8_t> eeprom; // only the .elf of an AVR brings it; may be empty
    // Low, high and extended, when the program says them (FUSES of avr-libc).
    std::vector<std::uint8_t> fuses;
};

enum class ChipFamily { Avr, Stm32 };

// The content of the file tells the format. `error`: what is wrong with it.
bool readFirmware(const std::string& path, Firmware& out, std::string& error, ChipFamily family = ChipFamily::Avr);

// The low fuse that the program of an AVR carries, or -1.
int programLowFuse(const std::string& path);

} // namespace simc::mcu

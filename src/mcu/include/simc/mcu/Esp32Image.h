// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Flash image of a chip of the ESP32 family from the files the usual tools write.
#pragma once
#include "simc/mcu/EspChip.h"

#include <cstdint>
#include <string>
#include <vector>

namespace simc::mcu {

// Fills `flash` with a whole flash memory (2, 4, 8 or 16 MB). `path` may be:
//   - the merged image ("sketch.ino.merged.bin"): bootloader, partition
//     table and program in one file;
//   - the program alone ("sketch.ino.bin", "firmware.bin"): the bootloader
//     and the partition table are taken from the files the Arduino IDE,
//     PlatformIO and ESP-IDF leave next to it;
//   - the .elf: only finds the .bin of the same build next to it.
// Returns false with the reason, and how to fix it, in `error`.
bool buildEsp32Flash(const EspChip& chip, const std::string& path, std::vector<uint8_t>& flash, std::string& error);

} // namespace simc::mcu

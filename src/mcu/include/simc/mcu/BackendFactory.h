// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Picks the simulator of a chip. The rest of the app only sees McuBackend.
#pragma once
#include "simc/mcu/McuBackend.h"

#include <memory>
#include <string>

namespace simc::mcu {

// The simulator of `chip` (ESP32 family: QEMU; the others: our own, src/avr) with
// `program` loaded, or nullptr with the reason in `error`. `kept`: what an
// earlier run left in the memory of the chip. `divideBy8`: the CKDIV8 fuse of
// an AVR, which starts with an eighth of `clock`.
std::unique_ptr<McuBackend> createBackend(const std::string& chip, double clock, const std::string& program,
                                          std::string& error, const ChipMemory* kept = nullptr, bool divideBy8 = false);

} // namespace simc::mcu

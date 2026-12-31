// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/AvrBackend.h"
#include "simc/mcu/QemuBackend.h"
#include "simc/mcu/Stm32Backend.h"

namespace simc::mcu {

std::unique_ptr<McuBackend> createBackend(const std::string& chip, double clock, const std::string& program,
                                          std::string& error, const ChipMemory* kept, bool divideBy8) {
    std::unique_ptr<McuBackend> backend;
    if (const EspChip* esp = espChip(chip)) backend = std::make_unique<QemuBackend>(*esp);
    else if (stm32::chip(chip)) backend = std::make_unique<Stm32Backend>(chip);
    else backend = std::make_unique<AvrBackend>(clock, chip, divideBy8);
    if (kept && kept->chip == chip) backend->setMemory(*kept);
    if (!backend->load(program, error)) return nullptr;
    return backend;
}

} // namespace simc::mcu

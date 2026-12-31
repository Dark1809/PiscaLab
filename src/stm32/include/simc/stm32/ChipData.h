// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// What makes one STM32 different from another, as data: memories, which
// peripherals there are and which pin each function uses.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace simc::stm32 {

struct ChipData {
    std::string id; // "stm32f103c8"
    std::uint32_t flashBytes = 64 * 1024, ramBytes = 20 * 1024;
    std::uint32_t pageBytes = 1024;      // smallest piece of flash that is erased
    std::uint32_t device = 0x20036410;   // DBGMCU_IDCODE
    std::vector<std::string> pins;       // the ones the package has: "PA0"
    std::vector<std::string> peripherals; // "TIM1", "USART3"...

    // A function on a pin. The chip may move it: it is there while the bits
    // `mask` of AFIO_MAPR are `value`.
    struct Route {
        const char* function; // "TIM2_CH1"
        const char* pin;      // "PA0"
        std::uint32_t mask, value;
    };
    std::vector<Route> routes;

    bool has(const std::string& peripheral) const;
};

const std::vector<ChipData>& chips();
const ChipData* chip(const std::string& id); // nullptr: not known

} // namespace simc::stm32

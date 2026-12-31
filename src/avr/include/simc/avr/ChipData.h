// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// What makes one AVR chip different from another, as data. The simulator
// (Machine.h) builds itself from it: a peripheral exists when its registers do.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace simc::avr {

struct ChipData {
    std::string id; // "atmega328p"
    std::uint32_t signature = 0;
    std::uint32_t ramStart = 0x100, ramEnd = 0x8FF, flashEnd = 0x7FFF, eepromEnd = 0x3FF;
    int vectorBytes = 4;                     // size of each interrupt vector
    std::map<std::string, int> registers;    // name -> data address
    std::map<std::string, int> bits;         // flag and enable bits that move from chip to chip
    std::map<std::string, int> vectors;      // name -> number
    // Function -> port pin: "OC1A" -> "PB1", "INT0" -> "PD2", "ADC0" -> "PC0".
    std::map<std::string, std::string> pins;

    enum class Core {
        Tiny,   // no hardware multiplier
        Mega,   // up to 128 KB
        Mega256 // program counter of more than 16 bits
    } core = Core::Mega;
    // Before the "modified I/O" of 2004: writing 1 to PINx does nothing, and
    // SBI/CBI read and write the whole register.
    bool classicIo = false;
    enum class Adc { None, Mega8, Mega328, MegaDiff, MegaOld, Tiny85, Tiny84 } adc = Adc::None;

    // Address of the first of these registers the chip has, or -1.
    int reg(std::initializer_list<const char*> names) const;
    int reg(const std::string& name) const;
    int bit(std::initializer_list<const char*> names) const;
    int bit(const std::string& name) const;
    int vector(const std::string& name) const;
    std::string pin(const std::string& function) const; // "" when it has none
};

const std::vector<ChipData>& chips();
const ChipData* chip(const std::string& id); // nullptr: not known

} // namespace simc::avr

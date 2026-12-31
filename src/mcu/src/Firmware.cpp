// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "simc/mcu/Firmware.h"

#include "simc/core/Text.h"

#include <algorithm>
#include <fstream>
#include <iterator>

namespace simc::mcu {
namespace {

struct Memory {
    std::uint32_t origin; // address of the flash
    size_t most;          // of the largest chip
    std::uint32_t machine; // number of the processor in an .elf
};
constexpr Memory kAvr{0, 256 * 1024, 83}; // the largest AVR the app offers is the ATmega2560
constexpr Memory kStm32{0x08000000, 2 * 1024 * 1024, 40};

std::string otherChip() { return translate("Core", "este programa foi compilado para outro tipo de chip."); }

bool readIntelHex(const std::string& path, const Memory& memory, std::vector<uint8_t>& out, std::string& error) {
    std::ifstream f(path);
    if (!f) { error = translate("Core", "Não consegui abrir o arquivo."); return false; }

    out.clear();
    std::string line;
    uint32_t base = 0;
    int n = 0;
    while (std::getline(f, line)) {
        ++n;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        auto fail = [&](const std::string& why) {
            error = fillText(translate("Core", "Linha %1: %2"), {std::to_string(n), why});
            return false;
        };
        if (line[0] != ':' || line.size() < 11 || line.size() % 2 != 1)
            return fail(translate("Core", "isso não parece Intel HEX."));
        if (line.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos)
            return fail(translate("Core", "caractere inválido."));

        std::vector<uint8_t> b;
        uint8_t sum = 0;
        for (size_t i = 1; i < line.size(); i += 2) {
            b.push_back(static_cast<uint8_t>(std::stoul(line.substr(i, 2), nullptr, 16)));
            sum += b.back();
        }
        if (b.size() != b[0] + 5u) return fail(translate("Core", "tamanho errado."));
        if (sum != 0) return fail(translate("Core", "checksum inválido."));

        const uint32_t addr = (b[1] << 8) | b[2];
        switch (b[3]) {
        case 0x00: {
            if (base + addr < memory.origin) return fail(otherChip());
            const size_t start = size_t(base) + addr - memory.origin, end = start + b[0];
            if (end > memory.most)
                return fail(translate("Core", "o programa é maior que a memória de qualquer chip."));
            if (out.size() < end) out.resize(end, 0xFF);
            std::copy(b.begin() + 4, b.begin() + 4 + b[0], out.begin() + start);
            break;
        }
        case 0x01:
            if (out.empty()) { error = translate("Core", "O .hex está vazio."); return false; }
            return true;
        case 0x02:
        case 0x04:
            if (b[0] != 2) return fail(translate("Core", "registro de endereço inválido."));
            base = uint32_t((b[4] << 8) | b[5]) << (b[3] == 0x02 ? 4 : 16);
            break;
        case 0x03:
        case 0x05: break;
        default: return fail(translate("Core", "tipo de registro desconhecido."));
        }
    }
    error = translate("Core", "O .hex está incompleto (sem registro de fim).");
    return false;
}

// ELF: a table of "program headers" says which bytes of the file go where.
// The STM32 has the flash at 0x08000000, and the rest is not kept. The AVR tools put the flash at 0, the RAM at 0x800000 and the EEPROM at
// 0x810000. The FUSES macro of avr-libc goes to 0x820000. The start values of the variables have a flash address too.
bool readElf(const std::string& path, const Memory& memory, Firmware& out, std::string& error) {
    std::ifstream f(path, std::ios::binary);
    const std::vector<char> raw((std::istreambuf_iterator<char>(f)), {});
    const auto number = [&](size_t at, int bytes) {
        std::uint32_t v = 0;
        for (int i = bytes; i-- > 0;) v = v << 8 | (at + size_t(i) < raw.size() ? std::uint8_t(raw[at + size_t(i)]) : 0u);
        return v;
    };
    constexpr std::uint32_t kLoad = 1, kEeprom = 0x810000, kRam = 0x800000, kFuses = 0x820000;
    const bool ours = raw.size() > 52 && raw[4] == 1 && raw[5] == 1; // 32 bits, low byte first
    out = {};
    if (ours && number(18, 2) != memory.machine) {
        error = fillText(translate("Core", "Não consegui usar o .elf: %1"), {otherChip()});
        return false;
    }
    const size_t table = number(28, 4), each = number(42, 2), count = number(44, 2);
    for (size_t i = 0; ours && i < count; ++i) {
        const size_t h = table + i * each;
        const size_t from = number(h + 4, 4), size = number(h + 16, 4);
        size_t to = number(h + 12, 4);
        if (number(h, 4) != kLoad || size == 0) continue;
        if (from + size > raw.size()) break; // cut short
        std::vector<std::uint8_t>* target = &out.flash;
        if (memory.origin) {
            if (to < memory.origin || to >= 2 * size_t(memory.origin)) continue; // RAM, option bytes...
            to -= memory.origin;
        } else if (to >= kEeprom && to < kEeprom + 0x10000) {
            target = &out.eeprom;
            to -= kEeprom;
        } else if (to == kFuses && size <= 3) {
            target = &out.fuses;
            to = 0;
        } else if (to >= kRam) {
            continue; // lock bits, signature...
        }
        if (to + size > memory.most) {
            error = translate("Core", "O programa é maior que a memória de qualquer chip.");
            return false;
        }
        if (target->size() < to + size) target->resize(to + size, 0xFF);
        std::copy_n(raw.begin() + long(from), size, target->begin() + long(to));
    }
    if (!out.flash.empty()) return true;
    error = translate("Core", "Não consegui ler o .elf.");
    return false;
}

} // namespace

bool readFirmware(const std::string& path, Firmware& out, std::string& error, ChipFamily family) {
    const Memory& memory = family == ChipFamily::Stm32 ? kStm32 : kAvr;
    char magic[4] = {};
    std::ifstream file(path, std::ios::binary);
    file.read(magic, 4);
    if (std::string(magic, 4) == "\x7f" "ELF") return readElf(path, memory, out, error);
    out.eeprom.clear();
    out.fuses.clear();
    // A .bin is the memory as it is, and only its size can be checked here.
    if (family == ChipFamily::Stm32 && file.gcount() == 4 && magic[0] != ':') {
        file.seekg(0);
        out.flash.assign(std::istreambuf_iterator<char>(file), {});
        if (out.flash.size() <= memory.most) return true;
        error = translate("Core", "O programa é maior que a memória de qualquer chip.");
        return false;
    }
    return readIntelHex(path, memory, out.flash, error);
}

int programLowFuse(const std::string& path) {
    Firmware f;
    std::string ignored;
    return !path.empty() && readFirmware(path, f, ignored) && !f.fuses.empty() ? f.fuses.front() : -1;
}

} // namespace simc::mcu

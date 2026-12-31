// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/mcu/Esp32Image.h"

#include "simc/core/Text.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace simc::mcu {
namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

constexpr size_t kTableAt = 0x8000;
constexpr size_t kMegabyte = 1024 * 1024;
constexpr uint8_t kImageMagic = 0xE9;

bool readFile(const fs::path& p, Bytes& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return !out.empty();
}

bool isTable(const Bytes& b, size_t at) { return b.size() >= at + 32 && b[at] == 0xAA && b[at + 1] == 0x50; }

// Name of the chip in an image header, for the error message.
std::string chipName(int id) {
    switch (id) {
    case 0: return "ESP32";
    case 2: return "ESP32-S2";
    case 5: return "ESP32-C3";
    case 9: return "ESP32-S3";
    case 12: return "ESP32-C2";
    case 13: return "ESP32-C6";
    case 16: return "ESP32-H2";
    case 18: return "ESP32-P4";
    case 23: return "ESP32-C5";
    default: return fillText(translate("Core", "outro chip (código %1)"), {std::to_string(id)});
    }
}

bool forThisChip(const EspChip& chip, const Bytes& image, size_t at, std::string& error) {
    if (image.size() < at + 24) return true;
    const int id = image[at + 12] | (image[at + 13] << 8);
    if (id == chip.imageId) return true;
    error = fillText(translate("Core", "o programa foi compilado para %1, mas esta peça é um %2; na IDE do Arduino escolha a "
                                         "placa \"%3\" e compile de novo"),
                     {chipName(id), chip.label, chip.board});
    for (const auto& c : espChips())
        if (c.imageId == id) error += fillText(translate("Core", ", ou troque a peça por uma de %1"), {c.label});
    return false;
}

// "sketch.ino.bin" -> "sketch.ino"
std::string withoutExtension(const fs::path& p) { return p.stem().string(); }

bool firstOf(const std::vector<fs::path>& candidates, Bytes& out) {
    return std::any_of(candidates.begin(), candidates.end(), [&](const fs::path& c) { return readFile(c, out); });
}

// Offset of the first program partition: "factory", or else ota_0.
size_t appOffset(const Bytes& table) {
    size_t ota = 0;
    for (size_t at = 0; at + 32 <= table.size() && table[at] == 0xAA && table[at + 1] == 0x50; at += 32) {
        const size_t offset = table[at + 4] | (table[at + 5] << 8) | (table[at + 6] << 16) | (size_t(table[at + 7]) << 24);
        if (table[at + 2] != 0) continue; // not a program
        if (table[at + 3] == 0x00) return offset;
        if (table[at + 3] == 0x10) ota = offset;
    }
    return ota ? ota : 0x10000;
}

bool pad(Bytes& flash, std::string& error) {
    // An image cut after the last byte is completed with erased flash.
    for (const size_t mb : {4, 8, 16})
        if (flash.size() <= mb * kMegabyte) {
            if (flash.size() != 2 * kMegabyte) flash.resize(mb * kMegabyte, 0xFF);
            return true;
        }
    error = translate("Core", "a imagem é maior que 16 MB");
    return false;
}

} // namespace

const std::vector<EspChip>& espChips() {
    // Without a Wi-Fi radio every program that turns it on would crash: the
    // ESP32 and the ESP32-C3 have one, closed inside QEMU (restrict=on) with
    // no way to the network of this computer. The program just does not find
    // its access point. The ESP32-S3 of QEMU has no radio.
    static const std::vector<EspChip> chips{
        {"esp32", "ESP32", "ESP32 Dev Module", 0, 0x1000, 40, "qemu-system-xtensa", "esp32-picsimlab",
         "esp32-v3-rom.bin", "user,restrict=on,model=esp32_wifi"},
        {"esp32c3", "ESP32-C3", "ESP32C3 Dev Module", 5, 0, 22, "qemu-system-riscv32", "esp32c3-picsimlab",
         "esp32c3-rom.bin", "user,restrict=on,model=esp32c3_wifi"},
        {"esp32s3", "ESP32-S3", "ESP32S3 Dev Module", 9, 0, 49, "qemu-system-xtensa", "esp32s3",
         "esp32s3_rev0_rom.bin", "none"},
    };
    return chips;
}

const EspChip* espChip(const std::string& id) {
    for (const auto& c : espChips())
        if (c.id == id) return &c;
    return nullptr;
}

bool buildEsp32Flash(const EspChip& chip, const std::string& path, Bytes& flash, std::string& error) {
    fs::path file(path);
    Bytes data;
    if (!readFile(file, data)) {
        error = translate("Core", "não consegui abrir o arquivo");
        return false;
    }
    if (data[0] == ':') {
        error = translate("Core", "isto é um .hex, formato dos AVR; o ESP32 usa o .bin (na IDE do Arduino: Sketch → Exportar binário compilado)");
        return false;
    }
    if (data.size() > 4 && data[0] == 0x7f && data[1] == 'E' && data[2] == 'L' && data[3] == 'F') {
        const fs::path base = file.parent_path() / withoutExtension(file);
        const fs::path merged = base.string() + ".merged.bin", plain = base.string() + ".bin";
        file = fs::exists(merged) ? merged : plain;
        if (!readFile(file, data)) {
            error = translate("Core", "o .elf sozinho não basta; escolha o .bin da mesma compilação");
            return false;
        }
    }

    // Merged image: bootloader (at 0x1000 on the ESP32, 0 on the others) and partition table at 0x8000.
    if (data.size() > kTableAt + 32 && data[chip.bootloaderAt] == kImageMagic && isTable(data, kTableAt)) {
        if (!forThisChip(chip, data, chip.bootloaderAt, error)) return false;
        flash = std::move(data);
        return pad(flash, error);
    }
    // A merged image of another chip: its bootloader is somewhere else.
    if (data.size() > kTableAt + 32 && isTable(data, kTableAt)) {
        const size_t at = data[0] == kImageMagic ? 0 : 0x1000;
        if (data[at] == kImageMagic && !forThisChip(chip, data, at, error)) return false;
    }
    if (data[0] != kImageMagic) {
        error = translate("Core", "o arquivo não parece um programa de ESP32; use o .bin (na IDE do Arduino: Sketch → Exportar binário compilado)");
        return false;
    }
    if (!forThisChip(chip, data, 0, error)) return false;

    // Program alone: the other two pieces of the same build.
    const fs::path dir = file.parent_path();
    const std::string base = (dir / withoutExtension(file)).string();
    Bytes boot, table;
    const bool haveBoot = firstOf({base + ".bootloader.bin", dir / "bootloader.bin", dir / "bootloader" / "bootloader.bin"}, boot);
    const bool haveTable = firstOf({base + ".partitions.bin", dir / "partitions.bin", dir / "partition-table.bin",
                                    dir / "partition_table" / "partition-table.bin"}, table);
    if (!haveBoot || !haveTable || !isTable(table, 0)) {
        error = haveBoot ? translate("Core", "falta o arquivo de partições ao lado do programa; escolha o arquivo que termina em "
                                       ".merged.bin, que já traz tudo")
                         : translate("Core", "falta o bootloader ao lado do programa; escolha o arquivo que termina em .merged.bin, "
                                       "que já traz tudo");
        return false;
    }
    const size_t app = appOffset(table);
    if (boot.size() > kTableAt - chip.bootloaderAt || app + data.size() > 16 * kMegabyte) {
        error = translate("Core", "o programa não cabe na memória do ESP32");
        return false;
    }
    flash.assign(std::max(app + data.size(), kTableAt + table.size()), 0xFF);
    std::copy(boot.begin(), boot.end(), flash.begin() + std::ptrdiff_t(chip.bootloaderAt));
    std::copy(table.begin(), table.end(), flash.begin() + kTableAt);
    std::copy(data.begin(), data.end(), flash.begin() + std::ptrdiff_t(app));
    return pad(flash, error);
}

std::vector<std::pair<size_t, size_t>> esp32DataAreas(const std::vector<uint8_t>& flash) {
    std::vector<std::pair<size_t, size_t>> areas;
    const auto word = [&](size_t at) { return size_t(flash[at]) | size_t(flash[at + 1]) << 8 | size_t(flash[at + 2]) << 16 | size_t(flash[at + 3]) << 24; };
    constexpr size_t kTableBytes = 0xC00;
    for (size_t at = kTableAt; at < kTableAt + kTableBytes && isTable(flash, at); at += 32) {
        const uint8_t type = flash[at + 2], subtype = flash[at + 3];
        constexpr uint8_t kData = 1, kOta = 0, kCoreDump = 3, kEfuse = 5;
        const size_t from = word(at + 4), to = from + word(at + 8);
        if (type == kData && subtype != kOta && subtype != kCoreDump && subtype != kEfuse && from % kEspSector == 0 && to <= flash.size())
            areas.push_back({from, to});
    }
    return areas;
}

} // namespace simc::mcu

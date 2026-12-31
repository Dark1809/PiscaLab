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

#include "simc/core/ChipMemory.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace simc {

// What is on the SD card of a project: 64 MB in sectors of 512 bytes. A new
// card comes with a partition in FAT16, as a small card from the shop. Only the
// sectors that differ from it take memory.
class CardDisk {
public:
    static constexpr std::uint32_t kSectors = 131072;
    static constexpr const char* kChip = "sdcard"; // ChipMemory::chip
    using Sector = std::array<std::uint8_t, 512>;

    CardDisk() = default;
    explicit CardDisk(const ChipMemory& kept);
    ChipMemory memory() const; // empty for a card that is still new

    Sector read(std::uint32_t sector) const;
    void write(std::uint32_t sector, const Sector& data);

    // --- the files on it ---
    struct File {
        std::string path; // "DADOS.TXT", "LOGS/1.CSV"
        std::uint32_t size = 0;
        int year = 1980, month = 1, day = 1, hour = 0, minute = 0;
    };
    // False when the program left something else there.
    bool readable() const { return volume().has_value(); }
    std::vector<File> files() const;
    std::optional<std::vector<std::uint8_t>> content(const std::string& path) const;
    // Puts a file in the root, in the place of one with the same name. The date
    // comes in `file`; its path should be a shortName(). False: no room.
    bool put(const File& file, const std::vector<std::uint8_t>& data);
    bool remove(const std::string& path);
    // The name as the card keeps it: 8 letters, a dot and 3, all capitals.
    static std::string shortName(const std::string& name);

private:
    struct Volume {
        std::uint32_t fat, root, data; // first sector of each
        std::uint32_t fatSize, rootEntries, perCluster, clusters;
        int copies;
    };
    struct Entry { // of a directory
        File file;
        std::uint32_t sector;
        int offset;
        std::uint16_t cluster;
        bool folder;
    };
    static Sector blank(std::uint32_t sector);
    std::optional<Volume> volume() const;
    std::uint32_t next(const Volume& v, std::uint32_t cluster) const;
    void link(const Volume& v, std::uint32_t cluster, std::uint16_t value);
    std::vector<std::uint32_t> chain(const Volume& v, std::uint32_t cluster) const;
    void list(const Volume& v, const std::vector<std::uint32_t>& sectors, const std::string& folder, int depth, std::vector<Entry>& out) const;
    std::vector<Entry> entries(const Volume& v) const;

    std::map<std::uint32_t, Sector> sectors_;
};

} // namespace simc

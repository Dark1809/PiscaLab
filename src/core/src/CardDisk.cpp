// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "simc/core/CardDisk.h"

#include <algorithm>

namespace simc {
namespace {

// The new card: one partition, two copies of the FAT, 512 entries in the root,
// clusters of 2 KB.
constexpr std::uint32_t kStart = 128, kFatSize = 128, kRootSectors = 32;
constexpr std::uint32_t kPartition = CardDisk::kSectors - kStart;

int get16(const CardDisk::Sector& s, int at) { return s[size_t(at)] | s[size_t(at) + 1] << 8; }
std::uint32_t get32(const CardDisk::Sector& s, int at) { return std::uint32_t(get16(s, at)) | std::uint32_t(get16(s, at + 2)) << 16; }
void put16(CardDisk::Sector& s, int at, std::uint32_t v) {
    s[size_t(at)] = std::uint8_t(v);
    s[size_t(at) + 1] = std::uint8_t(v >> 8);
}
void put32(CardDisk::Sector& s, int at, std::uint32_t v) {
    put16(s, at, v);
    put16(s, at + 2, v >> 16);
}
void putText(CardDisk::Sector& s, int at, const std::string& text) { std::copy(text.begin(), text.end(), s.begin() + at); }

// "DADOS.TXT" as the 11 letters of an entry.
std::string packed(const std::string& name) {
    const size_t dot = name.rfind('.');
    std::string base = name.substr(0, dot), end = dot == std::string::npos ? "" : name.substr(dot + 1);
    base.resize(8, ' ');
    end.resize(3, ' ');
    return base + end;
}

} // namespace

CardDisk::CardDisk(const ChipMemory& kept) {
    if (kept.chip != kChip) return;
    for (const auto& [at, bytes] : kept.blocks)
        for (size_t i = 0; at % 512 == 0 && i + 512 <= bytes.size(); i += 512) {
            const std::uint32_t sector = at / 512 + std::uint32_t(i / 512);
            if (sector >= kSectors) break;
            Sector s;
            std::copy_n(bytes.begin() + long(i), 512, s.begin());
            write(sector, s);
        }
}

ChipMemory CardDisk::memory() const {
    ChipMemory m;
    std::uint32_t following = kSectors; // the sector right after the last block
    std::vector<std::uint8_t>* block = nullptr;
    for (const auto& [sector, data] : sectors_) {
        if (!block || sector != following) block = &m.blocks[sector * 512];
        block->insert(block->end(), data.begin(), data.end());
        following = sector + 1;
    }
    if (!m.blocks.empty()) m.chip = kChip;
    return m;
}

CardDisk::Sector CardDisk::blank(std::uint32_t sector) {
    Sector s{};
    if (sector == 0) { // partition table
        const int at = 446;
        s[at + 1] = 0xFE, s[at + 2] = 0xFF, s[at + 3] = 0xFF; // no cylinders and heads
        s[at + 4] = 0x06; // FAT16
        s[at + 5] = 0xFE, s[at + 6] = 0xFF, s[at + 7] = 0xFF;
        put32(s, at + 8, kStart);
        put32(s, at + 12, kPartition);
        put16(s, 510, 0xAA55);
    } else if (sector == kStart) { // boot sector
        s[0] = 0xEB, s[1] = 0x3C, s[2] = 0x90;
        putText(s, 3, "PISCALAB");
        put16(s, 11, 512);
        s[13] = 4;       // sectors of a cluster
        put16(s, 14, 1); // reserved: this one
        s[16] = 2;       // copies of the FAT
        put16(s, 17, kRootSectors * 16);
        s[21] = 0xF8;
        put16(s, 22, kFatSize);
        put16(s, 24, 63);
        put16(s, 26, 255);
        put32(s, 28, kStart);
        put32(s, 32, kPartition);
        s[36] = 0x80;
        s[38] = 0x29;
        put32(s, 39, 0x20260101);
        putText(s, 43, "NO NAME    FAT16   ");
        put16(s, 510, 0xAA55);
    } else if (sector == kStart + 1 || sector == kStart + 1 + kFatSize) {
        put32(s, 0, 0xFFFFFFF8);
    }
    return s;
}

CardDisk::Sector CardDisk::read(std::uint32_t sector) const {
    const auto it = sectors_.find(sector);
    return it == sectors_.end() ? blank(sector) : it->second;
}

void CardDisk::write(std::uint32_t sector, const Sector& data) {
    if (sector >= kSectors) return;
    if (data == blank(sector)) sectors_.erase(sector);
    else sectors_[sector] = data;
}

std::optional<CardDisk::Volume> CardDisk::volume() const {
    // With a partition table, or the file system right at the beginning.
    for (const std::uint32_t start : {get32(read(0), 446 + 8), std::uint32_t(0)}) {
        if (start >= kSectors) continue;
        const Sector s = read(start);
        const std::uint32_t reserved = std::uint32_t(get16(s, 14)), fatSize = std::uint32_t(get16(s, 22)), entries = std::uint32_t(get16(s, 17));
        const std::uint32_t total = get16(s, 19) ? std::uint32_t(get16(s, 19)) : get32(s, 32);
        if (get16(s, 510) != 0xAA55 || get16(s, 11) != 512 || !s[13] || !s[16] || s[16] > 2 || !fatSize || !entries || total > kSectors - start) continue;
        Volume v{};
        v.fat = start + reserved;
        v.fatSize = fatSize;
        v.copies = s[16];
        v.root = v.fat + fatSize * s[16];
        v.rootEntries = entries;
        v.data = v.root + (entries + 15) / 16;
        v.perCluster = s[13];
        if (v.data >= start + total) continue;
        v.clusters = (start + total - v.data) / v.perCluster;
        if (v.clusters < 4085 || v.clusters >= 65525) continue; // FAT12 or FAT32
        return v;
    }
    return std::nullopt;
}

std::uint32_t CardDisk::next(const Volume& v, std::uint32_t cluster) const {
    if (cluster / 256 >= v.fatSize) return 0xFFFF;
    return std::uint32_t(get16(read(v.fat + cluster / 256), int(cluster % 256) * 2));
}

void CardDisk::link(const Volume& v, std::uint32_t cluster, std::uint16_t value) {
    for (int copy = 0; copy < v.copies; ++copy) {
        const std::uint32_t at = v.fat + std::uint32_t(copy) * v.fatSize + cluster / 256;
        Sector s = read(at);
        put16(s, int(cluster % 256) * 2, value);
        write(at, s);
    }
}

std::vector<std::uint32_t> CardDisk::chain(const Volume& v, std::uint32_t cluster) const {
    std::vector<std::uint32_t> out;
    // A broken chain may go round and round.
    while (cluster >= 2 && cluster < v.clusters + 2 && out.size() <= v.clusters) {
        out.push_back(cluster);
        cluster = next(v, cluster);
    }
    return out;
}

void CardDisk::list(const Volume& v, const std::vector<std::uint32_t>& sectors, const std::string& folder, int depth,
                    std::vector<Entry>& out) const {
    for (const std::uint32_t at : sectors) {
        const Sector s = read(at);
        for (int i = 0; i < 512; i += 32) {
            const std::uint8_t first = s[size_t(i)], kind = s[size_t(i) + 11];
            if (first == 0) return;
            if (first == 0xE5 || first == '.' || kind & 0x08) continue; // erased, the folder itself, a label or a long name
            Entry e;
            std::string name(s.begin() + i, s.begin() + i + 8), end(s.begin() + i + 8, s.begin() + i + 11);
            while (!name.empty() && name.back() == ' ') name.pop_back();
            while (!end.empty() && end.back() == ' ') end.pop_back();
            e.file.path = folder + name + (end.empty() ? "" : "." + end);
            for (char& c : e.file.path)
                if (c < ' ' || c > '~') c = '_';
            const int time = get16(s, i + 22), date = get16(s, i + 24);
            e.file.size = get32(s, i + 28);
            e.file.year = 1980 + (date >> 9);
            e.file.month = date >> 5 & 15;
            e.file.day = date & 31;
            e.file.hour = time >> 11;
            e.file.minute = time >> 5 & 63;
            e.sector = at;
            e.offset = i;
            e.cluster = std::uint16_t(get16(s, i + 26));
            e.folder = kind & 0x10;
            out.push_back(e);
            if (!e.folder || depth >= 8 || out.size() > 4096) continue;
            std::vector<std::uint32_t> inside;
            for (const std::uint32_t c : chain(v, e.cluster))
                for (std::uint32_t k = 0; k < v.perCluster; ++k) inside.push_back(v.data + (c - 2) * v.perCluster + k);
            list(v, inside, e.file.path + "/", depth + 1, out);
        }
    }
}

std::vector<CardDisk::Entry> CardDisk::entries(const Volume& v) const {
    std::vector<std::uint32_t> root;
    for (std::uint32_t i = v.root; i < v.data; ++i) root.push_back(i);
    std::vector<Entry> out;
    list(v, root, "", 0, out);
    return out;
}

std::vector<CardDisk::File> CardDisk::files() const {
    std::vector<File> out;
    if (const auto v = volume())
        for (const Entry& e : entries(*v))
            if (!e.folder) out.push_back(e.file);
    return out;
}

std::optional<std::vector<std::uint8_t>> CardDisk::content(const std::string& path) const {
    const auto v = volume();
    if (!v) return std::nullopt;
    for (const Entry& e : entries(*v)) {
        if (e.folder || e.file.path != path) continue;
        std::vector<std::uint8_t> out;
        for (const std::uint32_t c : chain(*v, e.cluster))
            for (std::uint32_t k = 0; k < v->perCluster && out.size() < e.file.size; ++k) {
                const Sector s = read(v->data + (c - 2) * v->perCluster + k);
                out.insert(out.end(), s.begin(), s.begin() + long(std::min<size_t>(512, e.file.size - out.size())));
            }
        return out;
    }
    return std::nullopt;
}

bool CardDisk::remove(const std::string& path) {
    const auto v = volume();
    if (!v) return false;
    for (const Entry& e : entries(*v)) {
        if (e.folder || e.file.path != path) continue;
        for (const std::uint32_t c : chain(*v, e.cluster)) link(*v, c, 0);
        Sector s = read(e.sector);
        s[size_t(e.offset)] = 0xE5;
        write(e.sector, s);
        return true;
    }
    return false;
}

bool CardDisk::put(const File& file, const std::vector<std::uint8_t>& data) {
    const auto v = volume();
    if (!v) return false;
    const CardDisk before = *this;
    remove(file.path);
    // A free entry in the root.
    std::uint32_t at = 0;
    int offset = -1;
    for (std::uint32_t i = v->root; i < v->data && offset < 0; ++i) {
        const Sector s = read(i);
        for (int k = 0; k < 512 && offset < 0; k += 32)
            if (s[size_t(k)] == 0 || s[size_t(k)] == 0xE5) at = i, offset = k;
    }
    const std::uint32_t bytes = v->perCluster * 512, needed = std::uint32_t((data.size() + bytes - 1) / bytes);
    std::vector<std::uint32_t> free;
    for (std::uint32_t c = 2; c < v->clusters + 2 && free.size() < needed; ++c)
        if (next(*v, c) == 0) free.push_back(c);
    if (offset < 0 || free.size() < needed) {
        *this = before;
        return false;
    }
    for (size_t i = 0; i < free.size(); ++i) {
        link(*v, free[i], std::uint16_t(i + 1 < free.size() ? free[i + 1] : 0xFFFF));
        for (std::uint32_t k = 0; k < v->perCluster; ++k) {
            Sector s{};
            const size_t from = i * bytes + k * 512;
            if (from < data.size()) std::copy_n(data.begin() + long(from), std::min<size_t>(512, data.size() - from), s.begin());
            write(v->data + (free[i] - 2) * v->perCluster + k, s);
        }
    }
    Sector s = read(at);
    std::fill_n(s.begin() + offset, 32, std::uint8_t(0));
    putText(s, offset, packed(file.path));
    s[size_t(offset) + 11] = 0x20;
    const int time = file.hour << 11 | file.minute << 5, date = std::max(0, file.year - 1980) << 9 | file.month << 5 | file.day;
    put16(s, offset + 14, std::uint32_t(time));
    put16(s, offset + 16, std::uint32_t(date));
    put16(s, offset + 18, std::uint32_t(date));
    put16(s, offset + 22, std::uint32_t(time));
    put16(s, offset + 24, std::uint32_t(date));
    put16(s, offset + 26, free.empty() ? 0 : free[0]);
    put32(s, offset + 28, std::uint32_t(data.size()));
    write(at, s);
    return true;
}

std::string CardDisk::shortName(const std::string& name) {
    const size_t dot = name.rfind('.');
    const auto clean = [](const std::string& text, size_t most) {
        std::string out;
        for (const char c : text) {
            if (out.size() == most) break;
            if (c >= 'a' && c <= 'z') out += char(c - 32);
            else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') out += c;
            else if ((c & 0xC0) != 0x80 && c != ' ' && c != '.') out += '_'; // one for each letter with an accent
        }
        return out;
    };
    std::string base = clean(name.substr(0, dot), 8);
    const std::string end = dot == std::string::npos ? "" : clean(name.substr(dot + 1), 3);
    if (base.empty()) base = "ARQUIVO";
    return end.empty() ? base : base + "." + end;
}

} // namespace simc

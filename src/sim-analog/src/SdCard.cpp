// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "simc/sim/SdCard.h"

#include <algorithm>
#include <utility>

namespace simc {
namespace {

// The specification only gives the most a card may take (100 ms to find a
// block and 250 ms to write it). These are of a card that is quick, but not
// immediate: the program has to wait for it.
constexpr double kStartTime = 20e-3, kReadTime = 0.3e-3, kWriteTime = 1.5e-3;

std::uint8_t crc7(const std::uint8_t* data, size_t size) {
    int crc = 0;
    for (size_t i = 0; i < size; ++i)
        for (int bit = 7; bit >= 0; --bit) {
            crc = crc << 1 | (data[i] >> bit & 1);
            if (crc & 0x80) crc ^= 0x89;
        }
    for (int i = 0; i < 7; ++i) {
        crc <<= 1;
        if (crc & 0x80) crc ^= 0x89;
    }
    return std::uint8_t(crc << 1 | 1);
}

std::uint16_t crc16(const std::uint8_t* data, size_t size) {
    int crc = 0;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i] << 8;
        for (int bit = 0; bit < 8; ++bit) crc = crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1;
    }
    return std::uint16_t(crc);
}

enum R1 : std::uint8_t { Illegal = 0x04, BadCrc = 0x08, BadAddress = 0x20, BadParameter = 0x40 };

} // namespace

void SdCard::supply(double volts) {
    const bool on = volts >= (powered_ ? kMinSupply - 0.2 : kMinSupply);
    if (on == powered_) return;
    powered_ = on;
    spi_ = app_ = checks_ = many_ = false;
    idle_ = true;
    readyAt_ = busyUntil_ = -1;
    out_.clear();
    in_.clear();
    mode_ = Mode::Command;
    reading_.reset();
}

void SdCard::released() {
    // A command starts again; a block being read waits for its CMD12.
    if (mode_ == Mode::Command) in_.clear();
}

std::uint8_t SdCard::offer() {
    if (!powered_) return 0xFF;
    if (out_.empty() && reading_ && clock_() >= readAt_) {
        if (*reading_ >= CardDisk::kSectors) {
            out_.push_back(0x08); // out of range
            reading_.reset();
        } else {
            const auto s = disk_.read(*reading_);
            packet(s.data(), s.size());
            if (many_) ++*reading_, readAt_ = clock_();
            else reading_.reset();
        }
    }
    if (!out_.empty()) {
        const std::uint8_t b = out_.front();
        out_.pop_front();
        return b;
    }
    return clock_() < busyUntil_ ? 0x00 : 0xFF;
}

void SdCard::take(std::uint8_t byte) {
    if (!powered_ || clock_() < busyUntil_) return;
    if (mode_ == Mode::Token) {
        if (byte == (many_ ? 0xFC : 0xFE)) {
            mode_ = Mode::Block;
            in_.clear();
        } else if (many_ && byte == 0xFD) {
            mode_ = Mode::Command;
            many_ = false;
            in_.clear();
            out_.push_back(0xFF);
            busyUntil_ = clock_() + kWriteTime;
        } else if ((byte & 0xC0) == 0x40) { // the program gave up
            mode_ = Mode::Command;
            many_ = false;
            in_.assign(1, byte);
        }
        return;
    }
    if (in_.empty() && mode_ == Mode::Command && (byte & 0xC0) != 0x40) return;
    in_.push_back(byte);
    if (mode_ == Mode::Block) {
        if (in_.size() == 514) received();
        return;
    }
    if (in_.size() < 6) return;
    const std::uint32_t argument = std::uint32_t(in_[1]) << 24 | std::uint32_t(in_[2]) << 16 | std::uint32_t(in_[3]) << 8 | in_[4];
    const int number = in_[0] & 0x3F;
    const bool good = crc7(in_.data(), 5) == in_[5];
    in_.clear();
    if (!spi_ && !(number == 0 && good)) return; // still in the other mode, on other wires
    if (!good && (checks_ || number == 0 || number == 8)) {
        app_ = false;
        answer(std::uint8_t(state() | BadCrc));
        return;
    }
    command(number, argument);
}

void SdCard::received() {
    const std::uint16_t sum = std::uint16_t(in_[512] << 8 | in_[513]);
    mode_ = many_ ? Mode::Token : Mode::Command;
    if (checks_ && crc16(in_.data(), 512) != sum) {
        out_.push_back(0x0B);
    } else if (writing_ >= CardDisk::kSectors) {
        out_.push_back(0x0D);
    } else {
        CardDisk::Sector s;
        std::copy_n(in_.begin(), 512, s.begin());
        disk_.write(writing_++, s);
        ++written_;
        out_.push_back(0x05); // accepted
        busyUntil_ = clock_() + kWriteTime;
    }
    in_.clear();
}

void SdCard::answer(std::uint8_t r1, std::initializer_list<std::uint8_t> more) {
    out_.push_back(0xFF); // it takes a byte to think
    out_.push_back(r1);
    out_.insert(out_.end(), more);
}

void SdCard::packet(const std::uint8_t* data, std::size_t size) {
    out_.push_back(0xFE);
    out_.insert(out_.end(), data, data + size);
    const std::uint16_t sum = crc16(data, size);
    out_.push_back(std::uint8_t(sum >> 8));
    out_.push_back(std::uint8_t(sum));
}

// The address of a block comes in bytes. Nothing, and the error said, when it
// is not one of this card.
std::optional<std::uint32_t> SdCard::sectorAt(std::uint32_t address) {
    if (address % 512 == 0 && address / 512 < CardDisk::kSectors) return address / 512;
    answer(address % 512 ? BadAddress : BadParameter);
    return std::nullopt;
}

void SdCard::command(int number, std::uint32_t argument) {
    const bool app = std::exchange(app_, false);
    out_.clear();
    if (number != 13) reading_.reset();
    if (number == 0) {
        spi_ = idle_ = true;
        checks_ = many_ = false;
        readyAt_ = -1;
        answer(state());
        return;
    }
    const std::uint8_t now = state();
    // Starting: ACMD41, or CMD1 of the old cards.
    if (number == 1 || (app && number == 41)) {
        if (readyAt_ < 0) readyAt_ = clock_() + kStartTime;
        if (clock_() >= readyAt_) idle_ = false;
        answer(state());
        return;
    }
    switch (number) {
    case 8:
        if ((argument >> 8 & 15) == 1) answer(now, {0, 0, 1, std::uint8_t(argument)});
        else answer(now, {0, 0, 0, std::uint8_t(argument)});
        return;
    case 55: app_ = true; answer(now); return;
    case 58: answer(now, {std::uint8_t(idle_ ? 0x00 : 0x80), 0xFF, 0x80, 0x00}); return; // 2.7 to 3.6 V
    case 59: checks_ = argument & 1; answer(now); return;
    default: break;
    }
    if (idle_) {
        answer(std::uint8_t(now | Illegal));
        return;
    }
    if (app && number == 13) { // status of the card
        const std::array<std::uint8_t, 64> none{};
        answer(0, {0, 0xFF});
        packet(none.data(), none.size());
        return;
    }
    if (app && number == 22) { // blocks written without an error
        const std::array<std::uint8_t, 4> n{std::uint8_t(written_ >> 24), std::uint8_t(written_ >> 16), std::uint8_t(written_ >> 8), std::uint8_t(written_)};
        answer(0, {0xFF});
        packet(n.data(), n.size());
        return;
    }
    if (app && number == 51) { // version 2 of the specification, 1 and 4 wires
        const std::array<std::uint8_t, 8> scr{0x02, 0x05};
        answer(0, {0xFF});
        packet(scr.data(), scr.size());
        return;
    }
    switch (number) {
    case 9: { // 256 x 512 blocks of 512 bytes, 25 MHz, erases by block
        std::array<std::uint8_t, 16> csd{0x00, 0x26, 0x00, 0x32, 0x5B, 0x59, 0x80, 0x3F, 0xED, 0xB7, 0xFF, 0x80, 0x16, 0x40, 0x00, 0};
        csd[15] = crc7(csd.data(), 15);
        answer(0, {0xFF});
        packet(csd.data(), csd.size());
        break;
    }
    case 10: { // no manufacturer; "SIM64", 1.0, serial number 1, January 2026
        std::array<std::uint8_t, 16> cid{0x00, 'P', 'L', 'S', 'I', 'M', '6', '4', 0x10, 0, 0, 0, 1, 0x01, 0xA1, 0};
        cid[15] = crc7(cid.data(), 15);
        answer(0, {0xFF});
        packet(cid.data(), cid.size());
        break;
    }
    case 12:
        many_ = false;
        answer(0);
        break;
    case 13: answer(0, {0}); break;
    case 16: answer(argument == 512 ? 0 : BadParameter); break;
    case 17:
    case 18:
        many_ = number == 18;
        if (const auto s = sectorAt(argument)) {
            answer(0);
            reading_ = s;
            readAt_ = clock_() + kReadTime;
        }
        break;
    case 24:
    case 25:
        many_ = number == 25;
        if (const auto s = sectorAt(argument)) {
            answer(0);
            writing_ = *s;
            written_ = 0;
            mode_ = Mode::Token;
        }
        break;
    case 32:
    case 33:
        if (const auto s = sectorAt(argument)) {
            (number == 32 ? eraseFrom_ : eraseTo_) = *s;
            answer(0);
        }
        break;
    case 38:
        for (std::uint32_t s = eraseFrom_; s <= eraseTo_; ++s) disk_.write(s, {});
        answer(0);
        busyUntil_ = clock_() + kWriteTime;
        break;
    case 23:
    case 42:
        answer(app ? 0 : Illegal); // blocks to erase first, and the pull-up of CS
        break;
    default: answer(Illegal); break;
    }
}

} // namespace simc

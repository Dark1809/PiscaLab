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

#include "simc/core/CardDisk.h"
#include "simc/mcu/McuBackend.h"

#include <deque>
#include <functional>
#include <optional>

namespace simc {

// An SD card in the SPI mode (SD Physical Layer Simplified Specification,
// chapter 7): 64 MB, standard capacity. `clock` tells the time of the
// simulation when the program talks to it.
class SdCard final : public mcu::SpiResponder {
public:
    explicit SdCard(std::function<double()> clock) : clock_(std::move(clock)) {}

    void supply(double volts);
    void chipSelect(bool low) { low_ = low; } // by the voltage of the wire
    bool powered() const { return powered_; }
    static constexpr double kMinSupply = 3.0; // of the module, that brings the regulator
    bool heard() const { return spi_; } // a program started it

    ChipMemory memory() const { return disk_.memory(); }
    void setMemory(const ChipMemory& m) { disk_ = CardDisk(m); }

    bool selected() const override { return low_; }
    std::uint8_t offer() override;
    void take(std::uint8_t byte) override;
    void released() override;

private:
    void command(int number, std::uint32_t argument);
    void answer(std::uint8_t r1, std::initializer_list<std::uint8_t> more = {});
    void packet(const std::uint8_t* data, std::size_t size); // token, data and CRC
    std::optional<std::uint32_t> sectorAt(std::uint32_t address);
    void received(); // a whole block to write
    std::uint8_t state() const { return idle_ ? 1 : 0; }

    std::function<double()> clock_;
    CardDisk disk_;
    bool powered_ = false, low_ = false;
    bool spi_ = false, idle_ = true, app_ = false, checks_ = false;
    double readyAt_ = -1;   // the end of its own start
    double busyUntil_ = -1; // writing
    std::deque<std::uint8_t> out_;
    std::vector<std::uint8_t> in_; // a command, or a block, on its way
    enum class Mode { Command, Token, Block } mode_ = Mode::Command;
    bool many_ = false;                  // blocks one after the other
    std::optional<std::uint32_t> reading_; // sector to send next
    double readAt_ = 0;
    std::uint32_t writing_ = 0, written_ = 0, eraseFrom_ = 0, eraseTo_ = 0;
};

} // namespace simc

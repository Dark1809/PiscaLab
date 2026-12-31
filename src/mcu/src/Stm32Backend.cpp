// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/mcu/Stm32Backend.h"

#include "simc/core/Text.h"
#include "simc/mcu/Firmware.h"

#include <algorithm>

namespace simc::mcu {
namespace {

// A program for the STM32 begins with two addresses: the top of its stack, in
// the RAM, and its first instruction, in the flash. Says what is wrong with
// them, or nothing.
std::string wrongStart(const std::vector<std::uint8_t>& flash, const stm32::ChipData& chip, const std::string& name) {
    const auto word = [&](size_t at) {
        std::uint32_t v = 0;
        for (size_t i = 4; i-- > 0;) v = v << 8 | (at + i < flash.size() ? flash[at + i] : 0xFFu);
        return v;
    };
    constexpr std::uint32_t kFlash = 0x08000000, kRam = 0x20000000;
    const std::uint32_t stack = word(0), first = word(4);
    const bool inRam = stack > kRam && stack <= kRam + 0x100000, inFlash = first >= kFlash && first < kFlash + 0x200000;
    if (stack == 0xFFFFFFFF || (inRam && inFlash && first > kFlash + flash.size()))
        return translate("Core", "O programa não está no começo da memória: ele foi compilado para trabalhar com um bootloader. "
                                 "Compile de novo sem bootloader (endereço 0x08000000).");
    if (!inRam || !inFlash || !(first & 1))
        return fillText(translate("Core", "Este arquivo não é um programa para o %1. Confira se o projeto foi compilado para esse chip."), {name});
    if (stack > kRam + chip.ramBytes)
        return fillText(translate("Core", "O programa usa mais memória RAM do que os %1 KB do %2. Confira o chip escolhido no projeto."),
                        {std::to_string(chip.ramBytes / 1024), name});
    return {};
}

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; });
    return s;
}

} // namespace

Stm32Backend::Stm32Backend(std::string chip) : chip_(std::move(chip)) {}
Stm32Backend::~Stm32Backend() = default;

bool Stm32Backend::load(const std::string& path, std::string& error) {
    machine_.reset();
    const std::string name = upper(chip_);
    const stm32::ChipData* chip = stm32::chip(chip_);
    if (!chip) {
        error = fillText(translate("Core", "O simulador de STM32 não conhece o %1."), {name});
        return false;
    }
    Firmware program;
    if (!readFirmware(path, program, error, ChipFamily::Stm32)) return false;
    if (program.flash.size() > chip->flashBytes) {
        error = fillText(translate("Core", "O programa (%1 KB) não cabe nos %2 KB de memória do %3."),
                         {std::to_string(program.flash.size() / 1024 + 1), std::to_string(chip->flashBytes / 1024), name});
        return false;
    }
    error = wrongStart(program.flash, *chip, name);
    if (!error.empty()) return false;
    flash_ = std::move(program.flash);
    programBytes_ = flash_.size();
    for (const auto& [at, bytes] : kept_.blocks) {
        // The program may have grown over a page that an older one used.
        if (at < programBytes_ || at + bytes.size() > chip->flashBytes) continue;
        if (flash_.size() < at + bytes.size()) flash_.resize(at + bytes.size(), 0xFF);
        std::copy(bytes.begin(), bytes.end(), flash_.begin() + long(at));
    }
    start();
    return true;
}

ChipMemory Stm32Backend::memory() const {
    if (!machine_) return kept_;
    ChipMemory out;
    const auto& flash = machine_->cpu().flash();
    const size_t page = machine_->chip().pageBytes;
    for (size_t at = (programBytes_ + page - 1) / page * page; at + page <= flash.size(); at += page) {
        const auto from = flash.begin() + long(at), to = from + long(page);
        if (std::any_of(from, to, [](std::uint8_t b) { return b != 0xFF; })) out.blocks[std::uint32_t(at)] = {from, to};
    }
    if (!out.empty()) out.chip = chip_;
    return out;
}

void Stm32Backend::reset() {
    if (!machine_) return;
    flash_ = machine_->cpu().flash();
    start();
}

void Stm32Backend::start() {
    machine_ = std::make_unique<stm32::Machine>(*stm32::chip(chip_));
    stm32::Machine& m = *machine_;
    exists_ = {};
    for (const auto& name : m.chip().pins)
        if (const stm32::PinRef p = stm32::Machine::parsePin(name)) exists_[size_t(p.port)] |= p.mask();
    m.loadFlash(flash_);
    m.twi = this;
    m.onDrive = [this](int) { followWires(); };
    m.onOutput = [this](int port, std::uint16_t pins) { moved(port, pins); };
    // The monitor shows all the serial ports: which one a program uses
    // depends on the board it was written for.
    m.onSerial = [this](int, std::uint8_t byte) { serialOut(byte); };
    m.nextSerial = [this](int usart, std::uint8_t& byte) { return serialIn(usart, byte); };
    target_ = 0;
    restart();
}

bool Stm32Backend::advance(double seconds) {
    target_ += seconds;
    return machine_->run(target_);
}

PortBackend::Port Stm32Backend::port(int index) const {
    if (index >= stm32::Machine::kPorts) return {};
    const stm32::PortState& s = machine_->port(index);
    return {exists_[size_t(index)], s.out, s.drive, s.pullup, s.pulldown, 0};
}

void Stm32Backend::setAnalog(int channel, double volts) {
    // Channels 0 to 7 are PA0 to PA7; 8 and 9, PB0 and PB1.
    if (machine_ && channel >= 0 && channel < 10) machine_->setVoltage({channel / 8, channel % 8}, std::max(0.0, volts));
}

void Stm32Backend::setSupply(double, double aref) {
    // The package has no VREF pin: the ADC measures against VDDA.
    if (machine_) machine_->setSupply(std::max(0.0, aref));
}

bool Stm32Backend::start(int bus, stm32::PinRef sda, stm32::PinRef scl, int address, bool read) {
    return busStart(bus, nameOf({sda.port, sda.bit}), nameOf({scl.port, scl.bit}), address, read);
}

} // namespace simc::mcu

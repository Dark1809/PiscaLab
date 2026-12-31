// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "simc/mcu/AvrBackend.h"

#include "simc/core/Text.h"

#include <algorithm>
#include <cmath>

namespace simc::mcu {

AvrBackend::AvrBackend(double oscillator, std::string chip, bool divideBy8)
    : oscillator_(oscillator), divideBy8_(divideBy8), chip_(std::move(chip)) {}
AvrBackend::~AvrBackend() = default;

bool AvrBackend::load(const std::string& path, std::string& error) {
    if (!readFirmware(path, program_, error)) return false;
    machine_.reset();
    const avr::ChipData* chip = avr::chip(chip_);
    if (!chip) {
        error = fillText(translate("Core", "O simulador de AVR não conhece o %1."), {chip_});
        return false;
    }
    if (program_.flash.size() > size_t(chip->flashEnd) + 1) {
        error = fillText(translate("Core", "O programa (%1 KB) não cabe nos %2 KB de memória do %3."),
                         {std::to_string(program_.flash.size() / 1024 + 1), std::to_string((chip->flashEnd + 1) / 1024), chip_});
        return false;
    }
    written_.assign(size_t(chip->eepromEnd) + 1, 0xFF);
    std::copy_n(program_.eeprom.begin(), std::min(program_.eeprom.size(), written_.size()), written_.begin());
    if (const auto it = kept_.blocks.find(0); it != kept_.blocks.end()) program_.eeprom = it->second;
    start();
    return true;
}

ChipMemory AvrBackend::memory() const {
    if (!machine_) return kept_;
    const std::uint8_t* now = machine_->eeprom();
    if (std::equal(written_.begin(), written_.end(), now)) return {};
    return {chip_, {{0, {now, now + written_.size()}}}};
}

void AvrBackend::reset() {
    if (!machine_) return;
    const std::uint8_t* kept = machine_->eeprom();
    program_.eeprom.assign(kept, kept + machine_->chip().eepromEnd + 1);
    start();
}

void AvrBackend::start() {
    machine_ = std::make_unique<avr::Machine>(*avr::chip(chip_), oscillator_, divideBy8_);
    avr::Machine& m = *machine_;
    m.loadFlash(program_.flash);
    m.loadEeprom(program_.eeprom);
    m.twi = this;
    m.spi = this;
    hearing_.clear();
    m.onDrive = [this](int) { followWires(); };
    m.onOutput = [this](int port, std::uint8_t pins) { moved(port, pins); };
    m.onSerial = [this](int usart, std::uint8_t byte) {
        if (usart == 0) serialOut(byte);
    };
    m.serialWaiting = [this](int usart) { return usart == 0 && serialWaiting(0); };
    m.nextSerial = [this](int usart, std::uint8_t& byte) { return usart == 0 && serialIn(0, byte); };

    twiSda_ = m.chip().pin("SDA");
    twiScl_ = m.chip().pin("SCL");
    target_ = 0;
    carry_ = 0;
    restart();
}

// --- I2C hardware ---

std::pair<std::string, std::string> AvrBackend::i2cPins() const {
    const avr::ChipData* chip = avr::chip(chip_);
    return chip && chip->reg("TWCR") >= 0 ? std::pair{chip->pin("SDA"), chip->pin("SCL")} : std::pair<std::string, std::string>{};
}

void AvrBackend::setI2cPeers(const std::vector<I2cPeer>& peers, Meet) {
    peers_.clear();
    talking_.clear();
    for (const I2cPeer& p : peers)
        if (auto* avr = dynamic_cast<AvrBackend*>(p.chip); avr && avr != this) peers_.push_back(avr);
}

bool AvrBackend::waits(bool firstStart) {
    return std::any_of(peers_.begin(), peers_.end(), [&](const AvrBackend* p) {
        const avr::TwiSlave* s = p->slave();
        return s && (s->holds() || (firstStart && s->isMaster()));
    });
}

bool AvrBackend::start(int address, bool read) {
    talking_.clear();
    // Two chips need the pull-up resistors: of the circuit, or of one of them.
    // (The modules with a display or a sensor bring their own.)
    for (AvrBackend* p : peers_)
        if (p->slave() && (i2cPulledUp(twiSda_, twiScl_) || p->i2cPulledUp(p->twiSda_, p->twiScl_)) && p->slave()->called(address, read))
            talking_.push_back(p);
    if (!talking_.empty()) {
        busStop(0);
        i2cAnswered(twiSda_, twiScl_, address);
        return true;
    }
    return busStart(0, twiSda_, twiScl_, address, read);
}

bool AvrBackend::write(std::uint8_t byte) {
    if (talking_.empty()) return busWrite(0, byte);
    bool ack = false;
    for (AvrBackend* p : talking_) ack |= p->slave() && p->slave()->receive(byte);
    return ack;
}

std::uint8_t AvrBackend::read(bool acknowledge) {
    if (talking_.empty()) return busRead(0);
    std::uint8_t byte = 0xFF; // two that answer at once: every 0 wins
    for (AvrBackend* p : talking_)
        if (p->slave()) byte &= p->slave()->send(acknowledge);
    return byte;
}

void AvrBackend::startAgain() {
    for (AvrBackend* p : talking_)
        if (p->slave()) p->slave()->stopped();
    talking_.clear();
}

void AvrBackend::stop() {
    startAgain();
    busStop(0);
}

// --- SPI hardware ---

McuBackend::SpiPins AvrBackend::spiPins() const {
    const avr::ChipData* chip = avr::chip(chip_);
    if (!chip || chip->reg("SPCR") < 0) return {};
    return {chip->pin("MOSI"), chip->pin("MISO"), chip->pin("SCK"), chip->pin("SS")};
}

void AvrBackend::setSpiPartners(const std::vector<SpiPartner>& partners, Meet meet) {
    spi_.clear();
    for (const SpiPartner& p : partners) // of the chips, only another AVR
        if (p.device || (dynamic_cast<AvrBackend*>(p.chip) && p.chip != this)) spi_.push_back(p);
    hearing_.clear();
    meet_ = std::move(meet);
}

bool AvrBackend::leadsSpi() const {
    const int control = machine_ ? machine_->chip().reg("SPCR") : -1;
    return control >= 0 && (machine_->memory(control) & 0x50) == 0x50;
}

std::optional<std::uint8_t> AvrBackend::begin(const avr::SpiFrame& frame) {
    hearing_.clear();
    offBeat_ = frame.sampleFalling;
    std::optional<std::uint8_t> reply;
    for (const SpiPartner& p : spi_) {
        const auto* other = static_cast<const AvrBackend*>(p.chip);
        if (p.chip && meet_) meet_(*p.chip, intoStep());
        if (p.chip && (!other->machine_ || !other->machine_->spiSlave || !other->machine_->spiSlave->listens())) continue;
        // The select wire, at this very instant when it is a pin of this chip.
        bool selected = false;
        const Pin pin = pinCalled(p.select);
        if (pin && port(pin.port).out & pin.mask()) selected = !(port(pin.port).drive & pin.mask());
        else selected = p.device ? p.device->selected() : !other->machine_->pinLevel(other->machine_->pinOf("SS"));
        if (!selected) {
            if (p.device) p.device->released();
            continue;
        }
        hearing_.push_back(&p);
        const auto byte = p.device ? std::optional(p.device->offer()) : other->machine_->spiSlave->begin(frame);
        // Two at once on MISO: every 0 wins.
        if (byte && p.answers) reply = std::uint8_t(reply.value_or(0xFF) & (p.device && offBeat_ ? *byte << 1 | 1 : *byte));
    }
    return reply;
}

void AvrBackend::end(std::uint8_t sent) {
    for (const SpiPartner* p : hearing_) {
        const std::uint8_t byte = p->hears ? sent : 0xFF;
        if (p->device) {
            p->device->take(offBeat_ ? std::uint8_t(byte << 1 | 1) : byte); // cards read where SCK goes up
            continue;
        }
        if (meet_) meet_(*p->chip, intoStep());
        auto& other = static_cast<AvrBackend&>(*p->chip);
        if (other.machine_ && other.machine_->spiSlave) other.machine_->spiSlave->end(byte);
    }
    hearing_.clear();
}

bool AvrBackend::advance(double seconds) {
    // A step may come in pieces that are not whole cycles: nothing is lost.
    double left = seconds;
    for (;;) {
        const double frequency = machine_->frequency();
        carry_ += left * frequency;
        const double cycles = std::floor(carry_ + 0.5);
        carry_ -= cycles;
        target_ += avr::Cycle(std::int64_t(cycles));
        if (!machine_->run(target_)) return false;
        if (machine_->frequency() == frequency) return true;
        // The program changed the clock on the way: what is left of the step
        // (or what the last instruction went past it) in the new cycles.
        left = (double(target_) - double(machine_->cycle()) + carry_) / frequency;
        target_ = machine_->cycle();
        carry_ = 0.0;
    }
}

double AvrBackend::time() const { return machine_ ? machine_->seconds(machine_->cycle()) : 0.0; }

PortBackend::Port AvrBackend::port(int index) const {
    if (index >= avr::Machine::kPorts || !machine_->port(index).exists) return {};
    const avr::PortState& s = machine_->port(index);
    return {0xFF, s.out, s.drive, s.pullup, 0, s.level};
}

void AvrBackend::setAnalog(int channel, double volts) {
    if (machine_) machine_->setVoltage(machine_->pinOf("ADC" + std::to_string(channel)), std::max(0.0, volts));
}

void AvrBackend::setSupply(double vcc, double aref) {
    if (machine_) machine_->setSupply(std::max(0.0, vcc), std::max(0.0, aref));
}

void AvrBackend::serialArrived() {
    if (machine_->serialArrived) machine_->serialArrived();
}

} // namespace simc::mcu

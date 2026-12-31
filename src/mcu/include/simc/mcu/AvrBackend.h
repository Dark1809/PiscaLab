// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Our own simulator of the AVR chips (src/avr, docs/avr.md) as a McuBackend.
#pragma once

#include "simc/avr/Machine.h"
#include "simc/mcu/Firmware.h"
#include "simc/mcu/PortBackend.h"

#include <memory>

namespace simc::mcu {

class AvrBackend final : public PortBackend, private avr::TwiBus, private avr::SpiBus {
public:
    // `chip`: an id of avr::chips() ("atmega328p", "attiny85"...).
    // The oscillator, and whether the CKDIV8 fuse makes the chip start with an
    // eighth of it: the program may change that later (CLKPR).
    explicit AvrBackend(double oscillator = 16e6, std::string chip = "atmega328p", bool divideBy8 = false);
    ~AvrBackend() override;

    bool load(const std::string& path, std::string& error) override;
    void reset() override; // the EEPROM keeps what the program wrote
    ChipMemory memory() const override;
    double time() const override;
    void setAnalog(int channel, double volts) override;
    void setSupply(double vcc, double aref) override;
    std::pair<std::string, std::string> i2cPins() const override;
    void setI2cPeers(const std::vector<I2cPeer>& peers, Meet) override;
    bool i2cHolds(bool toStart) const override { return slave() && (slave()->holds() || (toStart && slave()->isMaster())); }
    bool i2cCalled(int address, bool read) override { return slave() && slave()->called(address, read); }
    bool i2cReceive(std::uint8_t byte) override { return slave() && slave()->receive(byte); }
    std::uint8_t i2cSend(bool acknowledged) override { return slave() ? slave()->send(acknowledged) : 0xFF; }
    void i2cStopped() override {
        if (slave()) slave()->stopped();
    }
    SpiPins spiPins() const override;
    void setSpiPartners(const std::vector<SpiPartner>& partners, Meet meet) override;
    bool spiListens() const override { return machine_ && machine_->spiSlave && machine_->spiSlave->listens(); }
    bool spiSelected() const override { return machine_ && !machine_->pinLevel(machine_->pinOf("SS")); }
    std::optional<std::uint8_t> spiBegin(bool sampleFalling, double bitTime) override {
        return machine_->spiSlave->begin({sampleFalling, bitTime});
    }
    void spiEnd(std::uint8_t byte) override {
        if (machine_ && machine_->spiSlave) machine_->spiSlave->end(byte);
    }
    bool leadsSpi() const override;

private:
    void start(); // a new chip with the program, just powered

    bool ready() const override { return machine_ != nullptr; }
    Port port(int index) const override;
    void drivePin(Pin pin, bool high, bool quiet) override { machine_->setInput({pin.port, pin.bit}, high, quiet); }
    void pinVolts(Pin pin, double volts) override { machine_->setVoltage({pin.port, pin.bit}, volts); }
    double now() const override { return machine_->seconds(machine_->now()); }
    bool advance(double seconds) override;
    void serialArrived() override;

    // The I2C hardware.
    bool start(int address, bool read) override;
    bool write(std::uint8_t byte) override;
    std::uint8_t read(bool acknowledge) override;
    void stop() override;
    void startAgain() override;
    bool waits(bool firstStart) override;
    avr::TwiSlave* slave() const { return machine_ ? machine_->twiSlave : nullptr; }
    std::vector<AvrBackend*> peers_; // other chips on the same wires
    std::vector<AvrBackend*> talking_; // the ones that this master called

    // The SPI hardware.
    std::optional<std::uint8_t> begin(const avr::SpiFrame& frame) override;
    void end(std::uint8_t sent) override;
    std::vector<SpiPartner> spi_;
    std::vector<const SpiPartner*> hearing_; // in the byte that is on its way
    Meet meet_;
    bool offBeat_ = false; // that byte has its bits on the other edge

    double oscillator_;
    bool divideBy8_;
    std::string chip_;
    Firmware program_;
    std::vector<std::uint8_t> written_; // EEPROM with nothing but what the file of the program brings
    std::unique_ptr<avr::Machine> machine_;
    avr::Cycle target_ = 0; // an exact total, without drift
    double carry_ = 0; // part of a cycle not run yet
    std::string twiSda_, twiScl_; // pins of the I2C hardware, or empty
};

} // namespace simc::mcu

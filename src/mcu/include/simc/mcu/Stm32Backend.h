// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Our own simulator of the STM32 chips (src/stm32, docs/stm32.md) as a McuBackend.
#pragma once

#include "simc/mcu/PortBackend.h"
#include "simc/stm32/Machine.h"

#include <memory>

namespace simc::mcu {

class Stm32Backend final : public PortBackend, private stm32::TwiBus {
public:
    // `chip`: an id of stm32::chips() ("stm32f103c8").
    explicit Stm32Backend(std::string chip = "stm32f103c8");
    ~Stm32Backend() override;

    bool load(const std::string& path, std::string& error) override;
    void reset() override; // the flash keeps what the program wrote
    ChipMemory memory() const override; // pages of the flash after the program
    double time() const override { return target_; }
    void setAnalog(int channel, double volts) override; // ADC channel
    void setSupply(double vcc, double aref) override;

    const stm32::Machine* machine() const { return machine_.get(); }

private:
    void start(); // a new chip with the program, just powered

    bool ready() const override { return machine_ != nullptr; }
    Port port(int index) const override;
    void drivePin(Pin pin, bool high, bool quiet) override { machine_->setInput({pin.port, pin.bit}, high, quiet); }
    void pinVolts(Pin pin, double volts) override { machine_->setVoltage({pin.port, pin.bit}, volts); }
    double now() const override { return machine_->seconds(); }
    bool advance(double seconds) override;
    void serialArrived() override { machine_->serialArrived(); }

    // The I2C hardware.
    bool start(int bus, stm32::PinRef sda, stm32::PinRef scl, int address, bool read) override;
    void write(int bus, std::uint8_t byte) override { busWrite(bus, byte); }
    std::uint8_t read(int bus) override { return busRead(bus); }
    void stop(int bus) override { busStop(bus); }

    std::string chip_;
    std::vector<std::uint8_t> flash_;
    size_t programBytes_ = 0;
    std::unique_ptr<stm32::Machine> machine_;
    std::array<std::uint16_t, stm32::Machine::kPorts> exists_{}; // pins of the package
    double target_ = 0; // end of the last step
};

} // namespace simc::mcu

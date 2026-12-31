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
#include "simc/core/Modules.h"
#include "simc/mcu/McuBackend.h"

#include <functional>
#include <memory>
#include <string>

namespace simc {

// A module on an I2C bus that answers with its registers (docs/modulos.md):
// sensors, a clock and a memory. The program talks to it byte by byte while
// its chip runs; `clock` tells the time of the simulation at that moment.
class BusModule : public mcu::I2cResponder {
public:
    using ValueFn = std::function<double(const std::string& key)>;
    using ClockFn = std::function<double()>;
    // The module of this part, or nullptr when it is another kind of part.
    static std::unique_ptr<BusModule> create(const Component& part, ValueFn value, ClockFn clock);

    bool powered() const { return powered_; }
    void supply(double volts);
    double minSupply() const { return 3.0; } // of the modules, with a regulator or not
    double usualSupply() const { return usualSupply_; }
    // Some program called it.
    bool heard() const { return heard_; }

    // What lasts without power: a memory chip, and the clock with its battery.
    virtual ChipMemory memory() const { return {}; }
    virtual void setMemory(const ChipMemory&) {}

    bool called(bool read) final;
    bool write(std::uint8_t byte) final { return written(byte); }
    void stopped() final { ended(); }

    // Seconds since 1970 by the clock on the wall, in local time. Tests put
    // their own here.
    static std::function<long long()> wallClock;

protected:
    virtual void powerUp() = 0;
    virtual bool begun(bool read) = 0; // false: busy, no acknowledge
    virtual bool written(std::uint8_t byte) = 0;
    virtual void ended() {}
    double now() const { return clock_(); }

    ValueFn value_;
    ClockFn clock_;
    double usualSupply_ = 3.3;

private:
    bool powered_ = false, heard_ = false;
};

} // namespace simc

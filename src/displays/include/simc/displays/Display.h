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

#include "simc/core/Displays.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace simc::displays {

// A display while the circuit runs. It gets signals from two sides:
//  - circuit(): the voltages of its pins, at every point that the circuit
//    simulator accepts (supply, contrast, segments, and logic pins that no
//    chip drives, such as RW wired to ground);
//  - line() and busStart()/busByte(): what a program does to the pins, with
//    every change in its order. A command takes about a microsecond, far less
//    than the step in which chip and circuit talk (docs/co-simulacao.md).
class Display {
public:
    // The display of this part, or nullptr when it is another kind of part.
    static std::unique_ptr<Display> create(const Component& part);
    virtual ~Display() = default;

    // Pins (by index) that a program may drive bit by bit.
    virtual std::vector<int> lines() const { return {}; }
    virtual void line(int /*pin*/, bool /*high*/, double /*time*/) {}
    // The ones that the display drives when it is read: with `rw` and `enable`
    // high it answers on `data`.
    struct Answer {
        int rw, enable;
        std::vector<int> data;
    };
    virtual std::optional<Answer> answer() const { return std::nullopt; }
    // Level that the display puts on this pin now, if any.
    virtual std::optional<bool> drives(int /*pin*/) const { return std::nullopt; }
    // Its RW pin sits high in the circuit: nothing can be written.
    virtual bool onlyReads() const { return false; }
    // Voltage between its supply pins.
    double volts() const { return volts_; }

    // I2C displays: pins of the bus, address, and the byte that a read gets.
    struct Bus {
        int sda, scl, address;
        std::uint8_t readValue;
    };
    virtual std::optional<Bus> bus() const { return std::nullopt; }
    virtual void busStart() {}
    virtual void busByte(std::uint8_t) {}

    // SPI displays: pins of the clock and the data. The bits may come one by
    // one through line() or, when the program uses the SPI controller of its
    // chip, all together here: first bit in the top bit of the first byte.
    struct Spi {
        int clock, data;
    };
    virtual std::optional<Spi> spi() const { return std::nullopt; }
    virtual void bits(const std::uint8_t* /*bytes*/, int /*count*/) {}
    // Highest voltage on a signal pin that takes less than it gets; 0: fine.
    virtual double tooHigh() const { return 0.0; }

    // `volts`: every pin, in order. `driven`: pins whose level comes from
    // line() now. `dt`: time since the last call.
    virtual void circuit(double dt, const std::vector<double>& volts, const std::vector<bool>& driven) = 0;

    virtual DisplayFrame frame(double time) const = 0;

    bool powered() const { return powered_; }
    bool everPowered() const { return everPowered_; }
    // A program set it up.
    virtual bool ready() const { return true; }
    // LCD: the contrast pin hides the text.
    virtual bool noContrast() const { return false; }

    // Least and usual supply (V); 0 for the ones without a supply pin.
    double minSupply() const { return minSupply_; }
    double usualSupply() const { return usualSupply_; }

protected:
    // Follows the supply; true when it has just come up.
    bool supply(double volts);
    double minSupply_ = 0.0, usualSupply_ = 0.0;
    double volts_ = 0.0;

private:
    bool powered_ = false, everPowered_ = false;
};

} // namespace simc::displays

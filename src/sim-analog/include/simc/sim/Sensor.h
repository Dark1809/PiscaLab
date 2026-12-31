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

#include "simc/core/Modules.h"

#include <deque>
#include <functional>
#include <memory>
#include <string>

namespace simc {

// A sensor that a program reads with pulses (docs/modulos.md): it listens to
// one wire and answers on one, in microseconds, far below the step in which
// chip and circuit talk. So it works with instants: input() says when its wire
// changed, and the answer is planned at once, edge by edge. McuCoSim makes the
// circuit and the program see each edge at its own instant.
class Sensor {
public:
    // The sensor of this part, or nullptr when it is another kind of part.
    // `value` gives a parameter ("distance") as it is now.
    using ValueFn = std::function<double(const std::string& key)>;
    static std::unique_ptr<Sensor> create(const Component& part, ValueFn value);
    virtual ~Sensor() = default;

    // Pins, by index.
    int supplyPin() const { return supply_; }
    int groundPin() const { return ground_; }
    int inputPin() const { return input_; }
    int outputPin() const { return output_; }
    // Input and output are the same wire: the sensor pulls it down to talk.
    bool sharedWire() const { return input_ == output_; }

    double minSupply() const { return minSupply_; }
    double usualSupply() const { return usualSupply_; }
    bool powered() const { return powered_; }
    void supply(double time, double volts);
    // The wire at rest was seen high in the circuit.
    void idleHigh() { idle_ = true; }

    // The level of the input wire from `time` on.
    void input(double time, bool high);
    // It may be about to be called: whoever runs the program has to look at
    // the wire often.
    virtual bool alert(double /*time*/) const { return false; }

    // The output: 0 or 1, for DATA 1 = pulled down. Edges take kRamp.
    static constexpr double kRamp = 1e-6;
    double output(double time) const;
    // Next instant after `time` where an edge starts or ends, or a huge number.
    double nextCorner(double time) const;
    double nextEdge(double time) const;
    // Until when it has planned edges (0 = none).
    double busyUntil() const { return busyUntil_; }
    // Edges that ended before this are over.
    void forget(double time);

protected:
    virtual void changed(double time, bool high) = 0;
    void edge(double time, bool on);

    int supply_ = 0, ground_ = 0, input_ = 0, output_ = 0;
    double minSupply_ = 0.0, usualSupply_ = 0.0;
    double poweredAt_ = 0.0;
    double busyUntil_ = 0.0;
    bool idle_ = false;
    bool level_ = false; // of the input
    ValueFn value_;

private:
    struct Edge {
        double time;
        bool on;
    };
    std::deque<Edge> edges_;
    bool before_ = false; // output before the first of them
    bool powered_ = false;
};

} // namespace simc

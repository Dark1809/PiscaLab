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

#include "simc/core/Analysis.h"
#include "simc/core/Circuit.h"
#include "simc/sim/SimulationResult.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace simc::digital {

// "Fast" digital mode (telas/Imagem 4): an event-driven logic simulator.
// Only digital components are simulated; work is done only when a signal
// changes, so large logic circuits stay fast. Nets carry 0, 1, Z or X;
// two outputs driving different values give X (conflict).
//
// Analog parts are not simulated in this mode, except that a net tied to
// ground reads 0 and a net tied to a DC source reads 1 when the source is
// above 2.5 V. A digital net with no driver floats: neither 0 nor 1.
class EventSimulator {
public:
    SimulationResult run(const Circuit& circuit, double stopTime);
    // Ends the run. A simulator that was asked to stop stays stopped.
    void requestStop();

    // Interactive mode: the circuit runs at the pace of the wall clock until
    // requestStop(). What does not fit in real time (a clock of many MHz)
    // runs slower than real, never in bursts.
    struct LiveState {
        double time = 0.0;
        std::map<std::string, Logic> levels;        // net -> level right now
        std::map<std::string, LogicTrace> traces;   // recent past of traceNets, now and then
        double tracesStart = 0.0;                   // since when the traces are complete
    };
    struct LiveOptions {
        std::function<void(const LiveState&)> onState; // called from the running thread
        std::vector<std::string> traceNets;
        double frameInterval = 0.04;  // seconds between two calls of onState
        double traceInterval = 0.2;   // seconds between two calls with traces
        double history = 10.0;        // seconds of traces to keep
        std::size_t maxChanges = 2000; // ...and at most about this many changes per net
    };
    SimulationResult runLive(const Circuit& circuit, const LiveOptions& options);
    // Moves a logic switch during runLive (any thread).
    void setSwitch(const std::string& reference, bool high);

    // Safety limit against oscillating circuits.
    static constexpr long kMaxEvents = 20'000'000;

private:
    std::atomic<bool> stop_{false};
    std::mutex mutex_; // guards switches_
    std::condition_variable wake_;
    std::map<std::string, bool> switches_; // moved, not yet applied
};

} // namespace simc::digital

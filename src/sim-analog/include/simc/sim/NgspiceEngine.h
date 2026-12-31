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

#include "simc/core/Netlist.h"
#include "simc/sim/SimulationResult.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct vecinfoall;
struct vecvaluesall;
typedef struct vecinfoall* pvecinfoall;
typedef struct vecvaluesall* pvecvaluesall;

namespace simc {

// Thin, synchronous wrapper around libngspice (the shared-library API).
//
// libngspice keeps global state, so there is exactly one engine per process
// and runs are serialized. run() blocks the calling thread until the
// analysis ends; the UI calls it from a worker thread (see
// SimulationRunner), never from the GUI thread.
// Another simulator that runs in lock-step with a transient analysis (the
// microcontroller co-simulation). ngspice asks it for the value of every
// "external" voltage source, lets it limit the time step, and tells it each
// accepted time point. All calls come from the ngspice thread.
class CoSimulation {
public:
    virtual ~CoSimulation() = default;
    // Names of the values accepted() receives, in order (lower case: node
    // names, "time", "<source>#branch").
    virtual void begin(const std::vector<std::string>& names) = 0;
    virtual double sourceValue(const std::string& source, double time) = 0;
    // Largest step allowed from `time`; 0 or less means no limit.
    virtual double maxStep(double time) = 0;
    virtual void accepted(const double* values, int count) = 0;
    // How many seconds of waveforms to keep: a run that only ends when the
    // person stops it forgets what is older. 0 keeps everything.
    virtual double window() const { return 0.0; }
    // After the run: notes and the serial output go into the result.
    virtual void finish(SimulationResult&) {}
};

class NgspiceEngine {
public:
    static NgspiceEngine& instance();

    using ProgressFn = std::function<void(double percent)>;

    // Most values a run with a CoSimulation::window() keeps, whatever the
    // window: a fast clock makes many points.
    static constexpr double kMaxValues = 36e6;

    // Loads the netlist, runs it and collects all vectors of the new plot.
    SimulationResult run(const Netlist& netlist, const ProgressFn& progress = {}, CoSimulation* cosim = nullptr);

    // Asks a running analysis to stop. Safe to call from any thread.
    void requestStop();

    // A run with a window that has to end by itself: ngspice 36 does not
    // forget the past of logic parts, and the memory would run out. To ask
    // from any thread; whoever sees it calls requestStop().
    bool full() const { return full_; }

    // False if ngspice could not be initialised or asked to quit; the
    // library must then be reloaded (restart the application).
    bool usable() const { return usable_; }

private:
    NgspiceEngine();
    ~NgspiceEngine();
    NgspiceEngine(const NgspiceEngine&) = delete;
    NgspiceEngine& operator=(const NgspiceEngine&) = delete;

    bool command(const std::string& cmd);
    void collectVectors(SimulationResult& out);
    void collectLogic(SimulationResult& out);
    void collectNewLogic();
    // Points kept here instead of in ngspice (see NgspiceEngine.cpp).
    class Recorder;

    static int onOutput(char* text, int id, void* self);
    static int onStatus(char* text, int id, void* self);
    static int onExit(int status, bool unload, bool quit, int id, void* self);
    static int onBackgroundRunning(bool notRunning, int id, void* self);
    static int onInitData(pvecinfoall data, int id, void* self);
    static int onData(pvecvaluesall data, int count, int id, void* self);
    static int onVsrc(double* value, double time, char* name, int id, void* self);
    static int onIsrc(double* value, double time, char* name, int id, void* self);
    static int onSync(double time, double* delta, double oldDelta, int redo, int id, int location, void* self);

    std::mutex runMutex_;   // one run at a time
    std::mutex stateMutex_; // protects the fields below
    std::condition_variable bgCv_;
    bool bgFinished_ = true;
    std::string log_;
    std::string errors_;
    ProgressFn progress_;
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> usable_{false};
    std::atomic<bool> full_{false};
    CoSimulation* cosim_ = nullptr; // set only while run() holds runMutex_
    std::vector<double> values_;
    std::unique_ptr<Recorder> recorder_; // null: ngspice keeps the points
    bool ngspiceForgets_ = false;        // ".save none" was used in this process
    int ident_ = 0;
};

} // namespace simc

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

#include "simc/core/BoxPart.h"
#include "simc/displays/Display.h"
#include "simc/mcu/McuBackend.h"
#include "simc/sim/NgspiceEngine.h"

#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <memory>
#include <string>
#include <vector>

namespace simc {

// Microcontroller + ngspice co-simulation with a fixed synchronisation
// step Δt (docs/co-simulacao.md):
//
//   1. at t = kΔt the voltages of the circuit are read (the last accepted
//      point at or before kΔt): supply, reset and the level of each input
//      pin (AVR: high above 0,6·VCC, low below 0,3·VCC, otherwise
//      unchanged; ESP32: 0,75 and 0,25); the analog pins go to the ADC;
//   2. the chip runs from kΔt to (k+1)Δt;
//   3. the new pin states (output high/low, pull-up, input) drive the
//      circuit from (k+1)Δt on, with a ramp of Δt/10 so ngspice sees no
//      jump.
//
// ngspice is never allowed to step over a sync instant or a ramp end. An
// output change therefore reaches the circuit at most Δt after the
// instruction that made it, and an input change reaches the program at most
// Δt after it happened in the circuit.
class McuCoSim : public CoSimulation {
public:
    explicit McuCoSim(double step);
    ~McuCoSim() override;

    double step() const { return step_; }

    // One microcontroller of the circuit. `nodes`: the nets of the part's
    // pins, in pin order, as in the netlist. `backend` may be null (no
    // program): the pins then stay inputs.
    void addChip(const BoxPart& part, const std::vector<std::string>& nodes, std::unique_ptr<mcu::McuBackend> backend);

    // One display of the circuit (docs/displays.md). A pin of it that shares a
    // net with a chip pin gets every change of that pin, in order, without
    // waiting for the sync step; the rest comes from the voltages.
    void addDisplay(const Component& part, const std::vector<std::string>& nodes);
    // What each display shows, just before each live callback.
    using FramesFn = std::function<void(const std::map<std::string, DisplayFrame>&)>;
    void setFramesCallback(FramesFn fn) { frames_ = std::move(fn); }

    // Interactive mode: never run ahead of the wall clock, and call `live`
    // about every `interval` seconds with the node voltages.
    using LiveFn = std::function<void(double time, const std::map<std::string, double>& volts)>;
    void setRealTime(bool on) { realTime_ = on; }
    void setLiveCallback(LiveFn fn, double interval = 0.04) {
        live_ = std::move(fn);
        liveInterval_ = interval;
    }

    // How many values ngspice has kept in memory so far (call it from the live
    // callback). A fast clock makes many points: the interface ends the run
    // before the memory of the computer does.
    double storedValues() const { return stored_; }

    // Inputs the user operates while it runs (switch, potentiometer): the
    // value of each external source "v..." that is not a chip pin. It is
    // read from the ngspice thread; changes ramp in at the next sync step.
    using ExternalFn = std::function<std::optional<double>(const std::string& source)>;
    void setExternalValues(ExternalFn fn) { external_ = std::move(fn); }

    // Besides the voltages, the live callback gets (by these names) the
    // colour 0xRRGGBB of the RGB LED on a board, once the program sent one...
    static std::string colourName(const std::string& reference) { return "#colour " + reference; }
    // ...and an entry when the program needs a radio its chip does not have.
    static std::string radioName(const std::string& reference) { return "#radio " + reference; }

    // ...and one while a chip has had no supply since the start.
    static std::string powerName(const std::string& reference) { return "#power " + reference; }

    // ...and one when a display shows nothing: describe() turns its value
    // into the warning.
    static std::string displayName(const std::string& reference) { return "#display " + reference; }
    static Diagnostic describe(const std::string& reference, double problem);

    // CoSimulation
    void begin(const std::vector<std::string>& names) override;
    double sourceValue(const std::string& source, double time) override;
    double maxStep(double time) override;
    void accepted(const double* values, int count) override;
    void finish(SimulationResult& result) override;

    // Pin state the circuit saw in sync interval k (tests): level, conductance.
    struct Drive {
        double level = 0.0; // 0 = GND, 1 = VCC; between them: fast PWM or DAC
        double conductance = 1e-9;
        double start = 0.0; // seconds into the interval when the pin changes
    };

private:
    struct Chip {
        std::string reference;
        std::string rgbPin; // pin of the RGB LED on the board, or empty
        ChipInfo info; // supply, thresholds and pull resistors
        std::unique_ptr<mcu::McuBackend> mcu;
        std::vector<std::string> pins; // driven chip pins
        std::vector<std::string> pinNets;
        std::string vccNet, gndNet, resetNet, arefNet;
        bool hasReset = false;
        std::vector<int> adcChannel; // per driven pin: ADC channel, or -1
        // Indexes of the nets in the accepted values (-1 = not in the netlist).
        std::vector<int> pinIdx;
        int vccIdx = -1, gndIdx = -1, resetIdx = -1, arefIdx = -1;
        std::vector<bool> inputHigh;
        std::vector<bool> isOutput;
        std::vector<bool> outputHigh;
        // Intervals until the circuit shows the effect of a pull resistor the
        // program has just turned on (0: it already does).
        std::vector<int> settling;
        // history[i] is the drive state of interval (first + i).
        std::deque<std::vector<Drive>> history;
        long first = 0;
        bool held = false;      // in reset (no supply or RESET low)
        bool everPowered = false;
        std::string supplyNeeded; // BoxPart::supplyNeeded()
        double crashedAt = -1.0; // time the simulator of the chip stopped
        double maxVcc = 0.0;     // highest supply seen
        double maxOver = 0.0;    // most a pin went above VCC, on which pin and its voltage
        std::string overPin;
        double overVolts = 0.0;
        bool crashed = false;
        std::string serial;
        // Displays: per watched pin of the chip, who listens to it; per I2C
        // device declared to the chip, which display it is.
        std::vector<std::vector<std::pair<int, int>>> listeners; // (display, its pin)
        std::vector<int> watchedPin;                             // index in `pins`
        std::vector<int> busDisplay;
        struct DataPin {
            int display, displayPin, pin;
        };
        std::vector<DataPin> dataPins; // where a display that is read answers
        double stepStart = 0.0;        // of the interval it is running
        size_t delivered = 0;          // pin events of it that the displays already got
    };
    struct Shown {
        std::string reference;
        std::unique_ptr<displays::Display> display;
        std::vector<std::string> nets;
        std::vector<int> idx;
        std::vector<bool> driven;
        std::string live; // external sources with which it drives its data pins
        double last = -1.0;      // time of the last point
        double upSince = -1.0;   // when it got its supply
        bool heard = false;      // a program called it
    };
    struct Snapshot {
        double time = 0.0;
        std::vector<double> values;
    };

    void ensure(Chip& c, long k);
    void connectDisplays();
    void declareBuses();
    void deliver(Chip& c);
    void deliverPins(Chip& c);
    void answerReads(Chip& c);
    // Level of an external source of a display, or nothing if it is another's.
    std::optional<double> displaySource(const std::string& source) const;
    void updateDisplays(double time, const double* values, int count);
    double problem(const Shown& d) const; // 0 = none; see describe()
    std::map<std::string, DisplayFrame> frames() const;
    void extras(std::map<std::string, double>& values) const;
    const Snapshot* snapshotAt(double t) const;
    double value(const Snapshot* s, int idx, double fallback) const;

    double step_;
    double ramp_;
    std::vector<std::unique_ptr<Chip>> chips_;
    std::vector<Shown> displays_;
    FramesFn frames_;
    double now_ = 0.0;
    double stored_ = 0.0;
    struct SourceRef {
        Chip* chip;
        int pin;
        bool level;
    };
    std::map<std::string, SourceRef> sources_;
    std::vector<std::string> names_;
    int timeIdx_ = -1;
    std::deque<Snapshot> snapshots_;

    ExternalFn external_;
    struct LiveRamp {
        double from = 0.0, to = 0.0, start = 0.0;
    };
    std::map<std::string, LiveRamp> live_ramps_;
    bool rampActive(double kStart) const;

    bool realTime_ = false;
    LiveFn live_;
    double liveInterval_ = 0.04;
    bool started_ = false;
    std::chrono::steady_clock::time_point wallStart_;
    double lastLive_ = -1.0;
};

} // namespace simc

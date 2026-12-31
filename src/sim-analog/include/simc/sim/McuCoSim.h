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
#include "simc/sim/SdCard.h"
#include "simc/sim/BusModule.h"
#include "simc/sim/Sensor.h"

#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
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
// A level that changes in the circuit inside the interval, at a point that
// ngspice has already worked out, reaches the program at that very instant:
// the chip then runs the interval in pieces. So a pulse has the right width.
//
// ngspice is never allowed to step over a sync instant or a ramp end. An
// output change therefore reaches the circuit Δt after the instruction that
// made it, and an input change reaches the program at most Δt after it
// happened in the circuit.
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
    // One sensor of the circuit (docs/modulos.md), with its live source set. When
    // the wire on which it listens goes straight to a chip pin, it hears the
    // program at the exact instants; otherwise it goes by the voltages.
    void addSensor(const Component& part, const std::vector<std::string>& nodes);
    // A module on an I2C bus; `kept`: what an earlier run left in its memory.
    void addBusModule(const Component& part, const std::vector<std::string>& nodes, const ChipMemory* kept = nullptr);
    // An SD card on the SPI wires (docs/modulos.md); `kept`: what is on it.
    void addSdCard(const Component& part, const std::vector<std::string>& nodes, const ChipMemory* kept = nullptr);
    // One keypad: programs scan it in microseconds, so the pins of a chip that go
    // straight to it follow the keys and each other without the step.
    void addKeypad(const Component& part, const std::vector<std::string>& nodes);
    // A resistor of the circuit. A signal gets through one of a few kΩ to a
    // display almost as through a wire: level dividers have them.
    void addResistor(const std::string& nodeA, const std::string& nodeB, double ohms);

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

    // For a run that lasts until the person stops it: keep only the last
    // `seconds` of the waveforms (and the end of the serial text).
    void setWindow(double seconds) { window_ = seconds; }
    double window() const override { return window_; }

    // Inputs the user operates while it runs (switch, potentiometer): the
    // value of each external source "v..." that is not a chip pin. It is
    // read from the ngspice thread; changes ramp in at the next sync step.
    using ExternalFn = std::function<std::optional<double>(const std::string& source)>;
    void setExternalValues(ExternalFn fn) { external_ = std::move(fn); }

    // What a program wrote to its serial port, in order. A piece ends with the
    // step that finished a line, so the time of a line is the time of its piece.
    struct SerialPiece {
        std::string reference; // the chip
        double time = 0.0;     // simulated, in seconds
        std::string text;
    };
    // Called from the ngspice thread, about as often as the live callback, and
    // once more at the end with what was left. Works without real time too.
    using SerialFn = std::function<void(const std::vector<SerialPiece>&)>;
    void setSerialCallback(SerialFn fn) { serialFn_ = std::move(fn); }
    // What the person typed, for the serial port of a chip. From any thread; it
    // goes in at the next sync step in which the chip runs. False: no such chip,
    // or it has no program.
    bool sendSerial(const std::string& reference, const std::string& data);
    // What each program left in the memory that lasts without power, by chip.
    // Only once the run is over.
    std::map<std::string, ChipMemory> memories() const;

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
        // A whole pulse inside the interval, on a pin that a sensor listens to:
        // the pin leaves `level` between these two instants.
        double pulseFrom = 0.0, pulseTo = 0.0;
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
        std::vector<bool> averaged; // it moved more than once: outputHigh is not its last level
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
        double maxOver = 0.0;    // most a pin went above its limit, on which pin and its voltage
        std::string overPin;
        double overVolts = 0.0;
        bool crashed = false;
        std::string serial;
        std::string typed; // under serialMutex_
        // Displays: per watched pin of the chip, who listens to it; per I2C
        // device declared to the chip, which display it is.
        std::vector<std::vector<std::pair<int, int>>> listeners; // (display, its pin)
        std::vector<int> watchedPin;                             // index in `pins`
        std::vector<int> busDisplay;
        struct DataPin {
            int display, displayPin, pin;
        };
        std::vector<std::string> keyPins; // what the chip was told of the keypads
        mcu::McuBackend::Contacts keys;
        std::vector<DataPin> dataPins; // where a display that is read answers
        double stepStart = 0.0;        // of the piece of an interval it is running
        double stepEnd = 0.0;          // of the interval
        std::map<int, std::vector<double>> pulses; // changes of pins with a sensor, in seconds into the interval
        size_t delivered = 0;          // pin events of it that the displays already got
        size_t busDelivered = 0;       // I2C messages
        // Wires to other chips (or to another pin of this one).
        bool linked = false;
        size_t passed = 0, heard = 0; // pin events that the links and the sensors already got
        double vcc = 0.0;
        struct LinkEnd {
            Chip* chip;
            int inbound; // index in its list
        };
        std::vector<std::vector<LinkEnd>> links; // per watched pin
        // An input that another chip works: its edges, at their instants. The
        // circuit shows them a step later, and only as an average when fast.
        struct Inbound {
            int pin;
            std::deque<std::pair<double, bool>> edges; // still to come
            double last = -1.0;                        // time of the last one
            bool high = false;
        };
        std::vector<Inbound> inbound;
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
    struct Probe {
        std::string reference;
        std::shared_ptr<Component> part; // its values without live inputs
        std::unique_ptr<Sensor> sensor;
        std::vector<std::string> nets;
        std::vector<int> idx;
        std::string output; // external source that works its output
        Chip* chip = nullptr; // whose pin is on its input wire
        int pin = -1;
        double lag = 0.0; // its times are this much ahead of the circuit
        bool level = false; // of the input, by the voltages
        double lastTime = 0.0, lastVolts = 0.0;
    };
    struct OnBus {
        std::string reference;
        std::shared_ptr<Component> part;
        std::unique_ptr<BusModule> module;
        std::vector<std::string> nets; // VCC, GND, SCL, SDA
        std::vector<int> idx;
        double upSince = 0.0;
        int address = 0;
    };
    struct OnSpi {
        std::string reference;
        std::unique_ptr<SdCard> card;
        std::vector<std::string> nets; // GND, VCC, MISO, MOSI, SCK, CS
        std::vector<int> idx;
        double upSince = 0.0;
    };
    std::function<double(const std::string&)> liveValue(const std::shared_ptr<Component>& part) const;
    struct Keypad {
        std::string reference, live;
        std::vector<double> keys; // without live inputs
        std::vector<std::string> nets;
    };
    void joinKeys(Chip& c);
    // A level that changes for the chip inside an interval.
    struct Crossing {
        double time;
        size_t pin;
        bool high;
    };
    struct Snapshot {
        double time = 0.0;
        std::vector<double> values;
    };

    // A step of one chip, on its way.
    struct Step {
        Chip* chip = nullptr;
        bool running = false; // with a supply and out of reset
        bool busy = false;    // inside the run of its chip
        double from = 0.0, at = 0.0;
        std::vector<std::optional<bool>> held; // inputs that do not go by the voltage
        std::vector<Crossing> changes;
        size_t next = 0; // of them
        std::vector<Drive> drives;
        std::vector<mcu::PinState> states;
    };
    void ensure(Chip& c, long k);
    Step prepare(Chip& c, long j);
    void conclude(Step& s, long j);
    // Chips with wires between them go side by side, in small slices.
    void runLinked(std::vector<Step>& steps);
    void advance(Step& s, double until);
    void passLinks(Chip& c);
    void connectLinks();
    void connectSpi();
    bool oldOnWires(const Chip& c) const;
    void meet(const Chip& master, mcu::McuBackend& other, double at); // runs `other` up to that instant
    bool speaks(const Probe& p, double time) const;
    std::vector<Crossing> crossings(Chip& c, double from, double to, const std::vector<std::optional<bool>>& held) const;
    // Runs the chip through an interval, in as many pieces as needed.
    std::vector<mcu::PinState> runInterval(Chip& c, double from, const std::vector<Crossing>& changes);
    void hear(Chip& c, double end, const std::vector<mcu::PinState>& states);
    void updateSensors(double time, const double* values, int count);
    void connectDisplays();
    // The net of the chip that works a net of a display.
    std::string throughResistor(const std::string& net) const;
    bool joinedWire(const std::string& from, const std::string& to) const; // the same net, or a small resistor between them
    void deliverBurst(Chip& c, const mcu::SpiBurst& burst, double time);
    void declareBuses();
    void deliver(Chip& c);
    void deliverPins(Chip& c);
    void deliverBus(Chip& c);
    void answerReads(Chip& c);
    // Level of an external source of a display, or nothing if it is another's.
    std::optional<double> displaySource(const std::string& source) const;
    void updateDisplays(double time, const double* values, int count);
    double problem(const Shown& d) const; // 0 = none; see describe()
    double problem(const Probe& p) const;
    double problem(const Keypad& k) const;
    double problem(const OnBus& m) const;
    double problem(const OnSpi& m) const;
    std::map<std::string, DisplayFrame> frames() const;
    void extras(std::map<std::string, double>& values) const;
    const Snapshot* snapshotAt(double t) const;
    double value(const Snapshot* s, int idx, double fallback) const;

    double step_;
    double ramp_;
    std::vector<std::unique_ptr<Chip>> chips_;
    std::vector<Shown> displays_;
    struct Resistor {
        std::string a, b;
        double ohms;
    };
    std::vector<Resistor> resistors_;
    std::vector<Probe> sensors_;
    std::vector<Keypad> keypads_;
    std::vector<OnBus> busModules_;
    std::vector<OnSpi> cards_;
    std::vector<Step>* linkedSteps_ = nullptr; // while linked chips run
    double chipTime_ = 0.0; // where the chip that runs now is
    std::vector<Chip*> linked_;
    FramesFn frames_;
    double now_ = 0.0;
    double window_ = 0.0;
    struct SourceRef {
        Chip* chip;
        int pin;
        bool level;
    };
    std::map<std::string, SourceRef> sources_;
    std::vector<std::string> names_;
    int timeIdx_ = -1;
    std::deque<Snapshot> snapshots_;

    SerialFn serialFn_;
    std::vector<SerialPiece> serialPieces_; // not told yet
    std::mutex serialMutex_;
    void takeSerial(Chip& c, double time);
    void flushSerial();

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
    double late_ = 0.0; // time on the wall given up for good
    double lastLive_ = -1.0;
    double lastSerial_ = -1.0;
};

} // namespace simc

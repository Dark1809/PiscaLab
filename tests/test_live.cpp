// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Digital circuits in the interactive mode: they run at the pace of the
// wall clock and take switch changes without starting again.

#include "simc/core/ComponentFactory.h"
#include "simc/core/Digital.h"
#include "simc/core/Netlist.h"
#include "simc/sim-digital/EventSimulator.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <functional>
#include <mutex>
#include <thread>

using namespace simc;
using namespace std::chrono_literals;

namespace {

// Clock -> 4-bit counter, SW1 on its CLR; SW2 drives a gate of its own.
struct LiveCircuit {
    Circuit c;
    explicit LiveCircuit(double frequency) {
        auto& clk = c.adopt(ComponentFactory::create("clock", "CLK1"));
        clk.setParameter("frequency", frequency);
        auto& cnt = c.adopt(ComponentFactory::create("counter4", "U1"));
        auto& clr = c.adopt(ComponentFactory::create("lswitch", "SW1"));
        auto& other = c.adopt(ComponentFactory::create("lswitch", "SW2"));
        auto& inv = c.adopt(ComponentFactory::create("not", "U2"));
        clr.setParameter("state", 0.0);
        other.setParameter("state", 0.0);
        c.connect(clk.pin("CLK"), cnt.pin("CLK"));
        c.connect(clr.pin("Y"), cnt.pin("CLR"));
        c.connect(other.pin("Y"), inv.pin("A"));
        for (const char* q : {"Q0", "Q1", "Q2", "Q3"}) c.setNetLabel(cnt.pin(q), q);
        c.setNetLabel(clk.pin("CLK"), "clk");
        c.setNetLabel(inv.pin("Y"), "y");
    }
};

// What the last frame said, shared with the running thread.
struct Screen {
    std::mutex mutex;
    std::map<std::string, Logic> levels;
    double time = 0.0;
    int frames = 0;
    std::map<std::string, LogicTrace> traces;
    double tracesStart = 0.0;

    Logic level(const std::string& net) {
        std::lock_guard<std::mutex> lock(mutex);
        const auto it = levels.find(net);
        return it == levels.end() ? Logic::Unknown : it->second;
    }
    int count() {
        std::lock_guard<std::mutex> lock(mutex);
        int n = 0;
        for (int b = 0; b < 4; ++b)
            if (levels["q" + std::to_string(b)] == Logic::High) n |= 1 << b;
        return n;
    }
    double now() {
        std::lock_guard<std::mutex> lock(mutex);
        return time;
    }
};

bool until(const std::function<bool()>& ok, std::chrono::milliseconds limit = 5000ms) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (std::chrono::steady_clock::now() < end) {
        if (ok()) return true;
        std::this_thread::sleep_for(5ms);
    }
    return ok();
}

struct FastRun {
    LiveCircuit circuit;
    Screen screen;
    digital::EventSimulator sim;
    SimulationResult result;
    std::thread thread;

    explicit FastRun(double frequency, digital::EventSimulator::LiveOptions options = {}) : circuit(frequency) {
        options.traceNets = {"clk", "q0"};
        options.onState = [this](const digital::EventSimulator::LiveState& s) {
            std::lock_guard<std::mutex> lock(screen.mutex);
            screen.levels = s.levels;
            screen.time = s.time;
            ++screen.frames;
            if (!s.traces.empty()) {
                screen.traces = s.traces;
                screen.tracesStart = s.tracesStart;
            }
        };
        thread = std::thread([this, options] { result = sim.runLive(circuit.c, options); });
    }
    void stop() {
        sim.requestStop();
        if (thread.joinable()) thread.join();
    }
    ~FastRun() { stop(); }
};

} // namespace

TEST_CASE("fast mode live: counts at the pace of the clock on the wall", "[live]") {
    const auto start = std::chrono::steady_clock::now();
    FastRun run(20.0); // 20 counts a second
    REQUIRE(until([&] { return run.screen.count() == 9; }));
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    // The 9th rising edge is at 8.5 periods.
    CHECK(seconds > 8.5 / 20.0 - 0.01);
    CHECK(seconds < 8.5 / 20.0 + 0.5);
    run.stop();
    CHECK(run.result.stopTime > 0.4);
    CHECK(run.result.diagnostics.items().empty()); // Parar is no problem to report
    CHECK(run.result.digital.at("clk").size() > 16);
}

TEST_CASE("fast mode live: a switch acts at once and the count goes on", "[live]") {
    FastRun run(20.0);
    REQUIRE(until([&] { return run.screen.count() >= 5; }));
    CHECK(run.screen.level("y") == Logic::High);

    // SW2 has nothing to do with the counter, which keeps its count.
    run.sim.setSwitch("SW2", true);
    REQUIRE(until([&] { return run.screen.level("y") == Logic::Low; }, 300ms));
    CHECK(run.screen.count() >= 5);

    // CLR to 1 holds it at zero; back to 0 it counts from there.
    run.sim.setSwitch("SW1", true);
    REQUIRE(until([&] { return run.screen.count() == 0; }, 300ms));
    std::this_thread::sleep_for(150ms);
    CHECK(run.screen.count() == 0);
    run.sim.setSwitch("SW1", false);
    CHECK(until([&] { return run.screen.count() == 3; }));
}

TEST_CASE("fast mode live: a clock too fast for real time does not hang the screen", "[live]") {
    digital::EventSimulator::LiveOptions options;
    options.maxChanges = 500;
    FastRun run(50e6, options);
    REQUIRE(until([&] {
        std::lock_guard<std::mutex> lock(run.screen.mutex);
        return run.screen.frames >= 8 && !run.screen.traces.empty();
    }));
    run.sim.setSwitch("SW2", true);
    CHECK(until([&] { return run.screen.level("y") == Logic::Low; }, 500ms));
    {
        std::lock_guard<std::mutex> lock(run.screen.mutex);
        CHECK(run.screen.traces.at("clk").size() <= 1001);
        // Both traces know their level where the window begins.
        for (const auto& [net, trace] : run.screen.traces) CHECK(trace.front().time <= run.screen.tracesStart);
    }
    const auto asked = std::chrono::steady_clock::now();
    run.stop();
    CHECK(std::chrono::steady_clock::now() - asked < 500ms);
}

TEST_CASE("a stop asked before the live run begins is not lost", "[live]") {
    LiveCircuit circuit(10.0);
    digital::EventSimulator sim;
    sim.requestStop();
    const SimulationResult r = sim.runLive(circuit.c, {});
    CHECK(r.stopTime < 0.1);
}

TEST_CASE("clock events in pieces are the same as all at once", "[live]") {
    ClockSource clock("CLK1", 317.0);
    const auto all = clock.schedule(0.1);
    std::vector<std::pair<double, std::vector<Logic>>> pieces;
    for (int k = 0; k < 100; ++k)
        for (auto& e : clock.scheduleBetween(k * 1e-3, (k + 1) * 1e-3)) pieces.push_back(e);
    REQUIRE(pieces.size() + 1 == all.size()); // without the level at t = 0
    for (std::size_t i = 0; i < pieces.size(); ++i) CHECK(pieces[i] == all[i + 1]);
}

TEST_CASE("accurate mode live: levels, clock and switches in XSPICE", "[live][accurate]") {
    LiveCircuit circuit(20.0);
    std::mutex mutex;
    std::map<std::string, double> inputs;
    for (const auto& c : circuit.c.components())
        if (c->supportsLiveControl()) {
            const std::string name = c->reference() == "SW1" ? "vlive_sw1" : "vlive_sw2";
            c->setLiveSource(name);
            inputs[name] = c->liveValue();
        }
    REQUIRE(inputs.size() == 2);

    McuCoSim cosim(1e-3); // no chips: only the pace and the inputs
    Screen screen;
    cosim.setRealTime(true);
    cosim.setExternalValues([&](const std::string& source) -> std::optional<double> {
        std::lock_guard<std::mutex> lock(mutex);
        const auto it = inputs.find(source);
        if (it == inputs.end()) return std::nullopt;
        return it->second;
    });
    cosim.setLiveCallback([&](double t, const std::map<std::string, double>& values) {
        std::lock_guard<std::mutex> lock(screen.mutex);
        screen.time = t;
        for (const char* net : {"q0", "q1", "q2", "q3", "y"})
            if (const auto it = values.find(Netlist::levelNode(net)); it != values.end())
                screen.levels[net] = it->second < 0.25 ? Logic::Low : it->second > 0.75 ? Logic::High : Logic::Unknown;
    });
    TranAnalysis tran = TranAnalysis::fromSamples(60.0, 6000);
    tran.maxStep = 20e-3;
    Diagnostics d;
    const Netlist nl = NetlistGenerator::generate(circuit.c, tran, d, "PiscaLab", false, true);
    INFO(nl.text());
    SimulationResult result;
    std::thread thread([&] { result = NgspiceEngine::instance().run(nl, {}, &cosim); });
    auto set = [&](const char* source, double v) {
        std::lock_guard<std::mutex> lock(mutex);
        inputs[source] = v;
    };

    const auto start = std::chrono::steady_clock::now();
    CHECK(until([&] { return screen.count() == 9; }));
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(seconds > 0.3);
    CHECK(seconds < 1.2);
    CHECK(screen.level("y") == Logic::High);
    set("vlive_sw2", 1.0);
    CHECK(until([&] { return screen.level("y") == Logic::Low; }, 300ms));
    CHECK(screen.count() >= 9);
    set("vlive_sw1", 1.0);
    CHECK(until([&] { return screen.count() == 0; }, 300ms));
    set("vlive_sw1", 0.0);
    CHECK(until([&] { return screen.count() == 3; }));
    NgspiceEngine::instance().requestStop();
    thread.join();
    INFO(result.log);
    CHECK_FALSE(result.diagnostics.hasErrors());
}

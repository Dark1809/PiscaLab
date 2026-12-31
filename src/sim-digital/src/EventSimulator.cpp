// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/sim-digital/EventSimulator.h"

#include "simc/core/Connectors.h"
#include "simc/core/Digital.h"
#include "simc/core/GenericParts.h"
#include "simc/core/Sources.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <queue>
#include <set>

namespace simc::digital {

namespace {

struct Instance {
    std::unique_ptr<DigitalComponent> comp;
    std::vector<std::string> inNets;
    std::vector<std::string> outNets;
    std::vector<Logic> driven;    // value currently driven on each output
    std::vector<Logic> scheduled; // last value scheduled for each output
    bool loose = false;           // a control pin has no wire
};

struct Event {
    double time;
    long seq;
    int inst;
    int out;
    Logic value;
    bool operator>(const Event& o) const { return time != o.time ? time > o.time : seq > o.seq; }
};

// The circuit in memory and its pending events. Both ways of running (to a
// fixed end, or live) advance the same engine.
class Engine {
public:
    explicit Engine(const Circuit& circuit) {
        result.kind = AnalysisKind::Tran;
        result.nets = circuit.resolveNets(result.diagnostics);
        const NetMap& nets = result.nets;

        // Nets forced by the analog side: ground and DC sources referenced to it.
        forced_["0"] = Logic::Low;
        bool ignoredAnalog = false;
        for (const auto& c : circuit.components()) {
            if (c->isDigital() || c->isGround() || c->isPassThrough()) continue;
            if (const auto* conn = dynamic_cast<const Connector*>(c.get())) {
                if (conn->supplies() && nets.netOf(conn->pin(1)) == "0")
                    forced_[nets.netOf(conn->pin(0))] = conn->supplyVoltage() > 2.5 ? Logic::High : Logic::Low;
                continue;
            }
            if (auto* v = dynamic_cast<const VoltageSource*>(c.get());
                v && std::holds_alternative<DcWave>(v->waveform()) && nets.netOf(v->pin(1)) == "0") {
                forced_[nets.netOf(v->pin(0))] = v->dcValue() > 2.5 ? Logic::High : Logic::Low;
                continue;
            }
            // A generator with a signal is analog; with DC it is a supply.
            const auto* gen = c->typeId() == "vgen" ? dynamic_cast<const GenericPart*>(c.get()) : nullptr;
            if (c->typeId() == "vterm" || (gen && gen->option("wave") == "dc")) {
                forced_[nets.netOf(c->pin(0))] = c->parameter("voltage").value_or(5.0) > 2.5 ? Logic::High : Logic::Low;
                continue;
            }
            ignoredAnalog = true;
        }
        if (ignoredAnalog) result.diagnostics.warn(DiagCode::AnalogIgnoredInFastMode);

        for (const auto& c : circuit.components()) {
            auto* d = dynamic_cast<const DigitalComponent*>(c.get());
            if (!d) continue;
            Instance in;
            in.comp.reset(static_cast<DigitalComponent*>(d->clone().release()));
            in.comp->reset();
            const int idx = static_cast<int>(inst_.size());
            for (int p : d->inputPins()) {
                in.inNets.push_back(nets.netOf(d->pin(p)));
                fanout_[in.inNets.back()].push_back(idx);
                digitalNets_.insert(in.inNets.back());
            }
            int k = 0;
            for (int p : d->outputPins()) {
                in.outNets.push_back(nets.netOf(d->pin(p)));
                drivers_[in.outNets.back()].push_back({idx, k++});
                digitalNets_.insert(in.outNets.back());
            }
            in.driven.assign(in.outNets.size(), Logic::Unknown);
            in.scheduled = in.driven;
            inst_.push_back(std::move(in));
        }
        dropLoose();
    }

    // A clock or a clear without a wire: nobody knows what the part does, so
    // its outputs stay at X.
    void dropLoose() {
        for (auto& in : inst_) {
            const auto inputs = in.comp->inputPins();
            for (int p : in.comp->controlPins()) {
                const auto at = std::find(inputs.begin(), inputs.end(), p) - inputs.begin();
                const std::string& net = in.inNets[size_t(at)];
                in.loose |= !drivers_.count(net) && !forced_.count(net);
            }
        }
    }

    bool empty() const { return inst_.empty(); }

    // Time zero: apply the sources, then let the logic settle without
    // delays (like an operating point).
    void settle() {
        for (auto& in : inst_)
            if (in.comp->isSource()) {
                const auto ev = in.comp->schedule(0.0);
                if (!ev.empty() && ev.front().first == 0.0) in.driven = in.scheduled = ev.front().second;
            }
        for (const auto& n : digitalNets_) levels[n] = netValue(n);
        for (int round = 0; round < 64; ++round) {
            bool changed = false;
            for (auto& in : inst_) {
                if (in.comp->isSource() || in.loose) continue;
                const auto outs = in.comp->evaluate(inputsOf(in));
                for (size_t k = 0; k < outs.size(); ++k)
                    if (outs[k] != in.driven[k]) {
                        in.driven[k] = in.scheduled[k] = outs[k];
                        changed = true;
                    }
            }
            for (const auto& n : digitalNets_) levels[n] = netValue(n);
            if (!changed) break;
        }
        for (const auto& n : digitalNets_) result.digital[n].push_back({0.0, levels[n]});
    }

    // Queues what the sources do with from < time <= to.
    void queueSources(double from, double to) {
        for (size_t i = 0; i < inst_.size(); ++i) {
            if (!inst_[i].comp->isSource()) continue;
            for (const auto& [t, outs] : inst_[i].comp->scheduleBetween(from, to))
                for (size_t k = 0; k < outs.size(); ++k) queue_.push({t, seq_++, int(i), int(k), outs[k]});
        }
    }

    // Moves a logic switch at time t.
    void setSwitch(const std::string& reference, bool high, double t) {
        for (size_t i = 0; i < inst_.size(); ++i)
            if (auto* sw = dynamic_cast<LogicSwitch*>(inst_[i].comp.get()); sw && sw->reference() == reference) {
                sw->setParameter("state", high ? 1.0 : 0.0);
                queue_.push({t, seq_++, int(i), 0, high ? Logic::High : Logic::Low});
            }
    }

    // Handles every event of the next instant, if it is not after `until`.
    bool step(double until) {
        if (queue_.empty() || queue_.top().time > until) return false;
        const double t = now = queue_.top().time;
        std::set<std::string> touched;
        while (!queue_.empty() && queue_.top().time == t) {
            const Event e = queue_.top();
            queue_.pop();
            inst_[e.inst].driven[e.out] = e.value;
            touched.insert(inst_[e.inst].outNets[e.out]);
            ++processed;
        }
        std::set<int> affected;
        for (const auto& n : touched) {
            const Logic v = netValue(n);
            if (v == levels[n]) continue;
            levels[n] = v;
            result.digital[n].push_back({t, v});
            for (int i : fanout_[n]) affected.insert(i);
        }
        for (int i : affected) {
            Instance& in = inst_[i];
            if (in.loose) continue;
            const auto outs = in.comp->evaluate(inputsOf(in));
            for (size_t k = 0; k < outs.size(); ++k)
                if (outs[k] != in.scheduled[k]) {
                    in.scheduled[k] = outs[k];
                    queue_.push({t + in.comp->delay(), seq_++, i, int(k), outs[k]});
                }
        }
        return true;
    }

    // Forgets the distant past of every trace. Afterwards all of them are
    // complete from result.digitalStart on (every trace begins at 0, so one
    // that begins later was cut).
    void trim(double before, std::size_t maxChanges) {
        double start = std::max(result.digitalStart, before);
        for (auto& [net, trace] : result.digital) {
            if (trace.size() > 2 * maxChanges) trace.erase(trace.begin(), trace.end() - long(maxChanges));
            if (!trace.empty() && trace.front().time > 0.0) start = std::max(start, trace.front().time);
        }
        result.digitalStart = start;
        for (auto& [net, trace] : result.digital) {
            // The last change before the start tells the level there.
            auto first = std::upper_bound(trace.begin(), trace.end(), start,
                                          [](double t, const LogicEvent& e) { return t < e.time; });
            if (first - trace.begin() > 1) trace.erase(trace.begin(), first - 1);
        }
    }

    SimulationResult result;
    std::map<std::string, Logic> levels; // net -> level now
    double now = 0.0;
    long processed = 0;

private:
    Logic netValue(const std::string& net) const {
        if (const auto f = forced_.find(net); f != forced_.end()) return f->second;
        const auto d = drivers_.find(net);
        if (d == drivers_.end()) return Logic::HighZ; // no wire brings a level here
        std::vector<Logic> vs;
        for (const auto& [i, o] : d->second) vs.push_back(inst_[i].driven[o]);
        return resolve(vs);
    }
    std::vector<Logic> inputsOf(const Instance& in) {
        std::vector<Logic> v;
        for (const auto& n : in.inNets) v.push_back(levels[n]);
        return v;
    }

    std::vector<Instance> inst_;
    std::map<std::string, Logic> forced_;
    std::map<std::string, std::vector<std::pair<int, int>>> drivers_; // net -> (inst, out)
    std::map<std::string, std::vector<int>> fanout_;                  // net -> inst
    std::set<std::string> digitalNets_;
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> queue_;
    long seq_ = 0;
};

} // namespace

void EventSimulator::requestStop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
}

void EventSimulator::setSwitch(const std::string& reference, bool high) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        switches_[reference] = high;
    }
    wake_.notify_all();
}

SimulationResult EventSimulator::run(const Circuit& circuit, double stopTime) {
    Engine e(circuit);
    e.result.stopTime = stopTime;
    if (e.empty()) return std::move(e.result);
    e.settle();
    e.queueSources(0.0, stopTime);
    while (!stop_ && e.step(stopTime))
        if (e.processed > kMaxEvents) {
            e.result.diagnostics.warn(DiagCode::TooManyEvents);
            break;
        }
    if (stop_) e.result.diagnostics.warn(DiagCode::SimulatorStopped);
    return std::move(e.result);
}

SimulationResult EventSimulator::runLive(const Circuit& circuit, const LiveOptions& options) {
    using Clock = std::chrono::steady_clock;
    using Seconds = std::chrono::duration<double>;
    constexpr double kSlice = 1e-3;  // how far ahead the sources are asked
    constexpr double kMaxLag = 0.05; // further behind than this, real time gives way

    Engine e(circuit);
    if (e.empty()) return std::move(e.result);
    e.settle();

    const auto start = Clock::now();
    const auto wall = [&] { return Seconds(Clock::now() - start).count(); };
    double late = 0.0; // how much the circuit is behind the wall clock for good
    double queued = 0.0, time = 0.0;
    double lastFrame = -1.0, lastTraces = -1.0;

    while (!stop_) {
        {
            std::map<std::string, bool> moved;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                moved.swap(switches_);
            }
            for (const auto& [reference, high] : moved) e.setSwitch(reference, high, time);
        }

        // Catch up with the wall clock, but look at it now and then: a fast
        // circuit must not hold the screen, a switch or Parar.
        double target = wall() - late;
        if (target - time > kMaxLag) {
            late += target - time - kMaxLag;
            target = time + kMaxLag;
        }
        const double deadline = wall() + options.frameInterval / 2;
        bool caughtUp = true;
        while (caughtUp) {
            if (queued < target) {
                const double next = std::min(queued + kSlice, target);
                e.queueSources(queued, next);
                queued = next;
            }
            int n = 0;
            while (e.step(queued))
                if (++n % 256 == 0 && (stop_ || wall() > deadline)) {
                    caughtUp = false;
                    break;
                }
            time = caughtUp ? queued : e.now;
            if (caughtUp && queued >= target) break;
            if (stop_ || wall() > deadline) caughtUp = false;
        }

        if (const double at = wall(); lastFrame < 0 || at - lastFrame >= options.frameInterval) {
            lastFrame = at;
            LiveState state;
            state.time = time;
            state.levels = e.levels;
            if (lastTraces < 0 || at - lastTraces >= options.traceInterval) {
                lastTraces = at;
                e.trim(time - options.history, options.maxChanges);
                state.tracesStart = e.result.digitalStart;
                for (const auto& n : options.traceNets)
                    if (const auto it = e.result.digital.find(n); it != e.result.digital.end()) state.traces[n] = it->second;
            }
            if (options.onState) options.onState(state);
        }
        if (caughtUp) {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait_for(lock, std::chrono::milliseconds(5), [this] { return stop_ || !switches_.empty(); });
        }
    }
    e.trim(time - options.history, options.maxChanges);
    e.result.stopTime = time;
    return std::move(e.result);
}

} // namespace simc::digital

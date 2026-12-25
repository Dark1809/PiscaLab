// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/sim/McuCoSim.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <locale>
#include <sstream>
#include <thread>

namespace simc {
namespace {

constexpr double kOutputSiemens = 1.0 / 25.0;    // output driver, about 25 Ω
constexpr double kInputSiemens = 1e-9;           // input: practically open
constexpr int kSettled = 20;                     // steps before pin voltages are checked

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

McuCoSim::McuCoSim(double step) : step_(step > 0 ? step : 50e-6), ramp_(step_ / 10.0) {}
McuCoSim::~McuCoSim() = default;

void McuCoSim::addChip(const BoxPart& part, const std::vector<std::string>& nodes,
                       std::unique_ptr<mcu::McuBackend> backend) {
    auto c = std::make_unique<Chip>();
    c->reference = part.reference();
    c->mcu = std::move(backend);
    if (part.definition().boardLedKind == BoxDefinition::LedKind::Rgb) c->rgbPin = part.definition().boardLed;
    c->supplyNeeded = part.supplyNeeded();
    const auto nets = part.chipNets(nodes);
    c->pins = part.drivenPins();
    for (const auto& p : c->pins) c->pinNets.push_back(lower(nets.at(p)));
    c->vccNet = lower(nets.at("VCC"));
    c->gndNet = lower(nets.at("GND"));
    c->resetNet = lower(nets.at("RESET"));
    c->arefNet = lower(nets.at("AREF"));
    const auto& pins = part.definition().pins;
    c->hasReset = std::any_of(pins.begin(), pins.end(), [](const BoxPinDef& p) { return p.target == "RESET"; });
    const ChipInfo* chip = chipInfo(part.definition().chip);
    if (chip) c->info = *chip;
    for (const auto& p : c->pins) {
        int ch = -1;
        if (chip && part.definition().adc)
            if (auto it = chip->adc.find(p); it != chip->adc.end()) ch = it->second;
        c->adcChannel.push_back(ch);
    }
    c->inputHigh.assign(c->pins.size(), false);
    c->isOutput.assign(c->pins.size(), false);
    c->outputHigh.assign(c->pins.size(), false);
    c->settling.assign(c->pins.size(), 0);
    c->history.push_back(std::vector<Drive>(c->pins.size())); // interval 0: after reset, all inputs
    for (size_t i = 0; i < c->pins.size(); ++i) {
        sources_[part.levelSource(c->pins[i])] = {c.get(), int(i), true};
        sources_[part.conductanceSource(c->pins[i])] = {c.get(), int(i), false};
    }
    chips_.push_back(std::move(c));
}

void McuCoSim::addDisplay(const Component& part, const std::vector<std::string>& nodes) {
    Shown d;
    d.reference = part.reference();
    d.display = displays::Display::create(part);
    if (!d.display) return;
    for (const auto& n : nodes) d.nets.push_back(lower(n));
    d.driven.assign(d.nets.size(), false);
    d.live = lower(part.liveSource());
    displays_.push_back(std::move(d));
}

void McuCoSim::connectDisplays() {
    const auto none = [](const std::string& net) { return net.empty() || net == "0"; };
    for (auto& c : chips_) {
        c->listeners.clear();
        c->watchedPin.clear();
        c->dataPins.clear();
        if (!c->mcu) continue;
        std::vector<std::string> names;
        for (size_t i = 0; i < c->pins.size(); ++i) {
            std::vector<std::pair<int, int>> who;
            for (size_t d = 0; d < displays_.size(); ++d)
                for (int pin : displays_[d].display->lines())
                    if (!none(c->pinNets[i]) && displays_[d].nets[size_t(pin)] == c->pinNets[i]) who.push_back({int(d), pin});
            if (who.empty()) continue;
            names.push_back(c->pins[i]);
            c->watchedPin.push_back(int(i));
            c->listeners.push_back(std::move(who));
        }
        c->mcu->watchPins(names);
        std::vector<mcu::PinRead> reads;
        for (size_t k = 0; k < displays_.size(); ++k) {
            // Reading an LCD needs its RW and E pins on the chip.
            const Shown& d = displays_[k];
            const auto a = d.display->answer();
            if (!a) continue;
            const auto watch = [&](int pin) {
                for (size_t w = 0; w < c->watchedPin.size(); ++w)
                    if (c->pinNets[size_t(c->watchedPin[w])] == d.nets[size_t(pin)]) return int(w);
                return -1;
            };
            const mcu::PinRead read{watch(a->rw), watch(a->enable)};
            if (read.rw < 0 || read.enable < 0) continue;
            reads.push_back(read);
            for (int pin : a->data)
                for (size_t i = 0; i < c->pins.size(); ++i)
                    if (!none(c->pinNets[i]) && c->pinNets[i] == d.nets[size_t(pin)]) c->dataPins.push_back({int(k), pin, int(i)});
        }
        c->mcu->setReads(reads, [this, chip = c.get()] {
            deliverPins(*chip);
            answerReads(*chip);
        });
    }
    declareBuses();
}

// Only displays with a supply answer on the bus.
void McuCoSim::declareBuses() {
    for (auto& c : chips_) {
        if (!c->mcu) continue;
        std::vector<mcu::I2cDevice> devices;
        c->busDisplay.clear();
        for (size_t d = 0; d < displays_.size(); ++d) {
            const auto bus = displays_[d].display->bus();
            if (!bus || !displays_[d].display->powered()) continue;
            const std::string &sda = displays_[d].nets[size_t(bus->sda)], &scl = displays_[d].nets[size_t(bus->scl)];
            if (sda == "0" || scl == "0" || sda == scl) continue;
            for (size_t i = 0; i < c->pins.size(); ++i)
                for (size_t j = 0; j < c->pins.size(); ++j) {
                    if (c->pinNets[i] != sda || c->pinNets[j] != scl) continue;
                    devices.push_back({c->pins[i], c->pins[j], bus->address, bus->readValue});
                    c->busDisplay.push_back(int(d));
                }
        }
        c->mcu->setI2cDevices(devices);
    }
}

// What the program did to the displays in the interval it has just run.
void McuCoSim::deliverPins(Chip& c) {
    const auto& events = c.mcu->pinEvents();
    for (; c.delivered < events.size(); ++c.delivered) {
        const auto& e = events[c.delivered];
        if (e.pin < 0 || e.pin >= int(c.listeners.size())) continue;
        for (const auto& [d, pin] : c.listeners[size_t(e.pin)]) displays_[size_t(d)].display->line(pin, e.high, c.stepStart + e.at);
    }
}

// The levels that a display being read puts on the pins of the chip.
void McuCoSim::answerReads(Chip& c) {
    for (const auto& p : c.dataPins)
        c.mcu->holdInput(c.pins[size_t(p.pin)], displays_[size_t(p.display)].display->drives(p.displayPin));
}

std::optional<double> McuCoSim::displaySource(const std::string& source) const {
    for (const auto& d : displays_) {
        if (d.live.empty() || source.compare(0, d.live.size() + 1, d.live + "_") != 0) continue;
        const auto a = d.display->answer();
        if (!a) continue;
        const std::string which = source.substr(d.live.size() + 1); // "8", "4" or the number of a data wire: "d0"
        if (which[0] != 'd') return d.display->drives(a->data[which == "8" ? 0 : 4]) ? 1.0 : 0.0;
        return d.display->drives(a->data.at(size_t(which[1] - '0'))).value_or(false) ? d.display->volts() : 0.0;
    }
    return std::nullopt;
}

void McuCoSim::deliver(Chip& c) {
    deliverPins(c);
    for (const auto& m : c.mcu->i2cMessages()) {
        if (m.device < 0 || m.device >= int(c.busDisplay.size())) continue;
        Shown& s = displays_[size_t(c.busDisplay[size_t(m.device)])];
        s.heard = true;
        if (m.start) s.display->busStart();
        for (std::uint8_t b : m.bytes) s.display->busByte(b);
    }
    for (size_t w = 0; w < c.listeners.size(); ++w)
        for (const auto& [d, pin] : c.listeners[w])
        {
            const size_t i = size_t(c.watchedPin[w]);
            displays_[size_t(d)].driven[size_t(pin)] = c.isOutput[i];
            // A pin that became an output without moving has no change to tell.
            if (c.isOutput[i]) displays_[size_t(d)].display->line(pin, c.outputHigh[i], c.stepStart + step_);
        }
}

void McuCoSim::updateDisplays(double time, const double* values, int count) {
    bool changed = false;
    for (auto& d : displays_) {
        std::vector<double> volts;
        volts.reserve(d.idx.size());
        for (int i : d.idx) volts.push_back(i >= 0 && i < count ? values[i] : 0.0);
        const bool was = d.display->powered();
        d.display->circuit(d.last < 0 ? 0.0 : std::max(0.0, time - d.last), volts, d.driven);
        d.last = time;
        if (d.display->powered() != was) {
            changed = true;
            d.upSince = d.display->powered() ? time : -1.0;
            d.heard = false;
        }
    }
    if (changed) declareBuses();
}

// A display problem travels with the voltages of the live callback, so it is
// packed in a number: code + 32 × (address called + 128 × (its address + 128 × supply)).
double McuCoSim::problem(const Shown& d) const {
    const auto& s = *d.display;
    const auto pack = [&](DiagCode code, int called = 0) {
        const auto bus = s.bus();
        const int which = int(code) - int(DiagCode::DisplayUnpowered) + 1;
        return double(which + 32 * (called + 128 * ((bus ? bus->address : 0) + 128 * int(s.usualSupply() * 10 + 0.5))));
    };
    if (s.minSupply() <= 0) return 0; // 7 segments
    if (!s.powered()) return now_ > 0.2 ? pack(DiagCode::DisplayUnpowered) : 0;
    if (s.ready()) return s.noContrast() ? pack(DiagCode::DisplayNoContrast) : 0;
    // Programs often wait before they set up a display.
    if (chips_.empty() || now_ - d.upSince < 1.0) return 0;
    const auto bus = s.bus();
    for (const auto& c : chips_) {
        if (!c->mcu) continue;
        if (!c->mcu->hasFastSignals()) return pack(DiagCode::DisplayOldSimulator);
        if (!bus || d.heard) continue;
        const auto& misses = c->mcu->i2cMisses();
        const auto netOf = [&](const std::string& pin) {
            const auto it = std::find(c->pins.begin(), c->pins.end(), pin);
            return it == c->pins.end() ? std::string() : c->pinNets[size_t(it - c->pins.begin())];
        };
        const std::string &sda = d.nets[size_t(bus->sda)], &scl = d.nets[size_t(bus->scl)];
        for (const auto& m : misses) {
            if (netOf(m.sda) == scl && netOf(m.scl) == sda) return pack(DiagCode::DisplaySwappedWires);
            if (netOf(m.sda) != sda || netOf(m.scl) != scl || m.address == bus->address) continue;
            // A program that looks for devices calls them all.
            if (misses.size() <= 8) return pack(DiagCode::DisplayWrongAddress, m.address);
        }
    }
    if (s.onlyReads()) return pack(DiagCode::DisplayOnlyReads);
    return pack(DiagCode::DisplaySilent);
}

Diagnostic McuCoSim::describe(const std::string& reference, double problem) {
    const long v = long(problem);
    const auto code = DiagCode(int(DiagCode::DisplayUnpowered) + int(v % 32) - 1);
    const auto hex = [](long a) {
        std::ostringstream o;
        o << "0x" << std::uppercase << std::hex << a;
        return o.str();
    };
    std::string detail;
    if (code == DiagCode::DisplayWrongAddress) detail = hex(v / 32 % 128) + "|" + hex(v / 32 / 128 % 128);
    if (code == DiagCode::DisplayUnpowered) detail = v / 32 / 128 / 128 > 40 ? "5" : "3.3";
    return {Severity::Warning, code, reference, detail};
}

std::map<std::string, DisplayFrame> McuCoSim::frames() const {
    std::map<std::string, DisplayFrame> all;
    for (const auto& d : displays_) all[d.reference] = d.display->frame(now_);
    return all;
}

void McuCoSim::begin(const std::vector<std::string>& names) {
    names_ = names;
    auto index = [&](const std::string& n) {
        if (n == "0") return -2; // ground: always 0 V
        const auto it = std::find(names_.begin(), names_.end(), n);
        return it == names_.end() ? -1 : int(it - names_.begin());
    };
    timeIdx_ = index("time");
    for (auto& c : chips_) {
        c->pinIdx.clear();
        for (const auto& n : c->pinNets) c->pinIdx.push_back(index(n));
        c->vccIdx = index(c->vccNet);
        c->gndIdx = index(c->gndNet);
        c->resetIdx = index(c->resetNet);
        c->arefIdx = index(c->arefNet);
    }
    for (auto& d : displays_) {
        d.idx.clear();
        for (const auto& n : d.nets) d.idx.push_back(index(n));
    }
    connectDisplays();
}

double McuCoSim::value(const Snapshot* s, int idx, double fallback) const {
    if (idx == -2) return 0.0;
    if (!s || idx < 0 || idx >= int(s->values.size())) return fallback;
    return s->values[idx];
}

const McuCoSim::Snapshot* McuCoSim::snapshotAt(double t) const {
    const Snapshot* best = nullptr;
    for (const auto& s : snapshots_) {
        if (s.time <= t + step_ * 1e-6) best = &s;
        else break;
    }
    if (!best && !snapshots_.empty()) best = &snapshots_.front();
    return best;
}

void McuCoSim::ensure(Chip& c, long k) {
    while (c.first + long(c.history.size()) - 1 < k) {
        const long j = c.first + long(c.history.size()); // interval to compute
        const Snapshot* s = snapshotAt(double(j - 1) * step_);
        const double gnd = value(s, c.gndIdx, 0.0);
        const double vcc = value(s, c.vccIdx, 0.0) - gnd;
        const bool powered = vcc >= c.info.minSupply;
        const bool resetLow = c.hasReset && value(s, c.resetIdx, vcc + gnd) - gnd < c.info.inputLow * vcc;
        c.maxVcc = std::max(c.maxVcc, vcc);
        std::vector<Drive> next(c.pins.size());
        if (!powered || resetLow || !c.mcu || c.crashed) {
            // Held in reset: every pin is an input until it runs again.
            if (c.mcu && !c.held) c.mcu->reset();
            c.held = true;
            std::fill(c.isOutput.begin(), c.isOutput.end(), false);
            std::fill(c.settling.begin(), c.settling.end(), 0);
            for (size_t w = 0; w < c.listeners.size(); ++w)
                for (const auto& [d, pin] : c.listeners[w]) displays_[size_t(d)].driven[size_t(pin)] = false;
        } else {
            c.held = false;
            c.everPowered = true;
            const double aref = c.arefIdx >= 0 ? value(s, c.arefIdx, vcc + gnd) - gnd : vcc;
            c.mcu->setSupply(vcc, aref > 1.0 ? aref : vcc);
            // A display being read holds its wires, and an old simulator that
            // cannot ask for them in time gets "ready".
            std::vector<std::optional<bool>> held(c.dataPins.empty() ? 0 : c.pins.size());
            for (const auto& p : c.dataPins)
                if (const auto level = displays_[size_t(p.display)].display->drives(p.displayPin)) held[size_t(p.pin)] = level;
                else if (!c.mcu->canAsk()) held[size_t(p.pin)] = false;
            for (size_t i = 0; i < c.pins.size(); ++i) {
                const double v = value(s, c.pinIdx[i], gnd) - gnd;
                const std::string& p = c.pins[i];
                if (c.info.maxAbovePin > 0 && j > kSettled && !c.isOutput[i] && v - vcc > c.maxOver) {
                    c.maxOver = v - vcc;
                    c.overPin = p;
                    c.overVolts = v;
                }
                if (c.adcChannel[i] >= 0) c.mcu->setAnalog(c.adcChannel[i], v);
                if (c.isOutput[i]) continue;
                // Schmitt-trigger inputs, as in the datasheet.
                if (v > c.info.inputHigh * vcc) c.inputHigh[i] = true;
                else if (v < c.info.inputLow * vcc) c.inputHigh[i] = false;
                const bool high = c.inputHigh[i];
                if (!held.empty() && held[i]) {
                    c.settling[i] = 0;
                    c.mcu->setInput(p, *held[i]);
                    continue;
                }
                if (c.settling[i] == 0) {
                    c.mcu->setInput(p, high);
                } else if (--c.settling[i] == 0) {
                    c.mcu->settleInput(p, high);
                } // else: this voltage is older than the pull resistor
            }
            c.stepStart = double(j - 1) * step_;
            c.delivered = 0;
            if (!c.mcu->runFor(step_)) {
                c.crashed = true;
                c.crashedAt = double(j) * step_;
            }
            const auto states = c.mcu->pins();
            for (size_t i = 0; i < c.pins.size(); ++i) {
                for (const auto& st : states) {
                    if (st.name != c.pins[i]) continue;
                    c.isOutput[i] = st.output;
                    c.outputHigh[i] = st.high;
                    const double pull = 1.0 / c.info.pullOhms;
                    if (st.output) next[i] = {st.level >= 0 ? st.level : st.high ? 1.0 : 0.0, kOutputSiemens};
                    else if (st.pullup) next[i] = {1.0, pull};
                    else if (st.pulldown) next[i] = {0.0, pull};
                    else next[i] = {0.0, kInputSiemens};
                    // The circuit gets the pull resistor in the next interval,
                    // so what it says about the pin until then would look like
                    // a pressed button. The ESP32
                    // takes its levels only from the circuit.
                    const Drive& before = c.history.back()[i];
                    if (st.output || c.info.esp) c.settling[i] = 0;
                    else if ((st.pullup || st.pulldown) &&
                             (before.conductance != next[i].conductance || before.level != next[i].level))
                        c.settling[i] = 2;
                    // Keep the instant of the edge: a servo pulse is measured
                    // much finer than the sync step.
                    next[i].start = std::clamp(st.edge, 0.0, step_ - ramp_);
                    break;
                }
            }
            deliver(c);
            c.serial += c.mcu->serialRead();
        }
        c.history.push_back(std::move(next));
    }
}

double McuCoSim::sourceValue(const std::string& source, double time) {
    const auto it = sources_.find(source);
    if (it == sources_.end()) {
        // A switch or potentiometer the user operates.
        double target = 0.0;
        bool known = false;
        for (auto& c : chips_) ensure(*c, std::max(0L, long(std::floor(time / step_ + 1e-6))));
        if (const auto v = displaySource(source)) {
            target = *v;
            known = true;
        } else if (external_)
            if (const auto v = external_(source)) {
                target = *v;
                known = true;
            }
        auto [r, fresh] = live_ramps_.try_emplace(source);
        LiveRamp& ramp = r->second;
        if (fresh) ramp = {target, target, 0.0};
        auto at = [&](double t) {
            const double f = std::clamp((t - ramp.start) / ramp_, 0.0, 1.0);
            return ramp.from + (ramp.to - ramp.from) * f;
        };
        if (known && target != ramp.to) {
            // Ramps in from the next sync instant, so ngspice sees no jump.
            const double now = at(time);
            ramp = {now, target, (std::floor(time / step_ + 1e-6) + 1.0) * step_};
        }
        return at(time);
    }
    Chip& c = *it->second.chip;
    const long k = std::max(0L, long(std::floor(time / step_ + 1e-6)));
    ensure(c, k);
    const long first = c.first;
    const long ki = std::max(k, first);
    const Drive cur = c.history[ki - first][it->second.pin];
    const Drive prev = ki > first ? c.history[ki - 1 - first][it->second.pin] : cur;
    const double frac = std::clamp((time - double(k) * step_ - cur.start) / ramp_, 0.0, 1.0);
    // The conductance ramps on a log scale (it spans 1 nS to 40 mS).
    if (it->second.level) return prev.level + (cur.level - prev.level) * frac;
    if (frac >= 1.0 || prev.conductance == cur.conductance) return cur.conductance;
    return std::exp(std::log(prev.conductance) + (std::log(cur.conductance) - std::log(prev.conductance)) * frac);
}

double McuCoSim::maxStep(double time) {
    const long k = std::max(0L, long(std::floor(time / step_ + 1e-6)));
    const double start = double(k) * step_;
    const double tiny = step_ * 1e-6;
    // Land on both ends of the ramp of every pin that changes in this
    // interval, and otherwise on the end of the interval.
    double target = start + step_;
    const auto landOn = [&](double t) {
        if (t > time + tiny) target = std::min(target, t);
    };
    for (auto& c : chips_) {
        ensure(*c, k);
        const long i = k - c->first;
        if (i < 1 || i >= long(c->history.size())) continue;
        const auto& a = c->history[i];
        const auto& b = c->history[i - 1];
        for (size_t p = 0; p < a.size(); ++p) {
            if (a[p].level == b[p].level && a[p].conductance == b[p].conductance) continue;
            landOn(start + a[p].start);
            landOn(start + a[p].start + ramp_);
        }
    }
    if (rampActive(start)) landOn(start + ramp_);
    return std::max(target - time, tiny);
}

bool McuCoSim::rampActive(double kStart) const {
    for (const auto& [name, r] : live_ramps_)
        if (std::abs(r.start - kStart) < step_ * 1e-6 && r.from != r.to) return true;
    return false;
}

void McuCoSim::accepted(const double* values, int count) {
    if (timeIdx_ < 0 || timeIdx_ >= count) return;
    const double t = values[timeIdx_];
    snapshots_.push_back({t, std::vector<double>(values, values + count)});

    now_ = t;
    stored_ += count;
    updateDisplays(t, values, count);

    // Forget what ngspice can no longer ask for: it never goes back before
    // the last accepted point.
    const long kNow = long(std::floor(t / step_ + 1e-6));
    double oldestNeeded = t;
    for (auto& c : chips_) {
        while (c->history.size() > 2 && c->first < kNow - 1) {
            c->history.pop_front();
            ++c->first;
        }
        const long computed = c->first + long(c->history.size()) - 1;
        oldestNeeded = std::min(oldestNeeded, double(computed) * step_);
    }
    while (snapshots_.size() > 2 && snapshots_[1].time <= oldestNeeded) snapshots_.pop_front();

    const auto now = std::chrono::steady_clock::now();
    if (!started_) {
        started_ = true;
        wallStart_ = now;
    }
    const double wall = std::chrono::duration<double>(now - wallStart_).count();
    if (live_ && (lastLive_ < 0 || wall - lastLive_ >= liveInterval_)) {
        lastLive_ = wall;
        std::map<std::string, double> volts;
        for (int i = 0; i < count && i < int(names_.size()); ++i)
            if (i != timeIdx_ && names_[i].find('#') == std::string::npos) volts[names_[i]] = values[i];
        extras(volts);
        if (frames_ && !displays_.empty()) frames_(frames());
        live_(t, volts);
    }
    // Interactive mode: no faster than the clock on the wall.
    if (realTime_ && t > wall) std::this_thread::sleep_for(std::chrono::duration<double>(std::min(t - wall, 0.05)));
}

void McuCoSim::extras(std::map<std::string, double>& values) const {
    for (const auto& c : chips_) {
        if (!c->mcu) continue;
        if (const int colour = c->rgbPin.empty() || c->held ? -1 : c->mcu->ledColour(c->rgbPin); colour >= 0)
            values[colourName(c->reference)] = colour;
        // Not at once: a supply may take a moment to rise.
        if (!c->everPowered && double(c->first + long(c->history.size())) * step_ > 0.2) values[powerName(c->reference)] = 1.0;
        if (c->mcu->needsRadio()) values[radioName(c->reference)] = 1.0;
    }
    for (const auto& d : displays_)
        if (const double p = problem(d); p > 0) values[displayName(d.reference)] = p;
}

void McuCoSim::finish(SimulationResult& result) {
    extras(result.extras);
    result.displays = frames();
    for (const auto& d : displays_)
        if (const double p = problem(d); p > 0) {
            const Diagnostic w = describe(d.reference, p);
            result.diagnostics.warn(w.code, w.subject, w.detail);
        }
    for (const auto& c : chips_) {
        if (!c->mcu) continue;
        const ChipInfo& i = c->info;
        const auto n = [](double v) {
            std::ostringstream o;
            o.imbue(std::locale::classic());
            o << v;
            return o.str();
        };
        if (!c->everPowered)
            result.diagnostics.warn(DiagCode::McuUnpowered, c->reference, c->supplyNeeded);
        if (i.maxSupply > 0 && c->maxVcc > i.maxSupply + 0.01)
            result.diagnostics.warn(DiagCode::McuOvervoltage, c->reference, "VCC|" + n(c->maxVcc) + "|" + n(i.maxSupply));
        if (!c->overPin.empty() && c->maxOver > i.maxAbovePin + 0.01)
            result.diagnostics.warn(DiagCode::McuOvervoltage, c->reference,
                                    c->overPin + "|" + n(c->overVolts) + "|" + n(c->overVolts - c->maxOver + i.maxAbovePin));
        if (c->crashedAt >= 0) result.diagnostics.warn(DiagCode::McuStopped, c->reference, n(c->crashedAt));
        if (c->mcu->needsRadio()) result.diagnostics.warn(DiagCode::McuNoRadio, c->reference, i.label);
        std::string serial = c->serial + c->mcu->serialRead();
        if (!serial.empty()) result.log += "\n--- Serial de " + c->reference + " ---\n" + serial + "\n";
        result.serial[c->reference] += serial;
    }
}

} // namespace simc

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
#include <iterator>
#include <locale>
#include <set>
#include <sstream>
#include <thread>
#include <utility>

namespace simc {
namespace {

constexpr double kOutputSiemens = 1.0 / 25.0;    // output driver, about 25 Ω
constexpr double kInputSiemens = 1e-9;           // input: practically open
constexpr int kSettled = 20;                     // steps before pin voltages are checked
constexpr size_t kMaxCrossings = 64;             // level changes in one interval that are followed
constexpr double kThrough = 22e3;                 // resistor that a signal still gets through (ohms)
constexpr double kLook = 10e-6;                  // how often a wire is looked at while a sensor waits
constexpr double kShortest = 0.2e-6;             // piece of an interval that is worth running
constexpr double kSlice = 2e-6;                   // chips with wires between them take turns this often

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
    c->averaged.assign(c->pins.size(), false);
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

void McuCoSim::addResistor(const std::string& nodeA, const std::string& nodeB, double ohms) {
    if (ohms <= kThrough) resistors_.push_back({lower(nodeA), lower(nodeB), ohms});
}

std::string McuCoSim::throughResistor(const std::string& net) const {
    const auto onChip = [this](const std::string& n) {
        return std::any_of(chips_.begin(), chips_.end(), [&](const auto& c) { return std::find(c->pinNets.begin(), c->pinNets.end(), n) != c->pinNets.end(); });
    };
    if (net.empty() || net == "0" || onChip(net)) return net;
    const Resistor* best = nullptr;
    for (const auto& r : resistors_) {
        if (r.a != net && r.b != net) continue;
        const std::string& other = r.a == net ? r.b : r.a;
        if (other != "0" && onChip(other) && (!best || r.ohms < best->ohms)) best = &r;
    }
    return !best ? net : best->a == net ? best->b : best->a;
}

// A value of a part as the user has it now.
std::function<double(const std::string&)> McuCoSim::liveValue(const std::shared_ptr<Component>& part) const {
    std::vector<std::string> keys;
    for (const auto& info : part->parameters()) keys.push_back(info.key);
    return [this, live = lower(part->liveSource()), keys, part](const std::string& key) {
        const auto i = size_t(std::find(keys.begin(), keys.end(), key) - keys.begin());
        if (external_ && !live.empty() && i < keys.size())
            if (const auto v = external_(Component::liveSourceName(live, i))) return *v;
        return part->parameter(key).value_or(0.0);
    };
}

void McuCoSim::addBusModule(const Component& part, const std::vector<std::string>& nodes, const ChipMemory* kept) {
    OnBus m;
    m.part = std::shared_ptr<Component>(part.clone());
    m.part->setLiveSource(part.liveSource()); // a clone has none
    m.module = BusModule::create(part, liveValue(m.part), [this] { return chipTime_; });
    if (!m.module) return;
    if (kept) m.module->setMemory(*kept);
    m.reference = part.reference();
    m.address = displayAddress(part);
    for (const auto& n : nodes) m.nets.push_back(lower(n));
    busModules_.push_back(std::move(m));
}

void McuCoSim::addSdCard(const Component& part, const std::vector<std::string>& nodes, const ChipMemory* kept) {
    OnSpi c;
    c.reference = part.reference();
    c.card = std::make_unique<SdCard>([this] { return chipTime_; });
    if (kept) c.card->setMemory(*kept);
    for (const auto& n : nodes) c.nets.push_back(lower(n));
    cards_.push_back(std::move(c));
}

void McuCoSim::addSensor(const Component& part, const std::vector<std::string>& nodes) {
    Probe p;
    p.part = std::shared_ptr<Component>(part.clone());
    p.part->setLiveSource(part.liveSource()); // a clone has none
    p.sensor = Sensor::create(part, liveValue(p.part));
    if (!p.sensor) return;
    p.reference = part.reference();
    for (const auto& n : nodes) p.nets.push_back(lower(n));
    p.output = sensorOutput(lower(part.liveSource()));
    sensors_.push_back(std::move(p));
}

void McuCoSim::addKeypad(const Component& part, const std::vector<std::string>& nodes) {
    Keypad k{part.reference(), lower(part.liveSource()), part.liveValues(), {}};
    for (const auto& n : nodes) k.nets.push_back(lower(n));
    keypads_.push_back(std::move(k));
}

// Tells the chip which of its pins are on a keypad, and which ones the keys
// that are down join.
void McuCoSim::joinKeys(Chip& c) {
    if (keypads_.empty()) return;
    std::vector<std::string> pins;
    mcu::McuBackend::Contacts keys;
    for (const auto& k : keypads_) {
        std::vector<std::string> on(k.nets.size()); // pin of the chip on each line
        for (size_t line = 0; line < k.nets.size(); ++line)
            for (size_t i = 0; i < c.pins.size() && k.nets[line] != "0"; ++i)
                if (c.pinNets[i] == k.nets[line]) on[line] = c.pins[i];
        std::vector<bool> outside(on.size()); // joined with something that is not this chip
        for (int pass = 0; pass < 4; ++pass)
            for (size_t i = 0; i < k.keys.size(); ++i) {
                const auto v = external_ ? external_(Component::liveSourceName(k.live, i)) : std::nullopt;
                if (v.value_or(k.keys[i]) < 0.5) continue;
                const size_t row = i / 4, column = 4 + i % 4;
                if (pass == 0 && !on[row].empty() && !on[column].empty()) keys.push_back({on[row], on[column]});
                if (on[row].empty() || on[column].empty() || outside[row] || outside[column]) outside[row] = outside[column] = true;
            }
        for (size_t line = 0; line < on.size(); ++line)
            if (!on[line].empty() && !outside[line]) pins.push_back(on[line]);
    }
    keys.erase(std::remove_if(keys.begin(), keys.end(),
                              [&](const auto& k) { return std::find(pins.begin(), pins.end(), k.first) == pins.end(); }),
               keys.end());
    if (pins == c.keyPins && keys == c.keys) return;
    c.keyPins = pins;
    c.keys = keys;
    c.mcu->setContacts(pins, keys);
}

bool McuCoSim::joinedWire(const std::string& from, const std::string& to) const {
    if (from.empty() || to.empty() || from == "0" || to == "0") return false;
    return from == to || std::any_of(resistors_.begin(), resistors_.end(),
                                     [&](const Resistor& r) { return (r.a == from && r.b == to) || (r.a == to && r.b == from); });
}

// Which pins of the chips are on the same wire.
void McuCoSim::connectLinks() {
    linked_.clear();
    for (auto& c : chips_) {
        c->linked = false;
        c->inbound.clear();
        c->links.assign(c->pins.size(), {}); // by pin here; connectDisplays() puts them by watched pin
    }
    const auto fits = [](const Chip& c) { return c.mcu && c.mcu->talksOnWires(); };
    for (auto& from : chips_)
        for (auto& to : chips_) {
            if (!fits(*from) || !fits(*to) || from->gndNet != to->gndNet) continue;
            for (size_t i = 0; i < from->pins.size(); ++i)
                for (size_t j = 0; j < to->pins.size(); ++j) {
                    if ((from == to && i == j) || !joinedWire(from->pinNets[i], to->pinNets[j])) continue;
                    auto at = std::find_if(to->inbound.begin(), to->inbound.end(), [&](const auto& in) { return in.pin == int(j); });
                    if (at == to->inbound.end()) at = to->inbound.insert(at, Chip::Inbound{int(j), {}, -1.0, false});
                    from->links[i].push_back({to.get(), int(at - to->inbound.begin())});
                    from->linked = to->linked = true;
                }
        }
    for (auto& c : chips_)
        if (c->linked) linked_.push_back(c.get());
    // The I2C hardware of two chips on the same two wires.
    const auto bus = [](const Chip& c) {
        const auto [sda, scl] = c.mcu->i2cPins();
        const auto netOf = [&c](const std::string& name) {
            const auto it = std::find(c.pins.begin(), c.pins.end(), name);
            return it == c.pins.end() ? std::string() : c.pinNets[size_t(it - c.pins.begin())];
        };
        return std::pair{netOf(sda), netOf(scl)};
    };
    for (Chip* c : linked_) {
        std::vector<mcu::I2cPeer> peers;
        for (Chip* other : linked_) {
            const auto its = bus(*other);
            if (other == c || c->gndNet != other->gndNet) continue;
            if (!c->mcu->wholeSteps()) {
                const auto mine = bus(*c);
                if (joinedWire(mine.first, its.first) && joinedWire(mine.second, its.second)) {
                    const auto [sda, scl] = c->mcu->i2cPins();
                    peers.push_back({other->mcu.get(), sda, scl});
                }
                continue;
            }
            // The program of this one chooses its pins.
            for (size_t i = 0; i < c->pins.size(); ++i)
                for (size_t j = 0; j < c->pins.size(); ++j)
                    if (joinedWire(c->pinNets[i], its.first) && joinedWire(c->pinNets[j], its.second))
                        peers.push_back({other->mcu.get(), c->pins[i], c->pins[j]});
        }
        c->mcu->setI2cPeers(peers, [this, master = c](mcu::McuBackend& other, double at) { meet(*master, other, at); });
    }
    connectSpi();
}

// The SPI hardware passes whole bytes: the answer comes back in the same clock
// edges, which a delay of a slice between the chips would ruin.
void McuCoSim::connectSpi() {
    const auto netOf = [](const Chip& c, const std::string& pin) {
        const auto it = std::find(c.pins.begin(), c.pins.end(), pin);
        return it == c.pins.end() ? std::string() : c.pinNets[size_t(it - c.pins.begin())];
    };
    for (auto& c : chips_) {
        if (!c->mcu) continue;
        const auto mine = c->mcu->spiPins();
        const bool any = c->mcu->anySpiPins();
        if (mine.sck.empty() && !any) continue;
        // The pin of this chip that works a select wire. Its own SS only counts
        // as an output, so any other comes first.
        const auto selector = [&](const std::string& net) {
            std::string found;
            for (size_t i = 0; i < c->pins.size(); ++i)
                if (joinedWire(c->pinNets[i], net) && (found.empty() || found == mine.ss)) found = c->pins[i];
            return found;
        };
        std::vector<mcu::SpiPartner> partners;
        const auto add = [&](const std::string& mosi, const std::string& miso, const std::string& sck, const std::string& ss,
                             mcu::SpiPartner p) {
            p.select = selector(ss);
            if (any) {
                p.mosi = selector(mosi);
                p.miso = selector(miso);
                p.sck = selector(sck);
                if (!p.sck.empty()) partners.push_back(std::move(p));
                return;
            }
            if (!joinedWire(netOf(*c, mine.sck), sck)) return;
            p.hears = joinedWire(netOf(*c, mine.mosi), mosi);
            p.answers = joinedWire(netOf(*c, mine.miso), miso);
            partners.push_back(std::move(p));
        };
        for (auto& card : cards_)
            add(card.nets[3], card.nets[2], card.nets[4], card.nets[5], {card.card.get(), nullptr, {}, {}, {}, {}, true, true});
        if (c->linked)
            for (Chip* other : linked_) {
                const auto its = other->mcu->spiPins();
                if (other == c.get() || other->gndNet != c->gndNet || its.sck.empty()) continue;
                add(netOf(*other, its.mosi), netOf(*other, its.miso), netOf(*other, its.sck), netOf(*other, its.ss),
                    {nullptr, other->mcu.get(), {}, {}, {}, {}, true, true});
            }
        c->mcu->setSpiPartners(partners, [this, master = c.get()](mcu::McuBackend& other, double at) { meet(*master, other, at); });
    }
}

void McuCoSim::meet(const Chip& master, mcu::McuBackend& other, double at) {
    if (!linkedSteps_) return;
    const double time = chipTime_;
    for (Step& s : *linkedSteps_)
        if (s.chip->mcu.get() == &other && !s.busy) advance(s, master.stepStart + at);
    chipTime_ = time;
}

void McuCoSim::connectDisplays() {
    const auto none = [](const std::string& net) { return net.empty() || net == "0"; };
    for (auto& p : sensors_) {
        p.chip = nullptr;
        const std::string& wire = p.nets[size_t(p.sensor->inputPin())];
        for (auto& c : chips_)
            for (size_t i = 0; i < c->pins.size() && !p.chip && c->mcu; ++i)
                if (!none(wire) && c->pinNets[i] == wire) {
                    p.chip = c.get();
                    p.pin = int(i);
                }
        p.lag = p.chip ? step_ : 0.0;
    }
    connectLinks();
    std::vector<std::vector<std::string>> wires; // of each display, where the chips are
    for (const auto& d : displays_) {
        wires.push_back(d.nets);
        for (int pin : d.display->lines()) wires.back()[size_t(pin)] = throughResistor(d.nets[size_t(pin)]);
    }
    for (auto& c : chips_) {
        c->listeners.clear();
        c->watchedPin.clear();
        c->dataPins.clear();
        if (!c->mcu) continue;
        std::vector<std::string> names;
        const auto wired = std::exchange(c->links, {});
        for (size_t i = 0; i < c->pins.size(); ++i) {
            std::vector<std::pair<int, int>> who;
            for (size_t d = 0; d < displays_.size(); ++d)
                for (int pin : displays_[d].display->lines())
                    if (!none(c->pinNets[i]) && wires[d][size_t(pin)] == c->pinNets[i]) who.push_back({int(d), pin});
            const bool sensor = std::any_of(sensors_.begin(), sensors_.end(),
                                            [&](const Probe& p) { return p.chip == c.get() && p.pin == int(i); });
            if (who.empty() && !sensor && wired[i].empty()) continue;
            c->links.push_back(wired[i]);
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
        if (c->mcu->talksOnWires())
            for (const auto& m : busModules_) {
                if (!m.module->powered()) continue;
                const std::string &scl = m.nets[2], &sda = m.nets[3];
                if (sda == "0" || scl == "0" || sda == scl) continue;
                for (size_t i = 0; i < c->pins.size(); ++i)
                    for (size_t j = 0; j < c->pins.size(); ++j) {
                        if (c->pinNets[i] != sda || c->pinNets[j] != scl) continue;
                        devices.push_back({c->pins[i], c->pins[j], m.address, 0, m.module.get()});
                        c->busDisplay.push_back(-1);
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
        if (e.burst >= 0) deliverBurst(c, c.mcu->spiBursts()[size_t(e.burst)], c.stepStart + e.at);
        if (e.pin < 0 || e.pin >= int(c.listeners.size())) continue;
        for (const auto& [d, pin] : c.listeners[size_t(e.pin)]) displays_[size_t(d)].display->line(pin, e.high, c.stepStart + e.at);
    }
}

void McuCoSim::deliverBurst(Chip& c, const mcu::SpiBurst& burst, double time) {
    using Listeners = std::vector<std::pair<int, int>>;
    static const Listeners nobody;
    const auto on = [&](int watch) -> const Listeners& {
        return watch >= 0 && watch < int(c.listeners.size()) ? c.listeners[size_t(watch)] : nobody;
    };
    const Listeners &clock = on(burst.clock), &data = on(burst.data);
    // Wired as it should be, a display takes them all at once.
    std::set<int> done;
    for (const auto& [d, pin] : clock) {
        const auto spi = displays_[size_t(d)].display->spi();
        if (!spi || pin != spi->clock || std::find(data.begin(), data.end(), std::pair(d, spi->data)) == data.end()) continue;
        displays_[size_t(d)].display->bits(burst.bytes.data(), burst.count);
        done.insert(d);
    }
    const auto others = [&](const Listeners& all) {
        Listeners left;
        std::copy_if(all.begin(), all.end(), std::back_inserter(left), [&](const auto& l) { return !done.count(l.first); });
        return left;
    };
    const Listeners clockLeft = others(clock), dataLeft = others(data);
    if (clockLeft.empty() && dataLeft.empty()) return;
    const auto move = [&](const Listeners& all, bool high) {
        for (const auto& [d, pin] : all) displays_[size_t(d)].display->line(pin, high, time);
    };
    for (int i = 0; i < burst.count; ++i) {
        move(dataLeft, burst.bytes[size_t(i / 8)] >> (7 - i % 8) & 1);
        move(clockLeft, true);
        move(clockLeft, false);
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

void McuCoSim::deliverBus(Chip& c) {
    const auto& messages = c.mcu->i2cMessages();
    for (; c.busDelivered < messages.size(); ++c.busDelivered) {
        const auto& m = messages[c.busDelivered];
        if (m.device < 0 || m.device >= int(c.busDisplay.size()) || c.busDisplay[size_t(m.device)] < 0) continue;
        Shown& s = displays_[size_t(c.busDisplay[size_t(m.device)])];
        s.heard = true;
        if (m.start) s.display->busStart();
        for (std::uint8_t b : m.bytes) s.display->busByte(b);
    }
}

// The levels at the end of an interval.
void McuCoSim::deliver(Chip& c) {
    for (size_t w = 0; w < c.listeners.size(); ++w)
        for (const auto& [d, pin] : c.listeners[w])
        {
            const size_t i = size_t(c.watchedPin[w]);
            displays_[size_t(d)].driven[size_t(pin)] = c.isOutput[i];
            // A pin that became an output without moving has no change to tell.
            // One that moved a lot told them all, and only its average is known here.
            if (c.isOutput[i] && !c.averaged[i]) displays_[size_t(d)].display->line(pin, c.outputHigh[i], c.stepEnd);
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

void McuCoSim::updateSensors(double time, const double* values, int count) {
    bool changed = false;
    for (auto& m : busModules_) {
        const auto volts = [&](int pin) {
            const int i = m.idx[size_t(pin)];
            return i >= 0 && i < count ? values[i] : 0.0;
        };
        const bool before = m.module->powered();
        chipTime_ = time;
        m.module->supply(volts(0) - volts(1));
        if (m.module->powered() == before) continue;
        changed = true;
        m.upSince = time;
    }
    if (changed) declareBuses();
    for (auto& m : cards_) {
        const auto volts = [&](int pin) {
            const int i = m.idx[size_t(pin)];
            return i >= 0 && i < count ? values[i] : 0.0;
        };
        const bool before = m.card->powered();
        const double vcc = volts(1) - volts(0);
        m.card->supply(vcc);
        m.card->chipSelect(volts(5) - volts(0) < std::min(0.8, 0.3 * vcc));
        if (m.card->powered() != before) m.upSince = time;
    }
    for (auto& p : sensors_) {
        const auto volts = [&](int pin) {
            const int i = p.idx[size_t(pin)];
            return i >= 0 && i < count ? values[i] : 0.0;
        };
        Sensor& s = *p.sensor;
        const double gnd = volts(s.groundPin()), supply = volts(s.supplyPin()) - gnd, v = volts(s.inputPin()) - gnd;
        s.supply(time, supply);
        // Logic levels of 5 V parts: a chip of 3.3 V drives them well.
        const double limit = p.level ? 0.8 : 2.0;
        const bool high = p.level ? v > limit : v >= limit;
        if (high && s.sharedWire()) s.idleHigh();
        if (high != p.level) {
            p.level = high;
            const double f = v == p.lastVolts ? 1.0 : std::clamp((limit - p.lastVolts) / (v - p.lastVolts), 0.0, 1.0);
            if (!p.chip) s.input(p.lastTime + f * (time - p.lastTime), high);
        }
        p.lastTime = time;
        p.lastVolts = v;
        s.forget(time - p.lag - 2 * step_);
    }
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
    if (const double v = s.tooHigh(); v > 0) return pack(DiagCode::DisplayTooHigh, std::min(127, int(v * 10 + 0.5)));
    if (s.ready()) return s.noContrast() ? pack(DiagCode::DisplayNoContrast) : 0;
    // Programs often wait before they set up a display.
    if (chips_.empty() || now_ - d.upSince < 1.0) return 0;
    const auto bus = s.bus();
    for (const auto& c : chips_) {
        if (!c->mcu) continue;
        if (!c->mcu->hasFastSignals() || (s.spi() && !c->mcu->hasSpi())) return pack(DiagCode::DisplayOldSimulator);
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

double McuCoSim::problem(const Probe& p) const {
    if (p.sensor->powered() || now_ < 0.2) return 0;
    return double(int(DiagCode::SensorUnpowered) - int(DiagCode::DisplayUnpowered) + 1 +
                  32 * 128 * 128 * int(p.sensor->usualSupply() * 10 + 0.5));
}

double McuCoSim::problem(const OnBus& m) const {
    const auto pack = [](DiagCode code, long one = 0, long two = 0, long more = 0) {
        return double(int(code) - int(DiagCode::DisplayUnpowered) + 1 + 32 * (one + 128 * (two + 128 * more)));
    };
    if (!m.module->powered()) return now_ > 0.2 ? pack(DiagCode::SensorUnpowered, 0, 0, long(m.module->usualSupply() * 10 + 0.5)) : 0;
    if (m.module->heard() || chips_.empty() || now_ - m.upSince < 1.0) return 0;
    const std::string &scl = m.nets[2], &sda = m.nets[3];
    for (const auto& c : chips_) {
        if (!c->mcu) continue;
        const auto netOf = [&](const std::string& pin) {
            const auto it = std::find(c->pins.begin(), c->pins.end(), pin);
            return it == c->pins.end() ? std::string() : c->pinNets[size_t(it - c->pins.begin())];
        };
        const auto has = [&](const std::string& net) { return net != "0" && std::find(c->pinNets.begin(), c->pinNets.end(), net) != c->pinNets.end(); };
        if (!c->mcu->talksOnWires() && has(sda) && has(scl)) return pack(DiagCode::WiresOldSimulator);
        const auto& misses = c->mcu->i2cMisses();
        for (const auto& miss : misses) {
            if (netOf(miss.sda) == scl && netOf(miss.scl) == sda) return pack(DiagCode::BusSwappedWires);
            if (netOf(miss.sda) == sda && netOf(miss.scl) == scl && miss.address != m.address && misses.size() <= 8)
                return pack(DiagCode::BusWrongAddress, miss.address, m.address);
        }
    }
    return pack(DiagCode::BusSilent);
}

double McuCoSim::problem(const OnSpi& m) const {
    const auto pack = [](DiagCode code, long more = 0) {
        return double(int(code) - int(DiagCode::DisplayUnpowered) + 1 + 32 * 128 * 128 * more);
    };
    if (!m.card->powered()) return now_ > 0.2 ? pack(DiagCode::SensorUnpowered, 50) : 0;
    if (m.card->heard() || chips_.empty() || now_ - m.upSince < 1.0) return 0;
    for (const auto& c : chips_) {
        if (!c->mcu) continue;
        const auto its = c->mcu->spiPins();
        const auto joined = [&](const std::string& pin, const std::string& net) {
            const auto it = std::find(c->pins.begin(), c->pins.end(), pin);
            return it != c->pins.end() && joinedWire(c->pinNets[size_t(it - c->pins.begin())], net);
        };
        const bool touches = std::any_of(c->pins.begin(), c->pins.end(), [&](const std::string& p) { return joined(p, m.nets[4]) || joined(p, m.nets[3]); });
        if (!touches) continue;
        if (!c->mcu->talksOnWires()) return pack(DiagCode::WiresOldSimulator);
        if (c->mcu->anySpiPins()) {
            const auto touchesNet = [&](int i) { return std::any_of(c->pins.begin(), c->pins.end(), [&](const std::string& p) { return joined(p, m.nets[size_t(i)]); }); };
            if (!touchesNet(2) || !touchesNet(3) || !touchesNet(4)) return pack(DiagCode::CardWrongPins);
            continue;
        }
        if (its.sck.empty()) return pack(DiagCode::CardOnlyAvr);
        if (!joined(its.miso, m.nets[2]) || !joined(its.mosi, m.nets[3]) || !joined(its.sck, m.nets[4])) return pack(DiagCode::CardWrongPins);
    }
    return pack(DiagCode::CardSilent);
}

// Another chip waits for what this one says on a wire, and its simulator is
// from before that.
bool McuCoSim::oldOnWires(const Chip& c) const {
    if (!c.mcu || c.mcu->talksOnWires()) return false;
    return std::any_of(chips_.begin(), chips_.end(), [&](const auto& other) {
        return other.get() != &c && other->mcu && other->gndNet == c.gndNet &&
               std::any_of(c.pinNets.begin(), c.pinNets.end(), [&](const std::string& a) {
                   return std::any_of(other->pinNets.begin(), other->pinNets.end(), [&](const std::string& b) { return joinedWire(a, b); });
               });
    });
}

double McuCoSim::problem(const Keypad& k) const {
    for (const auto& c : chips_)
        if (c->mcu && !c->mcu->canScan())
            for (const auto& net : c->pinNets)
                if (net != "0" && std::find(k.nets.begin(), k.nets.end(), net) != k.nets.end())
                    return double(int(DiagCode::KeypadOldSimulator) - int(DiagCode::DisplayUnpowered) + 1);
    return 0;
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
    if (code == DiagCode::SensorUnpowered) detail = v / 32 / 128 / 128 > 40 ? "5" : "3.3";
    if (code == DiagCode::DisplayTooHigh) detail = std::to_string(v / 32 % 128 / 10) + "." + std::to_string(v / 32 % 128 % 10);
    if (code == DiagCode::DisplayWrongAddress || code == DiagCode::BusWrongAddress) detail = hex(v / 32 % 128) + "|" + hex(v / 32 / 128 % 128);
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
    for (auto& m : busModules_) {
        m.idx.clear();
        for (const auto& n : m.nets) m.idx.push_back(index(n));
    }
    for (auto& m : cards_) {
        m.idx.clear();
        for (const auto& n : m.nets) m.idx.push_back(index(n));
    }
    for (auto& d : displays_) {
        d.idx.clear();
        for (const auto& n : d.nets) d.idx.push_back(index(n));
    }
    for (auto& p : sensors_) {
        p.idx.clear();
        for (const auto& n : p.nets) p.idx.push_back(index(n));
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

// The sensor is answering on the pin of the chip where it listens. The circuit
// shows the answer later, so the chip takes it from the sensor until then.
bool McuCoSim::speaks(const Probe& p, double time) const {
    return p.sensor->sharedWire() && p.sensor->busyUntil() > 0 && time < p.sensor->busyUntil() + 3 * step_;
}

std::vector<McuCoSim::Crossing> McuCoSim::crossings(Chip& c, double from, double to,
                                                    const std::vector<std::optional<bool>>& held) const {
    std::vector<Crossing> found;
    auto s = snapshots_.end();
    while (s != snapshots_.begin() && std::prev(s)->time > from + step_ * 1e-6) --s;
    if (s == snapshots_.end() || s == snapshots_.begin()) return found;
    std::vector<char> level(c.inputHigh.begin(), c.inputHigh.end());
    for (; s != snapshots_.end() && s->time < to - step_ * 1e-6; ++s) {
        const Snapshot& a = *std::prev(s);
        const double gndA = value(&a, c.gndIdx, 0.0), gndB = value(&*s, c.gndIdx, 0.0);
        const double vcc = value(&*s, c.vccIdx, 0.0) - gndB;
        for (size_t i = 0; i < c.pins.size(); ++i) {
            if (c.isOutput[i] || c.settling[i] > 0 || c.pinIdx[i] < 0 || (!held.empty() && held[i])) continue;
            const double v = value(&*s, c.pinIdx[i], gndB) - gndB;
            const double limit = (level[i] ? c.info.inputLow : c.info.inputHigh) * vcc;
            if (level[i] ? v >= limit : v <= limit) continue;
            level[i] = !level[i];
            const double before = value(&a, c.pinIdx[i], gndA) - gndA;
            const double f = v == before ? 1.0 : std::clamp((limit - before) / (v - before), 0.0, 1.0);
            found.push_back({std::max(from, a.time + f * (s->time - a.time)), i, bool(level[i])});
            if (found.size() >= kMaxCrossings) return found;
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const Crossing& x, const Crossing& y) { return x.time < y.time; });
    return found;
}

// What the program did to the wires of the sensors in the piece that ended.
void McuCoSim::hear(Chip& c, double end, const std::vector<mcu::PinState>& states) {
    for (auto& p : sensors_) {
        if (p.chip != &c) continue;
        const auto& events = c.mcu->pinEvents();
        for (size_t i = c.heard; i < events.size(); ++i)
            if (const auto& e = events[i]; e.pin >= 0 && e.pin < int(c.watchedPin.size()) && c.watchedPin[size_t(e.pin)] == p.pin) {
                p.sensor->input(c.stepStart + e.at, e.high);
                c.pulses[p.pin].push_back(c.stepStart + e.at - (c.stepEnd - step_));
            }
        for (const auto& st : states)
            if (st.name == c.pins[size_t(p.pin)])
                // Let go, DATA goes back up; TRIG falls unless the pin pulls it.
                p.sensor->input(end, st.output ? st.high : p.sensor->sharedWire() || st.pullup);
    }
    c.heard = c.mcu->pinEvents().size();
}

std::vector<mcu::PinState> McuCoSim::runInterval(Chip& c, double from, const std::vector<Crossing>& changes) {
    c.stepEnd = from + step_;
    std::vector<mcu::PinState> all;
    // Of each pin, to put the pieces together again.
    struct Sum {
        double high = 0.0; // time
        int moves = 0;
        double last = 0.0;
        bool level = false, partial = false;
    };
    std::vector<Sum> sums;
    size_t next = 0;
    double t = from;
    while (t < c.stepEnd - 1e-12) {
        double until = c.stepEnd;
        for (; next < changes.size() && changes[next].time <= t + kShortest; ++next) {
            const Crossing& x = changes[next];
            c.inputHigh[x.pin] = x.high;
            const bool taken = std::any_of(sensors_.begin(), sensors_.end(), [&](const Probe& p) {
                return p.chip == &c && p.pin == int(x.pin) && speaks(p, t);
            });
            if (!taken) c.mcu->setInput(c.pins[x.pin], x.high);
        }
        if (next < changes.size()) until = std::min(until, changes[next].time);
        for (const auto& p : sensors_) {
            if (p.chip != &c || !p.sensor->sharedWire()) continue;
            if (speaks(p, t)) {
                c.mcu->setInput(c.pins[size_t(p.pin)], p.sensor->output(t + Sensor::kRamp + kShortest) < 0.5);
                until = std::min(until, std::max(t + kShortest, p.sensor->nextEdge(t + kShortest)));
            } else if (p.sensor->alert(until)) {
                until = std::min(until, t + kLook);
            }
        }
        if (c.stepEnd - until < kShortest) until = c.stepEnd;
        const double length = until - t;
        for (auto& in : c.inbound)
            for (; !in.edges.empty() && in.edges.front().first < until; in.edges.pop_front()) {
                in.last = in.edges.front().first;
                in.high = in.edges.front().second;
                c.inputHigh[size_t(in.pin)] = in.high;
                c.mcu->inputAt(c.pins[size_t(in.pin)], in.high, in.last - t);
            }
        c.stepStart = t;
        c.delivered = c.busDelivered = c.heard = c.passed = 0;
        chipTime_ = t;
        const bool whole = length >= step_ * (1 - 1e-9);
        const bool ok = c.mcu->runFor(whole ? step_ : length);
        deliverPins(c);
        deliverBus(c);
        passLinks(c);
        auto states = c.mcu->pins();
        hear(c, until, states);
        if (!ok) {
            c.crashed = true;
            c.crashedAt = c.stepEnd;
            return states;
        }
        if (whole) return states;
        if (sums.empty()) {
            sums.resize(states.size());
            for (size_t i = 0; i < states.size(); ++i) {
                const auto at = std::find(c.pins.begin(), c.pins.end(), states[i].name);
                if (at != c.pins.end()) sums[i].level = c.isOutput[size_t(at - c.pins.begin())] && c.outputHigh[size_t(at - c.pins.begin())];
            }
        }
        for (size_t i = 0; i < states.size() && i < sums.size(); ++i) {
            Sum& sum = sums[i];
            const auto& st = states[i];
            const bool high = st.output && st.high;
            if (st.output && st.level >= 0) {
                sum.high += st.level * length;
                sum.partial = true;
            } else if (high != sum.level) {
                sum.high += high ? length - st.edge : st.edge;
                ++sum.moves;
                sum.last = t - from + st.edge;
            } else {
                sum.high += high ? length : 0.0;
            }
            sum.level = high;
        }
        all = std::move(states);
        t = until;
    }
    for (size_t i = 0; i < all.size() && i < sums.size(); ++i) {
        const Sum& sum = sums[i];
        all[i].edge = sum.moves == 1 ? sum.last : 0.0;
        all[i].level = all[i].output && (sum.partial || sum.moves > 1) ? std::clamp(sum.high / step_, 0.0, 1.0) : -1.0;
    }
    return all;
}

void McuCoSim::passLinks(Chip& c) {
    const auto& events = c.mcu->pinEvents();
    for (; c.passed < events.size(); ++c.passed) {
        const auto& e = events[c.passed];
        if (e.pin < 0 || e.pin >= int(c.links.size())) continue;
        for (const auto& [to, inbound] : c.links[size_t(e.pin)]) {
            if (to->held || (e.high && c.vcc < to->info.inputHigh * to->vcc)) continue;
            auto& in = to->inbound[size_t(inbound)];
            // Late by one slice, always the same: whoever runs first in a slice
            // hears the others as well as they hear it. By a step, when one of the
            // two only runs whole steps.
            const bool whole = c.mcu->wholeSteps() || to->mcu->wholeSteps();
            in.edges.push_back({c.stepStart + e.at + (whole ? step_ : kSlice), e.high});
        }
    }
}

void McuCoSim::advance(Step& s, double until) {
    Chip& c = *s.chip;
    while (s.running && !c.crashed && s.at < until - 1e-12) {
        double end = until;
        for (; s.next < s.changes.size() && s.changes[s.next].time <= s.at + kShortest; ++s.next) {
            const Crossing& x = s.changes[s.next];
            c.inputHigh[x.pin] = x.high;
            const bool taken = std::any_of(sensors_.begin(), sensors_.end(), [&](const Probe& p) {
                return p.chip == &c && p.pin == int(x.pin) && speaks(p, s.at);
            });
            if (!taken) c.mcu->setInput(c.pins[x.pin], x.high);
        }
        if (s.next < s.changes.size()) end = std::min(end, s.changes[s.next].time);
        for (auto& in : c.inbound) {
            for (; !in.edges.empty() && in.edges.front().first <= s.at + 1e-9; in.edges.pop_front()) {
                in.last = in.edges.front().first;
                in.high = in.edges.front().second;
                c.inputHigh[size_t(in.pin)] = in.high;
                c.mcu->setInput(c.pins[size_t(in.pin)], in.high);
            }
            if (!in.edges.empty()) end = std::min(end, in.edges.front().first);
        }
        bool look = false; // a sensor is near its instants
        for (const auto& p : sensors_) {
            if (p.chip != &c || !p.sensor->sharedWire()) continue;
            if (speaks(p, s.at)) {
                c.mcu->setInput(c.pins[size_t(p.pin)], p.sensor->output(s.at + Sensor::kRamp + kShortest) < 0.5);
                end = std::min(end, std::max(s.at + kShortest, p.sensor->nextEdge(s.at + kShortest)));
                look = true;
            } else if (p.sensor->alert(end)) {
                look = true;
            }
        }
        chipTime_ = s.at;
        s.busy = true;
        const bool ok = c.mcu->runMore(end - s.at);
        s.busy = false;
        s.at = end;
        deliverPins(c);
        deliverBus(c);
        passLinks(c);
        if (look || std::any_of(sensors_.begin(), sensors_.end(), [&](const Probe& p) { return p.chip == &c; }))
            if (look || c.heard < c.mcu->pinEvents().size()) hear(c, end, c.mcu->pins());
        if (!ok) {
            c.crashed = true;
            c.crashedAt = c.stepEnd;
        }
    }
}

void McuCoSim::runLinked(std::vector<Step>& steps) {
    double from = 0.0;
    for (auto& s : steps) {
        if (!s.running) continue;
        Chip& c = *s.chip;
        from = s.from;
        c.stepStart = s.from;
        c.stepEnd = s.from + step_;
        c.delivered = c.busDelivered = c.heard = c.passed = 0;
        c.mcu->beginStep();
    }
    // Who leads the SPI wires goes first, so that the others are never ahead of it.
    std::stable_partition(steps.begin(), steps.end(), [](const Step& s) { return s.running && s.chip->mcu->leadsSpi(); });
    linkedSteps_ = &steps;
    const auto whole = [](const Step& s) { return s.chip->mcu && s.chip->mcu->wholeSteps(); };
    for (auto& s : steps) // first: they may lead, and take the others along
        if (s.running && whole(s)) {
            s.busy = true;
            s.states = runInterval(*s.chip, s.from, s.changes);
            s.busy = false;
        }
    const int slices = std::max(1, int(std::ceil(step_ / kSlice - 1e-6)));
    for (int i = 1; i <= slices; ++i)
        for (auto& s : steps)
            if (!whole(s)) advance(s, from + step_ * i / slices);
    linkedSteps_ = nullptr;
    for (auto& s : steps) {
        if (!s.running || whole(s)) continue;
        s.states = s.chip->mcu->pins();
        hear(*s.chip, s.chip->stepEnd, s.states);
    }
}

void McuCoSim::ensure(Chip& c, long k) {
    while (c.first + long(c.history.size()) - 1 < k) {
        const long j = c.first + long(c.history.size()); // interval to compute
        std::vector<Step> steps;
        if (c.linked)
            for (Chip* other : linked_) steps.push_back(prepare(*other, j));
        else
            steps.push_back(prepare(c, j));
        if (c.linked) runLinked(steps);
        else if (steps[0].running) steps[0].states = runInterval(c, steps[0].from, steps[0].changes);
        for (auto& s : steps) conclude(s, j);
    }
}

McuCoSim::Step McuCoSim::prepare(Chip& c, long j) {
    Step step;
    step.chip = &c;
    const Snapshot* s = snapshotAt(double(j - 1) * step_);
    const double gnd = value(s, c.gndIdx, 0.0);
    const double vcc = value(s, c.vccIdx, 0.0) - gnd;
    const bool powered = vcc >= c.info.minSupply;
    const bool resetLow = c.hasReset && value(s, c.resetIdx, vcc + gnd) - gnd < c.info.inputLow * vcc;
    c.maxVcc = std::max(c.maxVcc, vcc);
    step.drives.resize(c.pins.size());
    c.vcc = vcc;
    if (!powered || resetLow || !c.mcu || c.crashed) {
        // Held in reset: every pin is an input until it runs again.
        if (c.mcu && !c.held) c.mcu->reset();
        c.held = true;
        std::fill(c.isOutput.begin(), c.isOutput.end(), false);
        std::fill(c.settling.begin(), c.settling.end(), 0);
        for (size_t w = 0; w < c.listeners.size(); ++w)
            for (const auto& [d, pin] : c.listeners[w]) displays_[size_t(d)].driven[size_t(pin)] = false;
        for (auto& in : c.inbound) {
            in.edges.clear();
            in.last = -1.0;
        }
    } else {
        c.held = false;
        c.everPowered = true;
        const double aref = c.arefIdx >= 0 ? value(s, c.arefIdx, vcc + gnd) - gnd : vcc;
        c.mcu->setSupply(vcc, aref > 1.0 ? aref : vcc);
        joinKeys(c);
        // A display being read holds its wires, and an old simulator that
        // cannot ask for them in time gets "ready".
        std::vector<std::optional<bool>>& held = step.held;
        held.resize(c.dataPins.empty() && c.inbound.empty() ? 0 : c.pins.size());
        for (const auto& p : c.dataPins)
            if (const auto level = displays_[size_t(p.display)].display->drives(p.displayPin)) held[size_t(p.pin)] = level;
            else if (!c.mcu->canAsk()) held[size_t(p.pin)] = false;
        const double from = double(j - 1) * step_;
        for (const auto& p : sensors_)
            if (p.chip == &c && speaks(p, from)) {
                held.resize(c.pins.size());
                held[size_t(p.pin)] = p.sensor->output(from) < 0.5;
            }
        // While another chip moves the wire, its edges tell the level.
        for (const auto& in : c.inbound)
            if (in.last >= 0 && from - in.last < 3 * step_) {
                held[size_t(in.pin)] = in.high;
                c.inputHigh[size_t(in.pin)] = in.high;
            }
        for (size_t i = 0; i < c.pins.size(); ++i) {
            const double v = value(s, c.pinIdx[i], gnd) - gnd;
            const std::string& p = c.pins[i];
            if (c.info.maxAbovePin > 0 && j > kSettled && !c.isOutput[i]) {
                double limit = vcc + c.info.maxAbovePin;
                if (c.info.tolerantPins.count(p)) limit = std::max(limit, c.info.tolerantVolts);
                if (v - limit > c.maxOver) {
                    c.maxOver = v - limit;
                    c.overPin = p;
                    c.overVolts = v;
                }
            }
            if (c.adcChannel[i] >= 0) c.mcu->setAnalog(c.adcChannel[i], v);
            else c.mcu->setPinVoltage(p, v);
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
        {
            std::string typed;
            {
                std::lock_guard<std::mutex> lock(serialMutex_);
                typed.swap(c.typed);
            }
            if (!typed.empty()) c.mcu->serialWrite(typed);
        }
        c.pulses.clear();
        step.running = true;
        step.from = step.at = from;
        step.changes = crossings(c, from, double(j) * step_, held);
    }
    return step;
}

void McuCoSim::conclude(Step& step, long j) {
    Chip& c = *step.chip;
    std::vector<Drive>& next = step.drives;
    if (step.running) {
        const auto& states = step.states;
        for (size_t i = 0; i < c.pins.size(); ++i) {
            for (const auto& st : states) {
                if (st.name != c.pins[i]) continue;
                c.isOutput[i] = st.output;
                c.outputHigh[i] = st.high;
                c.averaged[i] = st.level >= 0;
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
                // A pulse that starts and ends inside the interval keeps its
                // shape on the wire of a sensor, instead of its average.
                if (const auto w = c.pulses.find(int(i)); st.output && st.level >= 0 && w != c.pulses.end() && w->second.size() == 2 &&
                                                          before.level == (st.high ? 1.0 : 0.0) && w->second[1] + Sensor::kRamp < step_) {
                    next[i].level = before.level;
                    next[i].start = 0.0;
                    next[i].pulseFrom = w->second[0];
                    next[i].pulseTo = w->second[1];
                }
                break;
            }
        }
        deliver(c);
        takeSerial(c, double(j) * step_);
    }
    c.history.push_back(std::move(next));
}

std::map<std::string, ChipMemory> McuCoSim::memories() const {
    std::map<std::string, ChipMemory> out;
    for (const auto& c : chips_)
        if (c->mcu) out[c->reference] = c->mcu->memory();
    for (const auto& m : busModules_) out[m.reference] = m.module->memory();
    for (const auto& m : cards_) out[m.reference] = m.card->memory();
    return out;
}

bool McuCoSim::sendSerial(const std::string& reference, const std::string& data) {
    for (auto& c : chips_)
        if (c->reference == reference && c->mcu) {
            std::lock_guard<std::mutex> lock(serialMutex_);
            c->typed += data;
            return true;
        }
    return false;
}

static constexpr size_t kSerialKept = 1 << 20; // characters

void McuCoSim::takeSerial(Chip& c, double time) {
    const std::string text = c.mcu->serialRead();
    if (text.empty()) return;
    c.serial += text;
    // A run without an end keeps the last lines, for the log.
    if (window_ > 0 && c.serial.size() > 2 * kSerialKept) {
        const size_t line = c.serial.find('\n', c.serial.size() - kSerialKept);
        c.serial.erase(0, line == std::string::npos ? c.serial.size() - kSerialKept : line + 1);
    }
    if (!serialFn_) return;
    // The last piece of this chip goes on, unless it ended a line.
    for (auto p = serialPieces_.rbegin(); p != serialPieces_.rend(); ++p) {
        if (p->reference != c.reference) continue;
        if (p->text.find('\n') != std::string::npos) break;
        p->text += text;
        p->time = time;
        return;
    }
    serialPieces_.push_back({c.reference, time, text});
}

void McuCoSim::flushSerial() {
    if (!serialFn_ || serialPieces_.empty()) return;
    std::vector<SerialPiece> pieces;
    pieces.swap(serialPieces_);
    serialFn_(pieces);
}

double McuCoSim::sourceValue(const std::string& source, double time) {
    const auto it = sources_.find(source);
    if (it == sources_.end()) {
        // A switch or potentiometer the user operates.
        double target = 0.0;
        bool known = false;
        for (auto& c : chips_) ensure(*c, std::max(0L, long(std::floor(time / step_ + 1e-6))));
        for (const auto& p : sensors_)
            if (p.output == source) return p.sensor->output(time - p.lag);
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
    if (it->second.level && cur.pulseTo > cur.pulseFrom) {
        const double t = time - double(k) * step_, up = std::min(Sensor::kRamp, (cur.pulseTo - cur.pulseFrom) / 2);
        const double away = std::clamp((t - cur.pulseFrom) / up, 0.0, 1.0) - std::clamp((t - cur.pulseTo) / up, 0.0, 1.0);
        return cur.level + (1.0 - 2.0 * cur.level) * away;
    }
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
            if (a[p].pulseTo > a[p].pulseFrom) {
                const double up = std::min(Sensor::kRamp, (a[p].pulseTo - a[p].pulseFrom) / 2);
                for (const double corner : {a[p].pulseFrom, a[p].pulseFrom + up, a[p].pulseTo, a[p].pulseTo + up}) landOn(start + corner);
            }
            if (a[p].level == b[p].level && a[p].conductance == b[p].conductance) continue;
            landOn(start + a[p].start);
            landOn(start + a[p].start + ramp_);
        }
    }
    if (rampActive(start)) landOn(start + ramp_);
    for (const auto& p : sensors_) landOn(p.sensor->nextCorner(time + tiny - p.lag) + p.lag);
    return std::max(target - time, tiny);
}

bool McuCoSim::rampActive(double kStart) const {
    for (const auto& [name, r] : live_ramps_)
        if (std::abs(r.start - kStart) < step_ * 1e-6 && r.from != r.to) return true;
    return false;
}

static constexpr double kMaxLate = 0.5; // seconds

void McuCoSim::accepted(const double* values, int count) {
    if (timeIdx_ < 0 || timeIdx_ >= count) return;
    const double t = values[timeIdx_];
    snapshots_.push_back({t, std::vector<double>(values, values + count)});

    now_ = t;
    updateDisplays(t, values, count);
    updateSensors(t, values, count);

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
    if (serialFn_ && (lastSerial_ < 0 || wall - lastSerial_ >= liveInterval_)) {
        lastSerial_ = wall;
        flushSerial();
    }
    // Interactive mode: no faster than the clock on the wall.
    if (!realTime_) return;
    // After a slow stretch (a computer busy with something else) it goes on
    // from there: catching up would show the circuit in fast motion.
    late_ = std::max(late_, wall - t - kMaxLate);
    const double ahead = t - (wall - late_);
    if (ahead > 0) std::this_thread::sleep_for(std::chrono::duration<double>(std::min(ahead, 0.05)));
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
    for (const auto& p : sensors_)
        if (const double w = problem(p); w > 0) values[displayName(p.reference)] = w;
    for (const auto& m : busModules_)
        if (const double w = problem(m); w > 0) values[displayName(m.reference)] = w;
    for (const auto& m : cards_)
        if (const double w = problem(m); w > 0) values[displayName(m.reference)] = w;
    for (const auto& k : keypads_)
        if (const double w = problem(k); w > 0) values[displayName(k.reference)] = w;
    for (const auto& c : chips_)
        if (oldOnWires(*c)) values[displayName(c->reference)] = double(int(DiagCode::WiresOldSimulator) - int(DiagCode::DisplayUnpowered) + 1);
}

void McuCoSim::finish(SimulationResult& result) {
    extras(result.extras);
    result.displays = frames();
    for (const auto& d : displays_)
        if (const double p = problem(d); p > 0) {
            const Diagnostic w = describe(d.reference, p);
            result.diagnostics.warn(w.code, w.subject, w.detail);
        }
    const auto tell = [&](const std::string& reference, double p) {
        if (p <= 0) return;
        const Diagnostic w = describe(reference, p);
        result.diagnostics.warn(w.code, w.subject, w.detail);
    };
    for (const auto& s : sensors_) tell(s.reference, problem(s));
    for (const auto& m : busModules_) tell(m.reference, problem(m));
    for (const auto& m : cards_) tell(m.reference, problem(m));
    for (const auto& k : keypads_) tell(k.reference, problem(k));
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
        if (!c->overPin.empty() && c->maxOver > 0.01)
            result.diagnostics.warn(DiagCode::McuOvervoltage, c->reference,
                                    c->overPin + "|" + n(c->overVolts) + "|" + n(c->overVolts - c->maxOver));
        if (c->crashedAt >= 0) result.diagnostics.warn(DiagCode::McuStopped, c->reference, n(c->crashedAt));
        if (!c->mcu->keepsMemory() && !c->mcu->memory().empty())
            result.diagnostics.warn(DiagCode::MemoryOldSimulator, c->reference);
        if (oldOnWires(*c)) result.diagnostics.warn(DiagCode::WiresOldSimulator, c->reference);
        if (c->mcu->needsRadio()) result.diagnostics.warn(DiagCode::McuNoRadio, c->reference, i.label);
        takeSerial(*c, now_);
        const std::string& serial = c->serial;
        if (!serial.empty()) result.log += "\n--- Serial de " + c->reference + " ---\n" + serial + "\n";
        result.serial[c->reference] += serial;
    }
    flushSerial();
}

} // namespace simc

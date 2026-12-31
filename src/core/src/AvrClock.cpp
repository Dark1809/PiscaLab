// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/AvrClock.h"
#include "simc/core/GenericParts.h"

#include <cmath>
#include <sstream>

namespace simc {
namespace {

using Source = AvrClockSource;

constexpr double kWatchLow = 30e3, kWatchHigh = 40e3; // "32.768 kHz watch crystal"

std::map<std::string, AvrClockChip> makeChips() {
    std::map<std::string, AvrClockChip> all;
    // Clock sources of the ATmega with "full swing" oscillator.
    const auto mega = [](double fastest, int fuse, bool shared) {
        AvrClockChip c;
        c.options = {{Source::Internal, 8e6, 8e6, 2, 2},   {Source::Internal, 128e3, 128e3, 3, 2},
                     {Source::Crystal, 8e6, 16e6, 15},     {Source::Crystal, 3e6, 8e6, 13},
                     {Source::Crystal, 0.9e6, 3e6, 11},    {Source::Crystal, 0.4e6, 0.9e6, 9},
                     {Source::FullSwing, 0.4e6, fastest, 7}, {Source::LowCrystal, kWatchLow, kWatchHigh, 5, 2},
                     {Source::External, 0, fastest, 0, 2}};
        c.divideBy8 = true;
        c.fastest = fastest;
        c.factoryFuse = fuse;
        if (shared) c.xtal1 = "PB6", c.xtal2 = "PB7";
        return c;
    };
    for (const char* id : {"atmega88p", "atmega168p", "atmega328", "atmega328p"}) all[id] = mega(20e6, 0x62, true);
    for (const char* id : {"atmega644p", "atmega1284p"}) all[id] = mega(20e6, 0x42, false);
    all["atmega2560"] = mega(16e6, 0x62, false);

    // The older ones: no divider, and four speeds of the internal oscillator.
    // Above 8 MHz they also need the CKOPT fuse, which is in the high byte.
    for (const char* id : {"atmega8", "atmega16", "atmega32"}) {
        AvrClockChip c;
        c.options = {{Source::Internal, 1e6, 1e6, 1, 2}, {Source::Internal, 2e6, 2e6, 2, 2},
                     {Source::Internal, 4e6, 4e6, 3, 2}, {Source::Internal, 8e6, 8e6, 4, 2},
                     {Source::Crystal, 3e6, 16e6, 15},   {Source::Crystal, 0.9e6, 3e6, 13},
                     {Source::Crystal, 0.4e6, 0.9e6, 11}, {Source::LowCrystal, kWatchLow, kWatchHigh, 9, 2},
                     {Source::External, 0, 16e6, 0, 2}};
        c.fastest = 16e6;
        c.factoryFuse = 0xE1;
        if (c.xtal1.empty() && std::string(id) == "atmega8") c.xtal1 = "PB6", c.xtal2 = "PB7";
        all[id] = c;
    }

    const auto tiny = [](std::vector<AvrClockOption> internal, int fuse, const char* xtal1, const char* xtal2) {
        AvrClockChip c;
        c.options = std::move(internal);
        for (const AvrClockOption& o : {AvrClockOption{Source::Crystal, 8e6, 20e6, 15}, {Source::Crystal, 3e6, 8e6, 13},
                                        {Source::Crystal, 0.9e6, 3e6, 11}, {Source::Crystal, 0.4e6, 0.9e6, 9},
                                        {Source::External, 0, 20e6, 0, 2}})
            c.options.push_back(o);
        c.divideBy8 = true;
        c.factoryFuse = fuse;
        c.xtal1 = xtal1;
        c.xtal2 = xtal2;
        return c;
    };
    const AvrClockOption watch{Source::LowCrystal, kWatchLow, kWatchHigh, 6, 2};
    all["attiny85"] = tiny({{Source::Internal, 8e6, 8e6, 2, 2}, {Source::Internal, 16e6, 16e6, 1, 3},
                            {Source::Internal, 1.6e6, 1.6e6, 3, 2}, {Source::Internal, 128e3, 128e3, 4, 2}, watch}, 0x62, "PB3", "PB4");
    all["attiny84"] = tiny({{Source::Internal, 8e6, 8e6, 2, 2}, {Source::Internal, 128e3, 128e3, 4, 2}, watch}, 0x62, "PB0", "PB1");
    all["attiny2313"] = tiny({{Source::Internal, 8e6, 8e6, 4, 2}, {Source::Internal, 4e6, 4e6, 2, 2},
                              {Source::Internal, 128e3, 128e3, 6, 2}}, 0x64, "PA0", "PA1");
    return all;
}

std::string text(double v) {
    std::ostringstream o;
    o << v;
    return o.str();
}

// Frequency of a part that makes a signal that repeats, or 0.
double generatorFrequency(const Component& c) {
    const std::string kind = c.kindId();
    if (kind != "clock" && kind != "vpulse" && kind != "vac" && kind != "vgen" && kind != "funcgen") return 0;
    if (const auto* g = dynamic_cast<const GenericPart*>(&c); g && !g->usesParameter("frequency")) return 0;
    if (const auto f = c.parameter("frequency")) return *f;
    if (const auto t = c.parameter("period"); t && *t > 0) return 1 / *t;
    return 0;
}

} // namespace

const AvrClockChip* avrClockChip(const std::string& chip) {
    static const auto all = makeChips();
    const auto it = all.find(chip);
    return it == all.end() ? nullptr : &it->second;
}

double AvrClockOption::fit(double hz) const {
    const bool crystal = source == Source::Crystal || source == Source::FullSwing || source == Source::LowCrystal;
    if (!crystal || (hz >= low && hz <= high)) return hz;
    return source == Source::LowCrystal ? 32768.0 : hz < low ? low : high;
}

AvrClockOption avrClockOption(const std::string& chip, int lowFuse) {
    const AvrClockChip* c = avrClockChip(chip);
    const int cksel = lowFuse & 15;
    if (!c) return {};
    for (const auto& o : c->options) {
        // For the crystals the lowest bit is one more of the start-up time.
        const bool pair = (o.source == Source::Crystal || o.source == Source::FullSwing) ||
                          (o.source == Source::LowCrystal && o.cksel == 5);
        if (cksel == o.cksel || (pair && cksel == (o.cksel & ~1))) return o;
    }
    AvrClockOption none;
    none.cksel = cksel;
    if (!c->divideBy8 && cksel >= 5 && cksel <= 8) none.source = Source::ExternalRc;
    return none;
}

int avrLowFuse(const AvrClockOption& option, int before, bool divideBy8) {
    // 0 is "programmed".
    int v = (before & 0xC0) | option.startUp << 4 | option.cksel;
    return divideBy8 ? v & 0x7F : v | 0x80;
}

bool avrDividesBy8(const std::string& chip, int lowFuse) {
    const AvrClockChip* c = avrClockChip(chip);
    return c && c->divideBy8 && lowFuse >= 0 && !(lowFuse & 0x80);
}

void setLowFuse(BoxDefinition& def, int lowFuse) {
    const AvrClockChip* chip = avrClockChip(def.chip);
    const ChipInfo* info = chipInfo(def.chip);
    if (!chip || !info || def.behavior != BoxDefinition::Behavior::Microcontroller) return;
    def.lowFuse = lowFuse < 0 ? -1 : lowFuse & 0xFF;
    if (chip->xtal1.empty()) return;
    const Source source = avrClockOption(def.chip, def.lowFuse).source;
    const bool crystal = source == Source::Crystal || source == Source::FullSwing || source == Source::LowCrystal;
    for (int i = 0; i < 2; ++i) {
        const std::string xtal = i ? "XTAL2" : "XTAL1", port = i ? chip->xtal2 : chip->xtal1;
        // With an external clock only XTAL1 is taken.
        std::string now = crystal || (source == Source::External && i == 0) ? xtal : port;
        const BoxPinDef* usual = nullptr; // of the chip with the ideal clock
        for (const auto& p : info->pins)
            if (p.target == xtal || p.target == port) usual = &p;
        if (def.lowFuse < 0 && usual) now = usual->target;
        for (auto& p : def.pins) {
            if (p.target != xtal && p.target != port) continue;
            p.target = now;
            if (p.name == xtal || p.name == port) p.name = now;
        }
    }
}

bool hasOwnCrystal(const BoxDefinition& def) {
    for (const auto& p : def.pins)
        if (p.target == "XTAL1" || p.target == "XTAL2") return false;
    return true;
}

namespace {

struct Finder {
    Circuit& circuit;
    const NetMap& nets;
    Diagnostics& diag;

    std::string netOf(const BoxPart& part, const std::string& target) const {
        for (size_t i = 0; i < part.definition().pins.size(); ++i)
            if (part.definition().pins[i].target == target) return nets.netOf(part.pin(int(i)));
        return {};
    }

    // Capacitance from a net to the ground of the chip, in farads.
    double load(const std::string& net, const std::string& ground) const {
        double sum = 0;
        for (const auto& c : circuit.components()) {
            if (c->kindId() != "capacitor") continue;
            const std::string a = nets.netOf(c->pin(0)), b = nets.netOf(c->pin(1));
            if ((a == net && b == ground) || (b == net && a == ground)) sum += c->parameter("value").value_or(0.0);
        }
        return sum;
    }

    void crystal(const BoxPart& part, const AvrClockOption& option, ChipClock& out) const {
        const std::string one = netOf(part, "XTAL1"), two = netOf(part, "XTAL2");
        const Component* found = nullptr;
        bool touched = false;
        for (const auto& c : circuit.components()) {
            if (c->kindId() != "crystal") continue;
            const std::string a = nets.netOf(c->pin(0)), b = nets.netOf(c->pin(1));
            touched |= a == one || a == two || b == one || b == two;
            if (one != two && ((a == one && b == two) || (a == two && b == one))) found = c.get();
        }
        const std::string& name = part.reference();
        const bool watch = option.source == Source::LowCrystal;
        if (!found && touched) { // drawn, but not from one pin to the other
            out.runs = false;
            diag.warn(DiagCode::McuCrystalWiring, name);
            return;
        }
        if (!found) {
            // Nobody has to draw it for a quick test: the Clock field says it.
            out.oscillator = option.fit(part.definition().clock);
            return;
        }
        out.oscillator = found->parameter("frequency").value_or(16e6);
        const bool inside = out.oscillator >= option.low * 0.999 && out.oscillator <= option.high * 1.001;
        if (!inside) {
            // The two amplifiers have nothing in common: there it does not start.
            out.runs = watch == (out.oscillator < 100e3);
            diag.warn(out.runs ? DiagCode::McuCrystalRange : DiagCode::McuWrongCrystal, name,
                      text(out.oscillator) + "|" + text(option.low) + "|" + text(option.high));
            if (!out.runs) return;
        }
        if (watch || option.high < 1e6) return; // the datasheet gives no numbers for them
        std::string ground = netOf(part, "GND");
        const double a = load(one, ground), b = load(two, ground);
        const auto good = [](double f) { return f >= 11.9e-12 && f <= 22.1e-12; };
        if (!good(a) || !good(b)) diag.warn(DiagCode::McuCrystalCaps, name, found->reference());
    }

    void external(const BoxPart& part, ChipClock& out) const {
        const std::string net = netOf(part, "XTAL1"), &name = part.reference();
        const auto pins = nets.pinsOf(net);
        Component* source = nullptr;
        bool others = false, onlyChips = true;
        for (const PinRef& p : pins) {
            Component* c = circuit.find(p.component);
            if (!c || c == &part) continue;
            if (generatorFrequency(*c) > 0) source = c;
            else {
                others = true;
                const auto* box = dynamic_cast<const BoxPart*>(c);
                onlyChips &= box && box->isMicrocontroller() && box->definition().pins[size_t(p.pin)].target == "XTAL1";
            }
        }
        if (source) {
            out.oscillator = generatorFrequency(*source);
            if (out.oscillator > 10e3 && onlyChips) quiet_.push_back(source);
            return;
        }
        if (others && !onlyChips) {
            // A signal the app cannot measure beforehand.
            out.oscillator = part.definition().clock;
            diag.warn(DiagCode::McuClockGuessed, name, text(out.oscillator));
            return;
        }
        // Nothing there: the Clock field, as for a crystal that is not drawn.
        out.oscillator = part.definition().clock;
    }

    void silence() const {
        for (Component* c : quiet_) {
            if (auto* g = dynamic_cast<GenericPart*>(c); g && g->setParameter("wave", 0) && g->option("wave") == "dc") {
                g->setParameter("voltage", 2.5);
                continue;
            }
            if (!c->setParameter("frequency", 1e-6)) c->setParameter("period", 1e6);
        }
    }
    mutable std::vector<Component*> quiet_{};
};

} // namespace

std::map<std::string, ChipClock> prepareClocks(Circuit& circuit, const NetMap& nets, Diagnostics& diag,
                                               const std::function<int(const BoxDefinition&)>& programFuse) {
    std::map<std::string, ChipClock> out;
    const Finder finder{circuit, nets, diag};
    // First the pins of all of them: one may give the clock of another.
    std::vector<BoxPart*> chips;
    for (const auto& c : circuit.components()) {
        auto* part = dynamic_cast<BoxPart*>(c.get());
        if (!part || !part->isMicrocontroller()) continue;
        chips.push_back(part);
        if (!avrClockChip(part->definition().chip)) continue;
        const int written = programFuse ? programFuse(part->definition()) : -1;
        if (written < 0 || written == part->definition().lowFuse) continue;
        BoxDefinition def = part->definition();
        setLowFuse(def, written);
        part->setDefinition(def);
    }
    for (const BoxPart* part : chips) {
        const BoxDefinition& def = part->definition();
        ChipClock& clock = out[part->reference()];
        clock.oscillator = def.clock;
        const AvrClockChip* chip = avrClockChip(def.chip);
        if (!chip || def.lowFuse < 0) continue;
        clock.divideBy8 = avrDividesBy8(def.chip, def.lowFuse);
        const AvrClockOption option = avrClockOption(def.chip, def.lowFuse);
        switch (option.source) {
        case Source::Internal: clock.oscillator = option.low; break;
        case Source::Crystal:
        case Source::FullSwing:
        case Source::LowCrystal:
            if (!hasOwnCrystal(def)) finder.crystal(*part, option, clock);
            break;
        case Source::External:
            if (!hasOwnCrystal(def)) finder.external(*part, clock);
            break;
        case Source::ExternalRc:
        case Source::Reserved:
            clock.runs = false;
            diag.warn(DiagCode::McuBadFuse, part->reference(), std::to_string(def.lowFuse));
            break;
        }
        if (clock.runs && clock.oscillator > chip->fastest * 1.001)
            diag.warn(DiagCode::McuTooFast, part->reference(), text(clock.oscillator) + "|" + text(chip->fastest));
    }
    finder.silence();
    return out;
}

} // namespace simc

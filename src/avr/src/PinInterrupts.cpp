// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// External interrupts (INTn) and pin change interrupts (PCINTn).
#include "simc/avr/Machine.h"

namespace simc::avr {
namespace {

class ExternalInterrupts final : public Peripheral {
public:
    explicit ExternalInterrupts(Machine& m) : Peripheral(m) {
        const ChipData& c = m.chip();
        const int enables = c.reg({"EIMSK", "GICR", "GIMSK"});
        const int flags = c.reg({"EIFR", "GIFR"});
        const int low = c.reg({"EICRA", "MCUCR"}), high = c.reg("EICRB"), single = c.reg({"MCUCSR"});
        for (int n = 0; n < 8; ++n) {
            const std::string x = std::to_string(n);
            Line l;
            l.pin = m.pinOf("INT" + x);
            l.irq = m.addIrq("INT" + x, flags, c.bit("INTF" + x), enables, c.bit("INT" + x), true, this);
            if (!l.pin || l.irq < 0) continue;
            l.sense0 = c.bit("ISC" + x + "0");
            l.sense1 = c.bit("ISC" + x + "1");
            l.reg = n >= 4 ? high : low;
            if (l.sense0 < 0) { // INT2 of the ATmega16/32: one bit, only edges
                l.sense0 = c.bit("ISC" + x);
                l.reg = single;
            }
            lines_.push_back(l);
        }
        for (auto& l : lines_) {
            // "Low level": asks for as long as the pin is at 0.
            if (l.sense1 >= 0)
                m.addIrq("INT" + std::to_string(&l - lines_.data()), &l.low, 1, enables,
                         c.bit("INT" + std::to_string(&l - lines_.data())), this);
            m.hook(l.reg, this);
        }
        for (int a : {flags, c.reg("PCIFR")})
            if (a >= 0) {
                m.hook(a, this);
                m.markStrobe(a);
            }
        flags_ = flags;
        changeFlags_ = c.reg("PCIFR");

        // Pin change: PCINT0-7 are the first group, and so on.
        const int pcEnables = c.reg({"PCICR", "GIMSK"}), pcFlags = c.reg({"PCIFR", "GIFR", "EIFR"});
        for (int g = 0; g < 4; ++g) {
            const std::string x = std::to_string(g);
            Group group;
            group.mask = c.reg("PCMSK" + x);
            if (group.mask < 0 && g == 0) group.mask = c.reg("PCMSK");
            const int enable = g == 0 ? c.bit({"PCIE0", "PCIE"}) : c.bit("PCIE" + x);
            const int flag = g == 0 ? c.bit({"PCIF0", "PCIF"}) : c.bit("PCIF" + x);
            if (group.mask < 0) continue;
            group.irq = m.addIrq("PCINT" + x, pcFlags, flag, pcEnables, enable, true, this);
            for (int i = 0; i < 8; ++i) group.pins[size_t(i)] = m.pinOf("PCINT" + std::to_string(8 * g + i));
            groups_.push_back(group);
        }
    }

    void reset() override { levels(); }
    void pinsSettled() override { levels(); }

    void write(int a, std::uint8_t v) override {
        if (a == flags_ || a == changeFlags_) {
            m_.data(a) &= std::uint8_t(~v);
            return;
        }
        m_.data(a) = v;
        levels();
    }

    void pinsChanged(int port, std::uint8_t changed, std::uint8_t level) override {
        for (auto& l : lines_) {
            if (l.pin.port != port || !(changed & l.pin.mask())) continue;
            const bool high = level & l.pin.mask();
            const int s = sense(l);
            if (s == 1 || (s == 2 && !high) || (s == 3 && high)) m_.raise(l.irq);
        }
        levels();
        for (const auto& g : groups_) {
            const std::uint8_t mask = m_.data(g.mask);
            if (!mask) continue;
            for (int i = 0; i < 8; ++i)
                if ((mask >> i & 1) && g.pins[size_t(i)].port == port && (changed & g.pins[size_t(i)].mask())) {
                    m_.raise(g.irq);
                    break;
                }
        }
    }

private:
    struct Line {
        PinRef pin;
        int irq = -1, reg = -1, sense0 = -1, sense1 = -1;
        std::uint8_t low = 0;
    };
    struct Group {
        int mask = -1, irq = -1;
        std::array<PinRef, 8> pins{};
    };
    // 0: low level, 1: any change, 2: falling edge, 3: rising edge.
    int sense(const Line& l) const {
        const std::uint8_t r = m_.data(l.reg);
        if (l.sense1 < 0) return r >> l.sense0 & 1 ? 3 : 2;
        return (r >> l.sense0 & 1) | (r >> l.sense1 & 1) << 1;
    }
    void levels() {
        for (auto& l : lines_) {
            const std::uint8_t low = l.sense1 >= 0 && sense(l) == 0 && !m_.pinLevel(l.pin) ? 1 : 0;
            if (low == l.low) continue;
            l.low = low;
            m_.irqChanged();
        }
    }
    std::vector<Line> lines_;
    std::vector<Group> groups_;
    int flags_ = -1, changeFlags_ = -1;
};

} // namespace

std::vector<std::unique_ptr<Peripheral>> makePinInterrupts(Machine& m) {
    std::vector<std::unique_ptr<Peripheral>> out;
    out.push_back(std::make_unique<ExternalInterrupts>(m));
    return out;
}

} // namespace simc::avr

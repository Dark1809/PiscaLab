// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/stm32/Machine.h"

#include <cmath>
#include <cstring>
#include <stdexcept>

namespace simc::stm32 {

Machine::Machine(const ChipData& chip) : chip_(chip), cpu_(*this) {
    cpu_.setMemory(chip_.flashBytes, chip_.ramBytes);
    addPeripherals();
    updateRoutes();
    reset(PowerOn | PinReset);
}

Machine::~Machine() = default;

void Machine::addPeripherals() {
    Parts all;
    addSystem(*this, all);
    addGpio(*this, all);
    addDma(*this, all);
    addTimers(*this, all);
    addSerial(*this, all);
    addI2c(*this, all);
    addAnalog(*this, all);
    for (auto& [name, part] : all) {
        const std::uint32_t first = (part->base - 0x40000000) >> 10;
        for (std::uint32_t i = 0; i < (part->bytes + 0x3FF) >> 10; ++i) page_.at(first + i) = part.get();
        parts_.push_back(std::move(part));
    }
}

void Machine::loadFlash(const std::vector<std::uint8_t>& image) {
    auto& flash = cpu_.flash();
    std::fill(flash.begin(), flash.end(), std::uint8_t(0xFF));
    std::copy_n(image.begin(), std::min(image.size(), flash.size()), flash.begin());
    cpu_.flashChanged(0, std::uint32_t(flash.size()));
    reset(PowerOn | PinReset);
}

void Machine::reset(std::uint32_t cause) {
    if (cause & PowerOn) {
        resetFlags = 0;
        backup.fill(0);
        std::fill(cpu_.ram().begin(), cpu_.ram().end(), std::uint8_t(0));
    }
    powered = cause & PowerOn;
    resetFlags |= cause & 0xFC000000;
    resetCause_ = 0;
    sleeping_ = deep_ = false;
    clockEnable = {0x14, 0, 0};
    adcListens = false;
    standby = false;
    irqSources_.fill(0);
    setClocks(8e6, 1, 1, 2);
    for (auto& f : functions_) f.driven = f.high = false;
    for (auto& g : gpio) g = {};
    for (auto& p : parts_) {
        p->due = kNever;
        p->reset();
    }
    setRemap(0);
    cpu_.reset();
    scheduleChanged();
}

// --- time ---------------------------------------------------------------------

Cycle Machine::cycleAt(double seconds) const {
    const double cycles = (seconds - markSeconds_) * hz_;
    return cycles <= 0 ? markCycle_ : markCycle_ + Cycle(std::llround(cycles));
}

void Machine::setClocks(double hz, int apb1, int apb2, int adc) {
    if (hz == hz_ && apb1 == apb_[0] && apb2 == apb_[1] && adc == adc_) return;
    for (auto& p : parts_) p->beforeClock();
    markSeconds_ = secondsAt(cpu_.cycle);
    markCycle_ = cpu_.cycle;
    hz_ = hz;
    apb_ = {apb1, apb2};
    adc_ = adc;
    for (auto& p : parts_) p->afterClock();
    scheduleChanged();
}

void Machine::scheduleChanged() {
    nextDue_ = deep_ ? kNever : cpu_.sysTickDue();
    for (const auto& p : parts_)
        if (!deep_ || p->runsInStop()) nextDue_ = std::min(nextDue_, p->due);
    cpu_.setLimit(resetCause_ ? 0 : std::min(cycleAt(until_), nextDue_));
}

void Machine::serviceEvents() {
    while (nextDue_ <= cpu_.cycle) {
        const Cycle at = nextDue_;
        eventAt_ = at;
        changed();
        if (!deep_ && cpu_.sysTickDue() == at) cpu_.sysTickEvent();
        for (const auto& p : parts_)
            if (p->due == at && (!deep_ || p->runsInStop())) {
                p->due = kNever;
                p->event();
            }
        scheduleChanged();
        if (nextDue_ < at) break; // cannot happen: an event only looks forward
    }
    eventAt_ = kNever;
}

bool Machine::run(double until) {
    until_ = until;
    for (;;) {
        scheduleChanged();
        serviceEvents();
        if (resetCause_) {
            reset(resetCause_ | PinReset); // every reset also pulls NRST
            continue;
        }
        const Cycle end = cycleAt(until_);
        if (sleeping_) {
            if (cpu_.wakePending() && !(deep_ && standby)) {
                wake();
                continue;
            }
            if (cpu_.cycle >= end) return true;
            cpu_.cycle = std::max(cpu_.cycle, std::min(end, nextDue_));
            continue;
        }
        if (cpu_.lost()) return false;
        if (cpu_.cycle >= end) return true;
        cpu_.run(std::min(end, nextDue_));
    }
}

void Machine::sleep(bool deep) {
    sleeping_ = true;
    deep_ = deep;
    sleptAt_ = cpu_.cycle;
    cpu_.setLimit(0);
}

void Machine::standbyWake() {
    if (!sleeping_ || !deep_ || !standby) return;
    if (onStandbyWake) onStandbyWake();
    askReset(1);
}

void Machine::wake() {
    sleeping_ = false;
    if (!deep_) return;
    deep_ = false;
    const Cycle slept = cpu_.cycle - sleptAt_;
    cpu_.holdSysTick(slept);
    for (auto& p : parts_)
        if (!p->runsInStop()) p->skip(slept);
    if (onWake) onWake();
    scheduleChanged();
}

// --- memory ------------------------------------------------------------------------

Peripheral* Machine::at(std::uint32_t address) const {
    const std::uint32_t page = (address - 0x40000000) >> 10;
    Peripheral* p = page < page_.size() ? page_[page] : nullptr;
    return p && address - p->base < p->bytes ? p : nullptr;
}

bool Machine::clocked(const Peripheral& p) const {
    if (p.enableRegister == 0) return true;
    return clockEnable[(p.enableRegister - 0x14) / 4] >> p.enableBit & 1;
}

bool Machine::read(std::uint32_t address, int size, std::uint32_t& value) {
    std::uint32_t word = 0;
    if (address >= 0x40000000 && address < 0x40040000) {
        // A peripheral without its clock reads as 0, and so does a free address.
        if (Peripheral* p = at(address); p && clocked(*p)) {
            const std::uint32_t offset = (address & ~3u) - p->base;
            if (!p->steady(offset)) changed();
            word = p->read(offset);
        }
    } else if (address >= 0x1FFFF000 && address < 0x1FFFF810) {
        switch (address & ~3u) {
        case 0x1FFFF7E0: word = 0xFFFF0000 | chip_.flashBytes / 1024; break;
        case 0x1FFFF7E8: word = 0x066DFF50; break; // the unique number of the chip
        case 0x1FFFF7EC: word = 0x57508649; break;
        case 0x1FFFF7F0: word = 0x67241856; break;
        case 0x1FFFF800: word = 0x00FF5AA5; break; // option bytes: no protection
        case 0x1FFFF804: case 0x1FFFF808: case 0x1FFFF80C: word = 0x00FF00FF; break;
        default: word = 0xFFFFFFFF; break;
        }
    } else if ((address & ~3u) == 0xE0042000) {
        word = chip_.device;
    } else if ((address & ~3u) != 0xE0042004) {
        return false;
    }
    value = word >> (8 * (address & 3));
    if (size < 4) value &= (1u << (8 * size)) - 1;
    return true;
}

bool Machine::write(std::uint32_t address, int size, std::uint32_t value) {
    (void)size;
    if (address >= 0x40000000 && address < 0x40040000) {
        if (Peripheral* p = at(address); p && clocked(*p)) p->write((address & ~3u) - p->base, value << (8 * (address & 3)));
        return true;
    }
    if (address - Cpu::kFlashBase < chip_.flashBytes) { // programming: the flash interface takes it
        if (Peripheral* p = at(0x40022000)) p->write(0x80000000u | (address - Cpu::kFlashBase), value);
        return true;
    }
    return (address & ~3u) == 0xE0042004;
}

std::uint32_t Machine::readMemory(std::uint32_t address, int size) {
    address &= ~std::uint32_t(size - 1);
    std::uint32_t v = 0;
    const auto from = [&](const std::vector<std::uint8_t>& memory, std::uint32_t offset) {
        std::memcpy(&v, &memory[offset], size_t(size));
        return v;
    };
    if (address - Cpu::kRamBase <= cpu_.ram().size() - size_t(size)) return from(cpu_.ram(), address - Cpu::kRamBase);
    if (address - Cpu::kFlashBase <= cpu_.flash().size() - size_t(size)) return from(cpu_.flash(), address - Cpu::kFlashBase);
    read(address, size, v);
    return v;
}

void Machine::writeMemory(std::uint32_t address, int size, std::uint32_t value) {
    address &= ~std::uint32_t(size - 1);
    changed();
    if (address - Cpu::kRamBase <= cpu_.ram().size() - size_t(size)) std::memcpy(&cpu_.ram()[address - Cpu::kRamBase], &value, size_t(size));
    else write(address, size, value);
}

void Machine::dmaReady(int channel) {
    for (auto& p : parts_)
        if (clocked(*p)) p->dmaReady(channel);
}

void Machine::serialArrived() {
    for (auto& p : parts_)
        if (clocked(*p) && p->serialArrived()) break;
    scheduleChanged();
}

void Machine::resetPeripherals(std::uint32_t enableRegister, std::uint32_t bits) {
    for (auto& p : parts_)
        if (p->enableRegister == enableRegister && (bits >> p->enableBit & 1)) {
            p->due = kNever;
            p->reset();
        }
    scheduleChanged();
}

void Machine::irq(int number, bool high, int source) {
    std::uint32_t& s = irqSources_[size_t(number)];
    s = high ? s | 1u << source : s & ~(1u << source);
    cpu_.setIrqLine(number, s != 0);
}

void Machine::trigger(int timer, bool high) {
    for (auto& f : triggerListeners) f(timer, high);
    if (high && adcTrigger) adcTrigger(10 * timer);
}

// --- pins -----------------------------------------------------------------------------

PinRef Machine::parsePin(const std::string& name) {
    if (name.size() < 3 || name.size() > 4 || name[0] != 'P' || name[1] < 'A' || name[1] >= 'A' + kPorts) return {};
    int bit = 0;
    for (size_t i = 2; i < name.size(); ++i) {
        if (name[i] < '0' || name[i] > '9') return {};
        bit = bit * 10 + name[i] - '0';
    }
    return bit < 16 ? PinRef{name[1] - 'A', bit} : PinRef{};
}

int Machine::function(const std::string& name) {
    const auto [it, fresh] = functionIds_.try_emplace(name, int(functions_.size()));
    if (fresh) functions_.push_back({name, false, false, {}});
    return it->second;
}

PinRef Machine::pinOf(int f) const { return functions_[size_t(f)].pin; }

void Machine::updateRoutes() {
    for (auto& port : onPin_)
        for (auto& pin : port) pin.clear();
    for (auto& f : functions_) f.pin = {};
    for (const auto& r : chip_.routes) {
        const auto it = functionIds_.find(r.function);
        if (it == functionIds_.end() || (mapr_ & r.mask) != r.value) continue;
        const PinRef p = parsePin(r.pin);
        functions_[size_t(it->second)].pin = p;
        onPin_[size_t(p.port)][size_t(p.bit)].push_back(it->second);
    }
}

void Machine::setRemap(std::uint32_t mapr) {
    mapr_ = mapr;
    updateRoutes();
    for (int p = 0; p < kPorts; ++p) gpioChanged(p);
}

void Machine::drive(int f, bool driven, bool high) {
    Function& s = functions_[size_t(f)];
    if (s.driven == driven && s.high == high) return;
    s.driven = driven;
    s.high = high;
    if (s.pin) gpioChanged(s.pin.port);
}

void Machine::setInput(PinRef pin, bool high, bool quiet) {
    std::uint16_t& e = external_[size_t(pin.port)];
    const std::uint16_t now = high ? e | pin.mask() : e & ~pin.mask();
    if (now == e) return;
    e = now;
    gpioChanged(pin.port, quiet);
}

// Works out what the pins of a port do, from its registers, from the
// peripherals that use them and from the levels outside.
void Machine::gpioChanged(int index, bool quiet) {
    if (updating_[size_t(index)]) { // from inside a callback: once more at the end
        updating_[size_t(index)] = 2;
        return;
    }
    updating_[size_t(index)] = 1;
    // The debug port holds five pins until the program turns it off (AFIO_MAPR).
    std::uint16_t debug = 0;
    const std::uint32_t swj = mapr_ >> 24 & 7;
    if (index == 0 && swj != 4) debug = std::uint16_t(swj == 2 ? 0x6000 : 0xE000);
    if (index == 1 && swj < 2) debug = std::uint16_t(swj == 1 ? 0x0008 : 0x0018);
    do {
        updating_[size_t(index)] = 1;
        const PortRegisters& g = gpio[size_t(index)];
        PortState s;
        std::uint16_t analog = 0;
        for (int bit = 0; bit < 16; ++bit) {
            const std::uint16_t mask = std::uint16_t(1u << bit);
            const std::uint32_t mode = g.config[size_t(bit >> 3)] >> (4 * (bit & 7)) & 15;
            if (debug & mask) {
                if (index == 0 && bit == 14) s.pulldown |= mask;
                else if (!(index == 1 && bit == 3)) s.pullup |= mask;
                continue;
            }
            if ((mode & 3) == 0) {
                if (mode == 0) analog |= mask;
                else if (mode == 8) (g.odr & mask ? s.pullup : s.pulldown) |= mask;
                continue;
            }
            bool driven = true, high = g.odr & mask;
            if (mode & 8) { // a peripheral commands it
                driven = false;
                for (int f : onPin_[size_t(index)][size_t(bit)])
                    if (functions_[size_t(f)].driven) {
                        driven = true;
                        high = functions_[size_t(f)].high;
                        break;
                    }
            }
            if ((mode & 4) && high) driven = false; // open drain
            if (!driven) continue;
            s.out |= mask;
            if (high) s.drive |= mask;
        }
        PortState& now = ports_[size_t(index)];
        const std::uint16_t moved = std::uint16_t((now.out ^ s.out) | (now.drive ^ s.drive));
        const std::uint16_t before = now.level;
        now.out = s.out;
        now.drive = s.drive;
        now.pullup = s.pullup;
        now.pulldown = s.pulldown;
        if (moved && onDrive) onDrive(index);
        now.level = std::uint16_t(((external_[size_t(index)] & ~s.out) | s.drive) & ~analog);
        if (now.level != before) changed();
        if (moved && onOutput) onOutput(index, moved);
        if (const std::uint16_t edges = now.level ^ before; edges && !quiet) {
            const std::uint16_t level = now.level;
            for (auto& p : parts_)
                if (clocked(*p)) p->pinsChanged(index, edges, level);
        }
    } while (updating_[size_t(index)] == 2);
    updating_[size_t(index)] = 0;
}

} // namespace simc::stm32

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/avr/Machine.h"

#include <algorithm>

namespace simc::avr {

std::uint8_t Peripheral::read(int address) { return m_.data(address); }
void Peripheral::write(int address, std::uint8_t value) { m_.data(address) = value; }

// DDRx, PORTx and PINx.
class Machine::PortRegisters final : public Peripheral {
public:
    explicit PortRegisters(Machine& m) : Peripheral(m) {
        for (int i = 0; i < kPorts; ++i) {
            Port& p = m.ports_[size_t(i)];
            const std::string x(1, char('A' + i));
            p.pinReg = m.chip_.reg("PIN" + x);
            p.ddrReg = m.chip_.reg("DDR" + x);
            p.portReg = m.chip_.reg("PORT" + x);
            p.state.exists = p.pinReg >= 0 && p.ddrReg >= 0 && p.portReg >= 0;
            if (!p.state.exists) continue;
            m.hook(p.pinReg, this);
            m.hook(p.ddrReg, this);
            m.hook(p.portReg, this);
            m.markStrobe(p.pinReg);
        }
    }
    std::uint8_t read(int a) override {
        for (const Port& p : m_.ports_)
            if (p.pinReg == a) return p.state.level;
        return m_.data(a);
    }
    void write(int a, std::uint8_t v) override {
        for (int i = 0; i < kPorts; ++i) {
            Port& p = m_.ports_[size_t(i)];
            if (!p.state.exists || (a != p.pinReg && a != p.ddrReg && a != p.portReg)) continue;
            if (a == p.pinReg) {
                // Writing 1 to PINx flips PORTx, except on the oldest chips.
                if (m_.chip_.classicIo) return;
                m_.data(p.portReg) ^= v;
            } else {
                m_.data(a) = v;
            }
            m_.updatePort(i);
            return;
        }
    }
};

namespace {
// Registers that only need to wake the interrupt logic up when written.
class Plain final : public Peripheral {
public:
    using Peripheral::Peripheral;
};
} // namespace

Machine::Machine(const ChipData& chip, double oscillator, bool divideBy8)
    : chip_(chip), oscillator_(oscillator), frequency_(oscillator) {
    divideBy8_ = divideBy8 && chip_.reg("CLKPR") >= 0;
    if (divideBy8_) frequency_ /= 8;
    data_.assign(chip_.ramEnd + 1, 0);
    hooks_.assign(data_.size(), nullptr);
    strobe_.assign(data_.size(), 0);
    flash_.assign(chip_.flashEnd + 1, 0xFF);
    eeprom_.assign(chip_.eepromEnd + 1, 0xFF);
    pcMask_ = (chip_.flashEnd + 1) / 2 - 1;
    wide_ = chip_.core == ChipData::Core::Mega256;
    spl_ = chip_.reg("SPL");
    sph_ = chip_.reg("SPH");
    sregAddr_ = chip_.reg("SREG");
    rampz_ = chip_.reg("RAMPZ");
    eind_ = chip_.reg("EIND");
    spmcsr_ = chip_.reg({"SPMCSR", "SPMCR"});
    mcusr_ = chip_.reg({"MCUSR", "MCUCSR"});
    sleepReg_ = chip_.reg({"SMCR", "MCUCR"});
    sleepEnable_ = chip_.bit("SE");
    sleepBits_[0] = chip_.bit("SM0");
    sleepBits_[1] = chip_.bit("SM1");
    sleepBits_[2] = chip_.bit("SM2");
    pudReg_ = chip_.reg({"SFIOR", "MCUCR"});
    pudBit_ = chip_.bit("PUD");

    auto ports = std::make_unique<PortRegisters>(*this);
    portRegisters_ = ports.get();
    parts_.push_back(std::move(ports));
    parts_.push_back(std::make_unique<Plain>(*this));
    Peripheral* plain = parts_.back().get();
    for (auto make : {makeTimers, makePinInterrupts, makeSerial, makeAnalog, makeSystem})
        for (auto& p : make(*this)) parts_.push_back(std::move(p));
    // The enable bits of the interrupts, where nobody else looks at them.
    for (const Irq& i : irqs_) {
        const auto a = i.enable - data_.data();
        if (!hooks_[size_t(a)]) hooks_[size_t(a)] = plain;
    }
    loadFlash({});
    reset(Reset::PowerOn);
}

Machine::~Machine() = default;

void Machine::hook(int address, Peripheral* p) {
    if (address >= 0) hooks_[size_t(address)] = p;
}
void Machine::markStrobe(int address) {
    if (address >= 0) strobe_[size_t(address)] = 1;
}

void Machine::loadFlash(const std::vector<std::uint8_t>& image) {
    std::fill(flash_.begin(), flash_.end(), std::uint8_t(0xFF));
    std::copy_n(image.begin(), std::min(image.size(), flash_.size()), flash_.begin());
    const size_t words = flash_.size() / 2;
    codeEnd_ = std::uint32_t(std::min((image.size() + 1) / 2, words));
    const auto word = [&](size_t i) { return std::uint16_t(flash_[2 * i] | flash_[2 * i + 1] << 8); };
    code_.resize(words);
    for (size_t i = 0; i < words; ++i) code_[i] = decode(word(i), word((i + 1) % words), chip_);
}

void Machine::loadEeprom(const std::vector<std::uint8_t>& image) {
    std::copy_n(image.begin(), std::min(image.size(), eeprom_.size()), eeprom_.begin());
}

void Machine::reset(Reset cause) {
    const std::uint8_t why = mcusr_ >= 0 && cause != Reset::PowerOn ? data_[size_t(mcusr_)] : 0;
    // The registers go back to 0; the RAM keeps what it had.
    std::fill(data_.begin(), data_.begin() + (cause == Reset::PowerOn ? long(data_.size()) : long(chip_.ramStart)),
              std::uint8_t(0));
    if (mcusr_ >= 0) data_[size_t(mcusr_)] = std::uint8_t(why | int(cause));
    data_[size_t(spl_)] = std::uint8_t(chip_.ramEnd);
    if (sph_ >= 0) data_[size_t(sph_)] = std::uint8_t(chip_.ramEnd >> 8);
    sreg_ = 0;
    pc_ = 0;
    sleeping_ = deepSleep_ = hold_ = lost_ = resetAsked_ = false;
    pending_ = -1;
    for (auto& p : parts_) {
        p->due = kNever;
        p->reset();
    }
    for (int i = 0; i < kPorts; ++i) {
        Port& p = ports_[size_t(i)];
        p.taken = p.takenHigh = p.forcedIn = p.forcedOut = 0;
        if (p.state.exists) updatePort(i, true);
    }
    irqChanged();
    scheduleChanged();
}

void Peripheral::stretch(double ratio) {
    if (due == kNever) return;
    const Cycle now = m_.cycle();
    due = due > now ? now + Cycle(double(due - now) * ratio + 0.5) : now;
}

void Machine::setClockDivider(int divider) {
    const double next = oscillator_ / divider, ratio = next / frequency_;
    if (ratio == 1.0) return;
    baseTime_ = seconds(cycle_);
    baseCycle_ = cycle_;
    frequency_ = next;
    for (auto& p : parts_) p->clockChanged(ratio);
    scheduleChanged();
    clockMoved_ = attention_ = true;
}

void Machine::scheduleChanged() {
    nextDue_ = kNever;
    for (const auto& p : parts_)
        if (!deepSleep_ || p->runsInDeepSleep()) nextDue_ = std::min(nextDue_, p->due);
}

void Machine::serviceEvents() {
    for (auto& p : parts_)
        if (p->due <= cycle_ && (!deepSleep_ || p->runsInDeepSleep())) {
            eventAt_ = p->due;
            p->event();
        }
    eventAt_ = kNever;
    scheduleChanged();
}

bool Machine::run(Cycle until) {
    until_ = until;
    clockMoved_ = false;
    while (cycle_ < until && !clockMoved_) {
        if (nextDue_ <= cycle_) serviceEvents();
        if (resetAsked_) reset(Reset::Watchdog);
        if (attention_) {
            if (irqDirty_) findPending();
            if (hold_) {
                hold_ = false;
            } else if (pending_ >= 0 && (sreg_ & 0x80)) {
                enter(pending_);
                continue;
            } else {
                attention_ = false; // until a flag, an enable bit or SREG changes
            }
        }
        if (sleeping_) {
            cycle_ = std::max(cycle_, std::min(until, nextDue_));
            continue;
        }
        if (pc_ >= codeEnd_) {
            lost_ = true;
            return false;
        }
        execute();
        while (!attention_ && !sleeping_ && cycle_ < until && cycle_ < nextDue_ && pc_ < codeEnd_) execute();
    }
    return !lost_;
}

bool Machine::step() { return run(cycle_ + 1); }

// --- interrupts -------------------------------------------------------------

int Machine::irqNumber(const std::string& vector) const {
    for (size_t i = 0; i < irqNames_.size(); ++i)
        if (irqNames_[i] == vector) return int(i);
    return -1;
}

int Machine::addIrq(const std::string& vector, int flagReg, int flagBit, int enableReg, int enableBit, bool clears,
                    Peripheral* owner) {
    const int number = chip_.vector(vector);
    if (number < 0 || flagReg < 0 || flagBit < 0 || enableReg < 0 || enableBit < 0) return -1;
    irqs_.push_back({number, &data(flagReg), std::uint8_t(1u << flagBit), &data(enableReg), std::uint8_t(1u << enableBit),
                     clears, owner});
    irqNames_.push_back(vector);
    return int(irqs_.size()) - 1;
}

int Machine::addIrq(const std::string& vector, std::uint8_t* flag, std::uint8_t flagMask, int enableReg, int enableBit,
                    Peripheral* owner) {
    const int number = chip_.vector(vector);
    if (number < 0 || enableReg < 0 || enableBit < 0) return -1;
    irqs_.push_back({number, flag, flagMask, &data(enableReg), std::uint8_t(1u << enableBit), false, owner});
    irqNames_.push_back(vector);
    return int(irqs_.size()) - 1;
}

void Machine::raise(int irq) {
    if (irq < 0) return;
    const Irq& i = irqs_[size_t(irq)];
    const bool fresh = !(*i.flag & i.flagMask);
    *i.flag |= i.flagMask;
    if (!fresh) return;
    if (*i.enable & i.enableMask) irqChanged();
    if (onRaise) onRaise(irq);
}

void Machine::clearFlag(int irq) {
    if (irq < 0) return;
    *irqs_[size_t(irq)].flag &= std::uint8_t(~irqs_[size_t(irq)].flagMask);
    irqChanged();
}

bool Machine::enabled(int irq) const {
    return irq >= 0 && (*irqs_[size_t(irq)].enable & irqs_[size_t(irq)].enableMask);
}
bool Machine::flagged(int irq) const { return irq >= 0 && (*irqs_[size_t(irq)].flag & irqs_[size_t(irq)].flagMask); }

void Machine::findPending() {
    irqDirty_ = false;
    pending_ = -1;
    for (size_t i = 0; i < irqs_.size(); ++i) {
        const Irq& q = irqs_[i];
        // The lowest vector goes first.
        if ((*q.flag & q.flagMask) && (*q.enable & q.enableMask) &&
            (pending_ < 0 || q.vector < irqs_[size_t(pending_)].vector))
            pending_ = int(i);
    }
}

void Machine::enter(int number) {
    const Irq& i = irqs_[size_t(number)];
    if (sleeping_) {
        if (deepSleep_) {
            deepSleep_ = false;
            const Cycle slept = cycle_ - sleptAt_;
            for (auto& p : parts_)
                if (!p->runsInDeepSleep()) p->skip(slept);
            scheduleChanged();
        }
        sleeping_ = false;
        cycle_ += 4;
    }
    if (i.clears) *i.flag &= std::uint8_t(~i.flagMask);
    sreg_ &= 0x7F;
    pushPc();
    pc_ = std::uint32_t(i.vector * chip_.vectorBytes / 2) & pcMask_;
    cycle_ += wide_ ? 5 : 4;
    if (i.owner) i.owner->interruptEntered(number);
    irqChanged();
}

void Machine::sleep() {
    if (sleepReg_ < 0 || sleepEnable_ < 0) return;
    const std::uint8_t r = data_[size_t(sleepReg_)];
    if (!(r >> sleepEnable_ & 1)) return;
    int mode = 0;
    for (int i = 0; i < 3; ++i)
        if (sleepBits_[i] >= 0) mode |= (r >> sleepBits_[i] & 1) << i;
    sleeping_ = true;
    attention_ = true;
    if (mode == 1 && onAdcSleep) onAdcSleep();
    if (mode >= 2) {
        deepSleep_ = true;
        sleptAt_ = cycle_ + 1; // SLEEP itself takes one cycle
        scheduleChanged();
    }
}

// --- pins ---------------------------------------------------------------------

PinRef Machine::parsePin(const std::string& n) {
    if (n.size() != 3 || n[0] != 'P' || n[1] < 'A' || n[1] >= 'A' + kPorts || n[2] < '0' || n[2] > '7') return {};
    return {n[1] - 'A', n[2] - '0'};
}

PinRef Machine::pinOf(const std::string& function) const { return parsePin(chip_.pin(function)); }

bool Machine::pinLevel(PinRef p) const { return p && (ports_[size_t(p.port)].state.level & p.mask()); }

void Machine::setInput(PinRef pin, bool high, bool quiet) {
    if (!pin || !ports_[size_t(pin.port)].state.exists) return;
    Port& p = ports_[size_t(pin.port)];
    if (((p.external & pin.mask()) != 0) == high) return;
    p.external ^= pin.mask();
    if (!updating_[size_t(pin.port)]) updatePort(pin.port, quiet);
}

void Machine::setVoltage(PinRef pin, double volts) {
    if (!pin || volts_[size_t(pin.port)][size_t(pin.bit)] == volts) return;
    volts_[size_t(pin.port)][size_t(pin.bit)] = volts;
    if (voltagesChanged) voltagesChanged();
}
double Machine::voltage(PinRef pin) const { return pin ? volts_[size_t(pin.port)][size_t(pin.bit)] : 0.0; }

void Machine::setSupply(double vcc, double aref) {
    vcc_ = vcc;
    aref_ = aref;
}

void Machine::overridePin(PinRef pin, bool on, bool high, Force force) {
    if (!pin) return;
    Port& p = ports_[size_t(pin.port)];
    const auto put = [&](std::uint8_t& mask, bool value) {
        const std::uint8_t before = mask;
        mask = std::uint8_t(value ? mask | pin.mask() : mask & ~pin.mask());
        return mask != before;
    };
    bool changed = put(p.taken, on && force != Force::Input);
    changed |= put(p.takenHigh, on && high);
    changed |= put(p.forcedOut, on && force == Force::Output);
    changed |= put(p.forcedIn, on && force == Force::Input);
    if (changed) updatePort(pin.port);
}

void Machine::updatePort(int index, bool quiet) {
    Port& p = ports_[size_t(index)];
    if (!p.state.exists) return;
    const std::uint8_t ddr = data_[size_t(p.ddrReg)], reg = data_[size_t(p.portReg)];
    const std::uint8_t out = std::uint8_t((ddr | p.forcedOut) & ~p.forcedIn);
    const std::uint8_t drive = std::uint8_t((reg & ~p.taken) | (p.takenHigh & p.taken));
    const bool pullsOff = pudReg_ >= 0 && pudBit_ >= 0 && (data_[size_t(pudReg_)] >> pudBit_ & 1);
    const std::uint8_t pullup = pullsOff ? 0 : std::uint8_t(reg & ~out);

    const std::uint8_t outBefore = p.state.out, driveBefore = p.state.drive;
    // Until the circuit says otherwise, a pin let go stays at the level it
    // had, and a pull-up just turned on takes it to 1.
    const std::uint8_t released = std::uint8_t(outBefore & ~out);
    p.external = std::uint8_t((p.external & ~released) | (driveBefore & released));
    const std::uint8_t newPulls = std::uint8_t(pullup & ~p.state.pullup);
    p.external |= newPulls;
    p.state.out = out;
    p.state.pullup = pullup;
    p.state.drive = drive;
    const std::uint8_t driven = std::uint8_t((out ^ outBefore) | ((drive ^ driveBefore) & out));
    if (driven && onDrive) {
        updating_[size_t(index)] = true;
        onDrive(index);
        updating_[size_t(index)] = false;
    }
    const std::uint8_t level = std::uint8_t((drive & out) | (p.external & ~out));
    const std::uint8_t changed = level ^ p.state.level;
    p.state.level = level;
    if (driven && onOutput) onOutput(index, driven);
    const std::uint8_t seen = std::uint8_t(changed & ~newPulls);
    if (quiet)
        for (auto& part : parts_) part->pinsSettled();
    else if (seen)
        for (auto& part : parts_) part->pinsChanged(index, seen, level);
}

std::uint8_t Machine::readData(int address) { return load(address); }
void Machine::writeData(int address, std::uint8_t value) { store(address, value); }

} // namespace simc::avr

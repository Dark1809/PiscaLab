// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/mcu/SimavrBackend.h"

#include "simc/core/Text.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>

extern "C" {
#include <sim_avr.h>
#include <sim_elf.h>
#include <avr_ioport.h>
#include <avr_uart.h>
#include <avr_adc.h>
#include <avr_extint.h>
#include <avr_timer.h>
#include <avr_twi.h>
}

namespace simc::mcu {
namespace {

constexpr size_t kMaxFlash = 256 * 1024; // the largest AVR the app offers (ATmega2560)

bool readIntelHex(const std::string& path, std::vector<uint8_t>& out, std::string& error) {
    std::ifstream f(path);
    if (!f) { error = translate("Core", "Não consegui abrir o arquivo."); return false; }

    out.clear();
    std::string line;
    uint32_t base = 0;
    int n = 0;
    while (std::getline(f, line)) {
        ++n;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        auto fail = [&](const std::string& why) {
            error = fillText(translate("Core", "Linha %1: %2"), {std::to_string(n), why});
            return false;
        };
        if (line[0] != ':' || line.size() < 11 || line.size() % 2 != 1)
            return fail(translate("Core", "isso não parece Intel HEX."));
        if (line.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos)
            return fail(translate("Core", "caractere inválido."));

        std::vector<uint8_t> b;
        uint8_t sum = 0;
        for (size_t i = 1; i < line.size(); i += 2) {
            b.push_back(static_cast<uint8_t>(std::stoul(line.substr(i, 2), nullptr, 16)));
            sum += b.back();
        }
        if (b.size() != b[0] + 5u) return fail(translate("Core", "tamanho errado."));
        if (sum != 0) return fail(translate("Core", "checksum inválido."));

        const uint32_t addr = (b[1] << 8) | b[2];
        switch (b[3]) {
        case 0x00: {
            const size_t start = size_t(base) + addr, end = start + b[0];
            if (end > kMaxFlash)
                return fail(translate("Core", "o programa é maior que a memória de qualquer chip."));
            if (out.size() < end) out.resize(end, 0xFF);
            std::copy(b.begin() + 4, b.begin() + 4 + b[0], out.begin() + start);
            break;
        }
        case 0x01:
            if (out.empty()) { error = translate("Core", "O .hex está vazio."); return false; }
            return true;
        case 0x02:
        case 0x04:
            if (b[0] != 2) return fail(translate("Core", "registro de endereço inválido."));
            base = uint32_t((b[4] << 8) | b[5]) << (b[3] == 0x02 ? 4 : 16);
            break;
        case 0x03:
        case 0x05: break;
        default: return fail(translate("Core", "tipo de registro desconhecido."));
        }
    }
    error = translate("Core", "O .hex está incompleto (sem registro de fim).");
    return false;
}

bool readElf(const std::string& path, std::vector<uint8_t>& out, std::string& error) {
    elf_firmware_t fw;
    std::memset(&fw, 0, sizeof fw);
    if (elf_read_firmware(path.c_str(), &fw) != 0 || !fw.flash || !fw.flashsize) {
        error = translate("Core", "Não consegui ler o .elf.");
        return false;
    }
    if (size_t(fw.flashbase) + fw.flashsize > kMaxFlash) {
        std::free(fw.flash);
        error = translate("Core", "O programa é maior que a memória de qualquer chip.");
        return false;
    }
    out.assign(fw.flashbase, 0xFF);
    out.insert(out.end(), fw.flash, fw.flash + fw.flashsize);
    std::free(fw.flash);
    return true;
}

// Pins of the I2C hardware (datasheets): SDA, SCL.
std::pair<std::string, std::string> twiPins(const std::string& chip) {
    if (chip.rfind("attiny", 0) == 0) return {};
    if (chip == "atmega2560" || chip == "atmega1280" || chip == "atmega64" || chip == "atmega128") return {"PD1", "PD0"};
    for (const char* large : {"atmega16", "atmega32", "atmega164", "atmega324", "atmega644", "atmega1284"})
        if (chip.rfind(large, 0) == 0 && chip.rfind("atmega168", 0) != 0 && chip.rfind("atmega328", 0) != 0 &&
            chip.find('u') == std::string::npos)
            return {"PC1", "PC0"};
    return {"PC4", "PC5"};
}

} // namespace

SimavrBackend::SimavrBackend(uint32_t frequency, std::string chip) : freq_(frequency), chip_(std::move(chip)) {}
SimavrBackend::~SimavrBackend() { destroy(); }

void SimavrBackend::destroy() {
    if (!avr_) return;
    avr_terminate(avr_);
    std::free(avr_);
    avr_ = nullptr;
    uartIn_ = nullptr;
    twiIn_ = nullptr;
}

bool SimavrBackend::create(std::string& error) {
    destroy();
    avr_ = avr_make_mcu_by_name(chip_.c_str());
    if (!avr_) { error = fillText(translate("Core", "O simavr não conhece o %1."), {chip_}); return false; }
    avr_init(avr_);
    if (flash_.size() > size_t(avr_->flashend) + 1) {
        error = fillText(translate("Core", "O programa (%1 KB) não cabe nos %2 KB de memória do %3."),
                         {std::to_string(flash_.size() / 1024 + 1), std::to_string((avr_->flashend + 1) / 1024), chip_});
        destroy();
        return false;
    }
    avr_->frequency = freq_;
    avr_->vcc = avr_->avcc = avr_->aref = 5000;
    // Real-time pacing is done by the caller; simavr must never sleep.
    avr_->sleep = [](avr_t*, avr_cycle_count_t) {};
    std::memcpy(avr_->flash, flash_.data(), flash_.size());
    avr_->codeend = avr_->flashend;
    avr_->pc = 0;

    uint32_t flags = 0;
    avr_ioctl(avr_, AVR_IOCTL_UART_GET_FLAGS('0'), &flags);
    flags &= ~AVR_UART_FLAG_STDIO;
    avr_ioctl(avr_, AVR_IOCTL_UART_SET_FLAGS('0'), &flags);

    // Chips without a UART (ATtiny85, ATtiny84) have no serial port.
    auto irq = [this](int i) { return avr_io_getirq(avr_, AVR_IOCTL_UART_GETIRQ('0'), i); };
    uartIn_ = irq(UART_IRQ_INPUT);
    if (auto* out = irq(UART_IRQ_OUTPUT)) avr_irq_register_notify(out, onUartOutput, this);
    if (auto* on = irq(UART_IRQ_OUT_XON)) avr_irq_register_notify(on, onXon, this);
    if (auto* off = irq(UART_IRQ_OUT_XOFF)) avr_irq_register_notify(off, onXoff, this);

    // simavr 1.6 ignores a new OCRnx while a timer runs in a PWM mode whose top
    // is ICRn (the usual servo set-up): the pulse would never change. Its fast
    // PWM code computes the same period and does follow OCRnx.
    for (avr_io_t* io = avr_->io_port; io; io = io->next) {
        if (!io->kind || std::strcmp(io->kind, "timer") != 0) continue;
        auto* timer = reinterpret_cast<avr_timer_t*>(io); // io is its first member
        for (auto& op : timer->wgm_op)
            if (op.kind == avr_timer_wgm_pwm && op.top == avr_timer_wgm_reg_icr) op.kind = avr_timer_wgm_fast_pwm;
    }

    // An external interrupt pin at 0 makes simavr look at it in every single
    // cycle, used or not: over a third of the time. We do it once per step.
    for (uint8_t i = 0; i < EXTINT_COUNT; ++i) avr_extint_set_strict_lvl_trig(avr_, i, 0);

    // The I/O ports this core has (PORTA..PORTL).
    ports_.clear();
    edges_.clear();
    stepStart_ = 0;
    for (char c = 'A'; c <= 'L'; ++c) {
        avr_ioport_state_t st{};
        if (avr_ioctl(avr_, AVR_IOCTL_IOPORT_GETSTATE(c), &st) != 0) continue;
        ports_.push_back(c);
        PortEdges& e = edges_[c];
        e.owner = this;
        e.name = c;
        e.ddr = uint8_t(st.ddr);
        e.port = uint8_t(st.port);
        for (int bit = 0; bit < 8; ++bit) {
            e.irq[size_t(bit)] = avr_io_getirq(avr_, AVR_IOCTL_IOPORT_GETIRQ(c), bit);
            if (auto* pin = e.irq[size_t(bit)]) avr_irq_register_notify(pin, onPin, &e);
        }
        if (auto* ddr = avr_io_getirq(avr_, AVR_IOCTL_IOPORT_GETIRQ(c), IOPORT_IRQ_DIRECTION_ALL))
            avr_irq_register_notify(ddr, onDirection, &e);
        if (auto* reg = avr_io_getirq(avr_, AVR_IOCTL_IOPORT_GETIRQ(c), IOPORT_IRQ_REG_PORT))
            avr_irq_register_notify(reg, onPortRegister, &e);
    }

    for (size_t i = 0; i < adc_.size(); ++i) adc_[i] = avr_io_getirq(avr_, AVR_IOCTL_ADC_GETIRQ, int(ADC_IRQ_ADC0 + i));

    std::tie(twiSda_, twiScl_) = twiPins(chip_);
    twiDevice_ = -1;
    if (auto* out = avr_io_getirq(avr_, AVR_IOCTL_TWI_GETIRQ(0), TWI_IRQ_OUTPUT)) {
        avr_irq_register_notify(out, onTwi, this);
        twiIn_ = avr_io_getirq(avr_, AVR_IOCTL_TWI_GETIRQ(0), TWI_IRQ_INPUT);
    }
    pinEvents_.clear();
    i2cMessages_.clear();
    i2cMisses_.clear();
    wires_.clear();
    held_.clear();
    std::fill(active_.begin(), active_.end(), false);
    setUpFast();

    rx_.clear();
    tx_.clear();
    xon_ = false;
    targetCycle_ = 0;
    return true;
}

bool SimavrBackend::load(const std::string& path, std::string& error) {
    std::vector<uint8_t> image;
    char magic[4] = {};
    std::ifstream(path, std::ios::binary).read(magic, 4);
    const bool elf = std::memcmp(magic, "\x7f" "ELF", 4) == 0;
    if (!(elf ? readElf(path, image, error) : readIntelHex(path, image, error))) return false;
    flash_ = std::move(image);
    return create(error);
}

void SimavrBackend::reset() {
    if (flash_.empty()) return;
    std::string ignored;
    create(ignored);
}

// INT0, INT1... set to "low level" ask again for as long as the pin is at 0.
void SimavrBackend::repeatLowLevelInterrupts() {
    if (!avr_->sreg[S_I]) return;
    for (avr_io_t* io = avr_->io_port; io; io = io->next) {
        if (!io->kind || std::strcmp(io->kind, "extint") != 0) continue;
        auto* ext = reinterpret_cast<avr_extint_t*>(io); // io is its first member
        for (auto& e : ext->eint) {
            if (!e.port_ioctl || !e.isc[1].reg || !avr_regbit_get(avr_, e.vector.enable)) continue;
            if (avr_regbit_get_array(avr_, e.isc, 2) != 0 || avr_regbit_get(avr_, e.vector.raised) || e.vector.pending) continue;
            avr_ioport_state_t s{};
            if (avr_ioctl(avr_, AVR_IOCTL_IOPORT_GETSTATE(char(e.port_ioctl & 0xFF)), &s) == 0 && !(s.pin >> e.port_pin & 1))
                avr_raise_interrupt(avr_, &e.vector);
        }
    }
}

bool SimavrBackend::runFor(double seconds) {
    if (!avr_) return false;
    repeatLowLevelInterrupts();
    stepStart_ = avr_->cycle;
    pinEvents_.clear();
    i2cMessages_.clear();
    for (auto& [name, port] : edges_)
        for (auto& t : port.pins) {
            t.highCycles = 0;
            t.edges = 0;
        }
    targetCycle_ += uint64_t(seconds * freq_ + 0.5);
    const avr_cycle_count_t target = targetCycle_;
    while (avr_->cycle < target) {
        if (!rx_.empty() && xon_) feedUart();
        const int state = avr_run(avr_);
        if (state == cpu_Done || state == cpu_Crashed) return false;
    }
    return true;
}

double SimavrBackend::time() const {
    return avr_ ? double(avr_->cycle) / freq_ : 0.0;
}

std::vector<PinState> SimavrBackend::pins() const {
    std::vector<PinState> result;
    if (!avr_) return result;
    result.reserve(ports_.size() * 8);
    for (char c : ports_) {
        const PortEdges& s = edges_.at(c);
        for (int bit = 0; bit < 8; ++bit) {
            const bool out = (s.ddr >> bit) & 1;
            const bool port = (s.port >> bit) & 1;
            const PinTrace& t = s.pins[size_t(bit)];
            PinState p{std::string("P") + c + char('0' + bit), out, out && t.high, !out && port};
            if (out && t.edges == 1 && t.since > stepStart_) p.edge = double(t.since - stepStart_) / freq_;
            if (out && t.edges > 1 && avr_->cycle > stepStart_) {
                // PWM faster than the step: the circuit gets the average.
                const uint64_t high = t.highCycles + (t.high ? avr_->cycle - std::max(t.since, stepStart_) : 0);
                p.level = double(high) / double(avr_->cycle - stepStart_);
            }
            result.push_back(p);
        }
    }
    return result;
}

void SimavrBackend::setInput(const std::string& pin, bool high) {
    if (!avr_ || pin.size() != 3 || pin[0] != 'P') return;
    const char port = pin[1];
    const int bit = pin[2] - '0';
    const auto it = edges_.find(port);
    if (it == edges_.end() || bit < 0 || bit > 7) return;
    if (isWire(pin)) return; // its level comes from the bus itself
    if (avr_irq_t* irq = it->second.irq[size_t(bit)]) avr_raise_irq(irq, high ? 1 : 0);
}

void SimavrBackend::settleInput(const std::string& pin, bool high) {
    if (!avr_) return;
    // The interrupts a pin can ask for that nobody had asked for yet.
    std::vector<avr_int_vector_t*> quiet;
    const auto add = [&](avr_int_vector_t& v) {
        if (v.vector && !v.pending && !avr_regbit_get(avr_, v.raised)) quiet.push_back(&v);
    };
    for (avr_io_t* io = avr_->io_port; io; io = io->next) {
        if (!io->kind) continue;
        // io is the first member of both.
        if (std::strcmp(io->kind, "port") == 0) add(reinterpret_cast<avr_ioport_t*>(io)->pcint);
        if (std::strcmp(io->kind, "extint") == 0)
            for (auto& e : reinterpret_cast<avr_extint_t*>(io)->eint)
                if (e.port_ioctl) add(e.vector);
    }
    setInput(pin, high);
    for (auto* v : quiet)
        if (v->pending || avr_regbit_get(avr_, v->raised)) avr_clear_interrupt(avr_, v);
}

void SimavrBackend::setAnalog(int channel, double volts) {
    if (!avr_ || channel < 0 || channel > 15) return;
    if (avr_irq_t* irq = adc_[size_t(channel)]) avr_raise_irq(irq, uint32_t(std::max(0.0, volts) * 1000.0 + 0.5));
}

void SimavrBackend::setSupply(double vcc, double aref) {
    if (!avr_) return;
    avr_->vcc = avr_->avcc = uint32_t(std::max(0.0, vcc) * 1000.0 + 0.5);
    avr_->aref = uint32_t(std::max(0.0, aref) * 1000.0 + 0.5);
}

void SimavrBackend::serialWrite(const std::string& data) {
    rx_.insert(rx_.end(), data.begin(), data.end());
}

std::string SimavrBackend::serialRead() {
    std::string s;
    s.swap(tx_);
    return s;
}

void SimavrBackend::feedUart() {
    if (feeding_ || !uartIn_) return;
    feeding_ = true;
    while (xon_ && !rx_.empty()) {
        const uint8_t c = rx_.front();
        rx_.pop_front();
        avr_raise_irq(uartIn_, c);
    }
    feeding_ = false;
}

void SimavrBackend::onUartOutput(avr_irq_t*, uint32_t value, void* self) {
    static_cast<SimavrBackend*>(self)->tx_ += static_cast<char>(value);
}
void SimavrBackend::onPin(avr_irq_t* irq, uint32_t value, void* port) {
    auto* e = static_cast<PortEdges*>(port);
    const size_t bit = size_t(irq->irq) & 7;
    PinTrace& t = e->pins[bit];
    const bool high = (value & 1) != 0;
    if (high == t.high) return;
    const uint64_t now = e->owner->avr_->cycle;
    if (t.high) t.highCycles += now - std::max(t.since, e->owner->stepStart_);
    t.high = high;
    t.since = now;
    ++t.edges;
    if (e->watch[bit] >= 0 && (e->ddr >> bit & 1)) e->owner->pinEvent(e->watch[bit], high);
}

void SimavrBackend::pinEvent(int watch, bool high) {
    pinEvents_.push_back({watch, high, double(avr_->cycle - stepStart_) / freq_});
    for (size_t i = 0; i < reads_.size(); ++i) {
        if (watch != reads_[i].rw && watch != reads_[i].enable) continue;
        const std::string& other = watched_[size_t(watch == reads_[i].rw ? reads_[i].enable : reads_[i].rw)];
        const PortEdges& e = edges_.at(other[1]);
        const size_t bit = size_t(other[2] - '0');
        const bool now = high && (e.ddr >> bit & 1) && e.pins[bit].high;
        if (now == active_[i]) continue;
        active_[i] = now;
        if (ask_) ask_();
    }
}

void SimavrBackend::holdInput(const std::string& pin, std::optional<bool> high) {
    if (!avr_ || pin.size() != 3 || !edges_.count(pin[1])) return;
    if (high) held_[pin] = *high;
    else if (!held_.erase(pin)) return;
    driveWires();
}

// Both are called just before simavr changes the pins, so what the I2C
// devices answer is already what the program reads next.
void SimavrBackend::onDirection(avr_irq_t*, uint32_t value, void* port) {
    auto* e = static_cast<PortEdges*>(port);
    const uint8_t fresh = uint8_t(value) & uint8_t(~e->ddr);
    e->ddr = uint8_t(value);
    // A pin that becomes an output with the level it already had.
    for (size_t bit = 0; bit < 8; ++bit)
        if ((fresh >> bit & 1) && e->watch[bit] >= 0) e->owner->pinEvent(e->watch[bit], bool(e->port >> bit & 1));
    e->owner->followWires();
}
void SimavrBackend::onPortRegister(avr_irq_t*, uint32_t value, void* port) {
    auto* e = static_cast<PortEdges*>(port);
    e->port = uint8_t(value);
    e->owner->followWires();
}

// ---- I2C ----

void SimavrBackend::watchPins(const std::vector<std::string>& names) {
    watched_ = names;
    setUpFast();
}

void SimavrBackend::setI2cDevices(const std::vector<I2cDevice>& devices) {
    devices_ = devices;
    twiDevice_ = -1;
    setUpFast();
}

void SimavrBackend::setUpFast() {
    if (!avr_) return;
    for (auto& [name, port] : edges_) port.watch.fill(-1);
    for (size_t i = 0; i < watched_.size(); ++i) {
        const std::string& p = watched_[i];
        if (p.size() == 3 && edges_.count(p[1])) edges_[p[1]].watch[size_t(p[2] - '0') & 7] = int(i);
    }
    std::vector<Wires> now;
    for (const auto& d : devices_) {
        const auto same = [&](const Wires& w) { return !w.crossed && w.sda == d.sda && w.scl == d.scl; };
        if (d.sda.size() != 3 || d.scl.size() != 3 || !edges_.count(d.sda[1]) || !edges_.count(d.scl[1])) continue;
        if (std::any_of(now.begin(), now.end(), same)) continue;
        Wires w;
        w.sda = d.sda;
        w.scl = d.scl;
        w.sdaLevel = line(w.sda);
        w.sclLevel = line(w.scl);
        now.push_back(w);
        std::swap(w.sda, w.scl);
        std::swap(w.sdaLevel, w.sclLevel);
        w.crossed = true;
        now.push_back(w);
    }
    wires_ = std::move(now);
    driveWires();
}

int SimavrBackend::deviceAt(const std::string& sda, const std::string& scl, int address) {
    for (size_t i = 0; i < devices_.size(); ++i)
        if (devices_[i].sda == sda && devices_[i].scl == scl && devices_[i].address == address) return int(i);
    if (i2cMisses_.size() < 128) i2cMisses_.insert({sda, scl, address});
    return -1;
}

void SimavrBackend::onTwi(avr_irq_t*, uint32_t value, void* self) {
    auto* b = static_cast<SimavrBackend*>(self);
    avr_twi_msg_irq_t m;
    m.u.v = value;
    const auto reply = [&](uint8_t msg, uint8_t data) {
        if (b->twiIn_) avr_raise_irq(b->twiIn_, avr_twi_irq_msg(msg, m.u.twi.addr, data));
    };
    if (m.u.twi.msg & TWI_COND_STOP) b->twiDevice_ = -1;
    if (m.u.twi.msg & TWI_COND_START) {
        b->twiDevice_ = b->deviceAt(b->twiSda_, b->twiScl_, m.u.twi.addr >> 1);
        if (b->twiDevice_ < 0) return; // nobody acknowledges
        if (!(m.u.twi.addr & 1)) b->i2cBytes(b->twiDevice_, true, nullptr, 0);
        reply(TWI_COND_ACK, 1);
        return;
    }
    if (b->twiDevice_ < 0) return;
    if (m.u.twi.msg & TWI_COND_WRITE) {
        const uint8_t byte = m.u.twi.data;
        b->i2cBytes(b->twiDevice_, false, &byte, 1);
        reply(TWI_COND_ACK, 1);
    } else if (m.u.twi.msg & TWI_COND_READ) {
        reply(TWI_COND_READ, b->devices_[size_t(b->twiDevice_)].readValue);
    }
}

bool SimavrBackend::isWire(const std::string& pin) const {
    return std::any_of(wires_.begin(), wires_.end(), [&](const Wires& w) { return w.sda == pin || w.scl == pin; });
}

bool SimavrBackend::line(const std::string& pin) const {
    // An input is released: the pull-up of the bus takes it to 1.
    const PortEdges& e = edges_.at(pin[1]);
    const int bit = pin[2] - '0';
    return !(e.ddr >> bit & 1) || (e.port >> bit & 1);
}

void SimavrBackend::followWires() {
    if (wires_.empty()) return;
    for (auto& w : wires_) follow(w, line(w.sda), line(w.scl));
    driveWires();
}

void SimavrBackend::follow(Wires& w, bool sda, bool scl) {
    using State = Wires::State;
    if (sda == w.sdaLevel && scl == w.sclLevel) return;
    if (scl && w.sclLevel && sda != w.sdaLevel) {
        // SDA moved while SCL is high: start (down) or stop (up).
        w.state = sda ? State::Idle : State::Address;
        w.bit = 0;
        w.shift = 0;
        w.answering = false;
    } else if (scl && !w.sclLevel && w.state != State::Idle) {
        if (w.bit < 8 && w.state != State::Read) w.shift = uint8_t(w.shift << 1 | (sda ? 1 : 0));
        if (w.bit == 8 && w.state == State::Read) w.last = sda;
        ++w.bit;
    } else if (!scl && w.sclLevel && w.state != State::Idle) {
        const uint8_t byte = w.device >= 0 && w.device < int(devices_.size()) ? devices_[size_t(w.device)].readValue : 0xFF;
        if (w.bit == 8) {
            if (w.state == State::Address) {
                w.device = deviceAt(w.sda, w.scl, w.shift >> 1);
                w.started = true;
                w.answering = w.device >= 0;
                if (w.device < 0) w.state = State::Idle;
            } else if (w.state == State::Write) {
                i2cBytes(w.device, false, &w.shift, 1);
                w.answering = true;
            } else {
                w.answering = false; // the master acknowledges
            }
        } else if (w.bit >= 9) {
            w.bit = 0;
            w.answering = false;
            if (w.state == State::Address) {
                w.state = w.shift & 1 ? State::Read : State::Write;
                w.last = false;
                if (w.state == State::Write) i2cBytes(w.device, true, nullptr, 0);
            }
            if (w.state == State::Read) {
                if (w.last) w.state = State::Idle;
                else w.answering = !(byte >> 7 & 1);
            }
            w.shift = 0;
        } else if (w.state == State::Read) {
            w.answering = !(byte >> (7 - w.bit) & 1);
        }
    }
    w.sdaLevel = sda;
    w.sclLevel = scl;
}

void SimavrBackend::driveWires() {
    std::map<char, avr_ioport_external_t> external;
    for (char c : ports_) external[c] = {static_cast<unsigned long>(c), 0, 0};
    const auto put = [&](const std::string& pin, bool high) {
        auto& e = external[pin[1]];
        const unsigned mask = 1u << (pin[2] - '0');
        e.mask |= mask;
        if (high) e.value |= mask;
        // Input pins on another port than the one being written.
        const PortEdges& p = edges_.at(pin[1]);
        if (p.ddr & mask) return;
        if (auto* irq = p.irq[size_t(pin[2] - '0')]) avr_raise_irq(irq, high ? 1 : 0);
    };
    for (const auto& w : wires_) {
        if (w.crossed) continue;
        put(w.sda, w.sdaLevel && !w.answering);
        put(w.scl, w.sclLevel);
    }
    for (const auto& [pin, high] : held_) put(pin, high);
    for (auto& [name, e] : external) avr_ioctl(avr_, AVR_IOCTL_IOPORT_SET_EXTERNAL(name), &e);
}
void SimavrBackend::onXon(avr_irq_t*, uint32_t, void* self) {
    static_cast<SimavrBackend*>(self)->xon_ = true;
}
void SimavrBackend::onXoff(avr_irq_t*, uint32_t, void* self) {
    static_cast<SimavrBackend*>(self)->xon_ = false;
}

} // namespace simc::mcu

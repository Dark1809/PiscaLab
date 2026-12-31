// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/avr/ChipData.h"

#include <sstream>

namespace simc::avr {
namespace {

struct Row {
    const char* id;
    std::uint32_t signature, ramStart, ramEnd, flashEnd, eepromEnd;
    int vectorBytes;
    const char *registers, *bits, *vectors;
};

const Row kRows[] = {
#include "ChipRegisters.inc"
};

std::map<std::string, int> numbers(const char* text) {
    std::map<std::string, int> out;
    std::istringstream in(text);
    for (std::string item; in >> item;) {
        const auto eq = item.find('=');
        out[item.substr(0, eq)] = std::stoi(item.substr(eq + 1));
    }
    return out;
}

// "OC0A=PD6 INT0=PD2 ADC0-5=PC0": a range takes consecutive pins.
void addPins(std::map<std::string, std::string>& pins, const char* text) {
    std::istringstream in(text);
    for (std::string item; in >> item;) {
        const auto eq = item.find('=');
        std::string name = item.substr(0, eq), pin = item.substr(eq + 1);
        const auto dash = name.find('-');
        if (dash == std::string::npos) {
            pins[name] = pin;
            continue;
        }
        const int last = std::stoi(name.substr(dash + 1));
        size_t digits = dash;
        while (digits > 0 && std::isdigit(static_cast<unsigned char>(name[digits - 1]))) --digits;
        const int first = std::stoi(name.substr(digits, dash - digits));
        const std::string base = name.substr(0, digits);
        for (int n = first; n <= last; ++n)
            pins[base + std::to_string(n)] = pin.substr(0, 2) + char(pin[2] + (n - first));
    }
}

// Alternate port functions, from the "Pin Configurations" and "Alternate
// Port Functions" pages of each datasheet.
const char* const kMega328 =
    "OC0A=PD6 OC0B=PD5 OC1A=PB1 OC1B=PB2 OC2A=PB3 OC2B=PD3 INT0=PD2 INT1=PD3 ICP1=PB0 T0=PD4 T1=PD5 "
    "PCINT0-7=PB0 PCINT8-14=PC0 PCINT16-23=PD0 ADC0-5=PC0 AIN0=PD6 AIN1=PD7 "
    "SS=PB2 MOSI=PB3 MISO=PB4 SCK=PB5 RXD0=PD0 TXD0=PD1 SDA=PC4 SCL=PC5";
const char* const kMega8 =
    "OC1A=PB1 OC1B=PB2 OC2A=PB3 INT0=PD2 INT1=PD3 ICP1=PB0 T0=PD4 T1=PD5 ADC0-5=PC0 AIN0=PD6 AIN1=PD7 "
    "SS=PB2 MOSI=PB3 MISO=PB4 SCK=PB5 RXD0=PD0 TXD0=PD1 SDA=PC4 SCL=PC5";
const char* const kMega32 =
    "OC0A=PB3 OC1A=PD5 OC1B=PD4 OC2A=PD7 INT0=PD2 INT1=PD3 INT2=PB2 ICP1=PD6 T0=PB0 T1=PB1 ADC0-7=PA0 "
    "AIN0=PB2 AIN1=PB3 SS=PB4 MOSI=PB5 MISO=PB6 SCK=PB7 RXD0=PD0 TXD0=PD1 SCL=PC0 SDA=PC1";
const char* const kMega644 =
    "OC0A=PB3 OC0B=PB4 OC1A=PD5 OC1B=PD4 OC2A=PD7 OC2B=PD6 INT0=PD2 INT1=PD3 INT2=PB2 ICP1=PD6 T0=PB0 T1=PB1 "
    "PCINT0-7=PA0 PCINT8-15=PB0 PCINT16-23=PC0 PCINT24-31=PD0 ADC0-7=PA0 AIN0=PB2 AIN1=PB3 "
    "SS=PB4 MOSI=PB5 MISO=PB6 SCK=PB7 RXD0=PD0 TXD0=PD1 RXD1=PD2 TXD1=PD3 SCL=PC0 SDA=PC1";
const char* const kMega1284 = "OC3A=PB6 OC3B=PB7 ICP3=PB5 T3=PD0";
const char* const kMega2560 =
    "OC0A=PB7 OC0B=PG5 OC1A=PB5 OC1B=PB6 OC1C=PB7 OC2A=PB4 OC2B=PH6 OC3A=PE3 OC3B=PE4 OC3C=PE5 "
    "OC4A=PH3 OC4B=PH4 OC4C=PH5 OC5A=PL3 OC5B=PL4 OC5C=PL5 INT0-3=PD0 INT4-7=PE4 "
    "PCINT0-7=PB0 PCINT8=PE0 PCINT9-15=PJ0 PCINT16-23=PK0 ICP1=PD4 ICP3=PE7 ICP4=PL0 ICP5=PL1 "
    "T0=PD7 T1=PD6 T3=PE6 T4=PH7 T5=PL2 ADC0-7=PF0 ADC8-15=PK0 AIN0=PE2 AIN1=PE3 "
    "SS=PB0 SCK=PB1 MOSI=PB2 MISO=PB3 RXD0=PE0 TXD0=PE1 RXD1=PD2 TXD1=PD3 RXD2=PH0 TXD2=PH1 RXD3=PJ0 TXD3=PJ1 "
    "SCL=PD0 SDA=PD1";
const char* const kTiny85 =
    "OC0A=PB0 OC0B=PB1 OC1A=PB1 NOC1A=PB0 OC1B=PB4 NOC1B=PB3 INT0=PB2 PCINT0-5=PB0 T0=PB2 "
    "ADC0=PB5 ADC1=PB2 ADC2=PB4 ADC3=PB3 AIN0=PB0 AIN1=PB1 DI=PB0 DO=PB1 USCK=PB2";
const char* const kTiny84 =
    "OC0A=PB2 OC0B=PA7 OC1A=PA6 OC1B=PA5 INT0=PB2 PCINT0-7=PA0 PCINT8-11=PB0 ICP1=PA7 T0=PA3 T1=PA4 "
    "ADC0-7=PA0 AIN0=PA1 AIN1=PA2 DI=PA6 DO=PA5 USCK=PA4";
const char* const kTiny2313 =
    "OC0A=PB2 OC0B=PD5 OC1A=PB3 OC1B=PB4 INT0=PD2 INT1=PD3 PCINT0-7=PB0 ICP1=PD6 T0=PD4 T1=PD5 "
    "AIN0=PB0 AIN1=PB1 RXD0=PD0 TXD0=PD1 DI=PB5 DO=PB6 USCK=PB7";

ChipData make(const Row& r) {
    using Core = ChipData::Core;
    using Adc = ChipData::Adc;
    ChipData c;
    c.id = r.id;
    c.signature = r.signature;
    c.ramStart = r.ramStart;
    c.ramEnd = r.ramEnd;
    c.flashEnd = r.flashEnd;
    c.eepromEnd = r.eepromEnd;
    c.vectorBytes = r.vectorBytes;
    c.registers = numbers(r.registers);
    c.bits = numbers(r.bits);
    c.vectors = numbers(r.vectors);
    const struct {
        const char* id;
        const char *pins, *more;
        Core core;
        bool classic;
        Adc adc;
    } kinds[] = {
        {"atmega328p", kMega328, "", Core::Mega, false, Adc::Mega328},
        {"atmega328", kMega328, "", Core::Mega, false, Adc::Mega328},
        {"atmega168p", kMega328, "", Core::Mega, false, Adc::Mega328},
        {"atmega88p", kMega328, "", Core::Mega, false, Adc::Mega328},
        {"atmega8", kMega8, "", Core::Mega, true, Adc::Mega8},
        {"atmega16", kMega32, "", Core::Mega, true, Adc::MegaOld},
        {"atmega32", kMega32, "", Core::Mega, true, Adc::MegaOld},
        {"atmega644p", kMega644, "", Core::Mega, false, Adc::MegaDiff},
        {"atmega1284p", kMega644, kMega1284, Core::Mega, false, Adc::MegaDiff},
        {"atmega2560", kMega2560, "", Core::Mega256, false, Adc::MegaDiff},
        {"attiny85", kTiny85, "", Core::Tiny, false, Adc::Tiny85},
        {"attiny84", kTiny84, "", Core::Tiny, false, Adc::Tiny84},
        {"attiny2313", kTiny2313, "", Core::Tiny, false, Adc::None},
    };
    for (const auto& k : kinds) {
        if (c.id != k.id) continue;
        addPins(c.pins, k.pins);
        addPins(c.pins, k.more);
        c.core = k.core;
        c.classicIo = k.classic;
        c.adc = k.adc;
    }
    return c;
}

int find(const std::map<std::string, int>& m, const std::string& name) {
    const auto it = m.find(name);
    return it == m.end() ? -1 : it->second;
}

} // namespace

int ChipData::reg(const std::string& name) const { return find(registers, name); }
int ChipData::bit(const std::string& name) const { return find(bits, name); }
int ChipData::vector(const std::string& name) const { return find(vectors, name); }
int ChipData::reg(std::initializer_list<const char*> names) const {
    for (const char* n : names)
        if (const int a = reg(std::string(n)); a >= 0) return a;
    return -1;
}
int ChipData::bit(std::initializer_list<const char*> names) const {
    for (const char* n : names)
        if (const int b = bit(std::string(n)); b >= 0) return b;
    return -1;
}
std::string ChipData::pin(const std::string& function) const {
    const auto it = pins.find(function);
    return it == pins.end() ? std::string() : it->second;
}

const std::vector<ChipData>& chips() {
    static const std::vector<ChipData> all = [] {
        std::vector<ChipData> v;
        for (const Row& r : kRows) v.push_back(make(r));
        return v;
    }();
    return all;
}

const ChipData* chip(const std::string& id) {
    for (const auto& c : chips())
        if (c.id == id) return &c;
    return nullptr;
}

} // namespace simc::avr

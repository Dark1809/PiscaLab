// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/ComponentFactory.h"

#include "simc/core/BoxPart.h"
#include "simc/core/Connectors.h"
#include "simc/core/Digital.h"
#include "simc/core/GenericParts.h"

#include <map>
#include "simc/core/Meters.h"
#include "simc/core/Passives.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Sources.h"

namespace simc {

const std::vector<KindInfo>& ComponentFactory::kinds() {
    static const std::vector<KindInfo> k = [] {
    std::vector<KindInfo> k{
        {"resistor", "R", "passives"},  {"capacitor", "C", "passives"},
        {"inductor", "L", "passives"},  {"potentiometer", "RV", "passives"},
        {"joystick", "JS", "switches"},
        {"vdc", "V", "sources"},
        {"vac", "V", "sources"},        {"vpulse", "V", "sources"},
        {"idc", "I", "sources"},        {"ground", "GND", "sources"},
        {"and2", "U", "gates"},         {"and3", "U", "gates"},
        {"and4", "U", "gates"},         {"or2", "U", "gates"},
        {"or3", "U", "gates"},          {"or4", "U", "gates"},
        {"nand2", "U", "gates"},        {"nand3", "U", "gates"},
        {"nand4", "U", "gates"},        {"nor2", "U", "gates"},
        {"nor3", "U", "gates"},         {"nor4", "U", "gates"},
        {"xor2", "U", "gates"},         {"xnor2", "U", "gates"},
        {"not", "U", "gates"},          {"buffer", "U", "gates"},
        {"dff", "U", "flipflops"},      {"jkff", "U", "flipflops"},
        {"tff", "U", "flipflops"},      {"srlatch", "U", "flipflops"},
        {"counter4", "U", "counters"},  {"mux2", "U", "mux"},
        {"clock", "CLK", "digital-io"}, {"lswitch", "SW", "digital-io"},
        {"lled", "LED", "digital-io"},  {"lhex", "DS", "digital-io"},
        {"voltmeter", "VM", "instruments"}, {"ammeter", "AM", "instruments"},
        {"switch", "S", "switches"},    {"button", "S", "switches"},
        {"diode", "D", "semiconductors"}, {"npn", "Q", "semiconductors"},
        {"nmos", "M", "semiconductors"},
        {"iac", "I", "sources"},         {"ipulse", "I", "sources"},
        {"led", "LED", "semiconductors"}, {"zener", "DZ", "semiconductors"},
        {"schottky", "D", "semiconductors"}, {"pnp", "Q", "semiconductors"},
        {"pmos", "M", "semiconductors"}, {"njf", "J", "semiconductors"},
        {"pjf", "J", "semiconductors"},
        {"mcu", "U", "mcus"},             {"subckt", "U", "ics"},
    };
    for (const auto& spec : Connector::specs()) k.push_back({spec.kind, "J", "connectors"});
    for (const auto& spec : LogicBlock::specs()) k.push_back({spec.kind, "U", spec.group});
    for (const auto& spec : GenericPart::specs()) {
        static const std::map<std::string, std::string> group{
            {"scr", "semiconductors"}, {"triac", "semiconductors"}, {"diac", "semiconductors"},
            {"bridge", "semiconductors"}, {"opamp", "ics"}, {"regulator", "ics"},
            {"transformer", "passives"}, {"vterm", "sources"}, {"vgen", "sources"}, {"ecap", "passives"}, {"lamp", "passives"}, {"crystal", "passives"}, {"spdt", "switches"},
            {"motor-dc", "motors"}, {"motor-dcp", "motors"}, {"servo", "motors"}, {"stepper", "motors"},
            {"stepper-uni", "motors"}, {"seg7", "displays"}, {"seg7x4", "displays"}, {"lcd1602", "displays"},
            {"lcd2004", "displays"}, {"lcd1602i2c", "displays"}, {"lcd2004i2c", "displays"}, {"oled12864", "displays"},
            {"oled12864spi", "displays"}, {"tft240x320", "displays"}, {"tft128x160", "displays"}, {"tft240x240", "displays"},
            {"matrix8x8", "displays"}, {"matrix32x8", "displays"},
            {"keypad4x4", "switches"}, {"hcsr04", "sensors"}, {"dht11", "sensors"},
            {"bmp280", "sensors"}, {"mpu6050", "sensors"}, {"bh1750", "sensors"}, {"ds3231", "sensors"}, {"eeprom24c32", "ics"}, {"sdcard", "ics"}};
        const auto g = group.find(spec.kind);
        k.push_back({spec.kind, spec.refPrefix, g == group.end() ? std::string("sources") : g->second});
    }
    return k;
    }();
    return k;
}

const KindInfo* ComponentFactory::info(const std::string& kindId) {
    for (const auto& k : kinds())
        if (k.id == kindId) return &k;
    return nullptr;
}

std::unique_ptr<Component> ComponentFactory::create(const std::string& kindId, const std::string& ref) {
    if (kindId == "resistor") return std::make_unique<Resistor>(ref, 1e3);
    if (kindId == "mcu") return std::make_unique<BoxPart>(ref, atmega328pDefinition());
    if (kindId == "subckt") {
        BoxDefinition d;
        d.behavior = BoxDefinition::Behavior::Subcircuit;
        return std::make_unique<BoxPart>(ref, d);
    }
    if (kindId == "capacitor") return std::make_unique<Capacitor>(ref, 10e-6);
    if (kindId == "inductor") return std::make_unique<Inductor>(ref, 1e-3);
    if (auto block = LogicBlock::make(kindId, ref)) return block;
    if (kindId == "switch") return std::make_unique<AnalogSwitch>(ref, false);
    if (kindId == "button") return std::make_unique<AnalogSwitch>(ref, true);
    if (kindId == "diode") return std::make_unique<Diode>(ref);
    if (kindId == "zener") return std::make_unique<Diode>(ref, Diode::Style::Zener);
    if (kindId == "schottky") return std::make_unique<Diode>(ref, Diode::Style::Schottky);
    if (kindId == "led") return std::make_unique<Diode>(ref, Diode::Style::Led);
    if (kindId == "npn" || kindId == "pnp") return std::make_unique<Bjt>(ref, kindId == "pnp");
    if (kindId == "nmos" || kindId == "pmos") return std::make_unique<Mosfet>(ref, kindId == "pmos");
    if (kindId == "njf" || kindId == "pjf") return std::make_unique<Jfet>(ref, kindId == "pjf");
    if (const auto* spec = Connector::spec(kindId)) return std::make_unique<Connector>(*spec, ref);
    if (const auto* spec = GenericPart::spec(kindId)) return std::make_unique<GenericPart>(*spec, ref);
    if (kindId == "voltmeter") return std::make_unique<Voltmeter>(ref);
    if (kindId == "ammeter") return std::make_unique<Ammeter>(ref);
    if (kindId == "potentiometer") return std::make_unique<Potentiometer>(ref, 10e3, 50.0);
    if (kindId == "joystick") return std::make_unique<Joystick>(ref);
    if (kindId == "vdc") return std::make_unique<VoltageSource>(ref, DcWave{5.0});
    if (kindId == "vac") return std::make_unique<VoltageSource>(ref, SineWave{0.0, 1.0, 60.0});
    if (kindId == "vpulse") {
        PulseWave p{0.0, 5.0, 0.0, 50e-6, 50e-6, 25e-3, 50e-3}; // 0-5 V, 20 Hz, 50 %
        return std::make_unique<VoltageSource>(ref, p);
    }
    if (kindId == "idc") return std::make_unique<CurrentSource>(ref, DcWave{1e-3});
    if (kindId == "iac") return std::make_unique<CurrentSource>(ref, SineWave{0.0, 1e-3, 60.0});
    if (kindId == "ipulse") return std::make_unique<CurrentSource>(ref, PulseWave{0, 1e-3, 0, 50e-6, 50e-6, 25e-3, 50e-3});
    if (kindId == "ground") return std::make_unique<Ground>(ref);
    using F = LogicGate::Function;
    if (kindId == "xor2") return std::make_unique<LogicGate>(ref, F::Xor);
    if (kindId == "xnor2") return std::make_unique<LogicGate>(ref, F::Xnor);
    if (kindId == "not") return std::make_unique<LogicGate>(ref, F::Not);
    if (kindId == "buffer") return std::make_unique<LogicGate>(ref, F::Buffer);
    const std::pair<const char*, F> gates[] = {{"and", F::And}, {"or", F::Or}, {"nand", F::Nand}, {"nor", F::Nor}};
    for (const auto& [id, f] : gates)
        for (int inputs = 2; inputs <= 4; ++inputs)
            if (kindId == id + std::to_string(inputs)) return std::make_unique<LogicGate>(ref, f, inputs);
    using T = FlipFlop::Type;
    if (kindId == "dff") return std::make_unique<FlipFlop>(ref, T::D);
    if (kindId == "jkff") return std::make_unique<FlipFlop>(ref, T::JK);
    if (kindId == "tff") return std::make_unique<FlipFlop>(ref, T::T);
    if (kindId == "srlatch") return std::make_unique<FlipFlop>(ref, T::SR);
    if (kindId == "counter4") return std::make_unique<Counter4>(ref);
    if (kindId == "mux2") return std::make_unique<Mux2>(ref);
    if (kindId == "clock") return std::make_unique<ClockSource>(ref, 1.0);
    if (kindId == "lswitch") return std::make_unique<LogicSwitch>(ref, true);
    if (kindId == "lhex") return std::make_unique<HexDisplay>(ref);
    if (kindId == "lled") return std::make_unique<LogicLed>(ref);
    return nullptr;
}

} // namespace simc

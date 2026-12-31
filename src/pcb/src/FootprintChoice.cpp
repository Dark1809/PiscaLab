// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/FootprintChoice.h"

#include "simc/core/BoxPart.h"
#include "simc/core/Connectors.h"
#include "simc/core/Displays.h"
#include "simc/core/Modules.h"

#include <algorithm>
#include <map>
#include <set>
#include <sstream>

namespace simc::pcb {

namespace {

// "E-B-C" -> {E: 1, B: 2, C: 3}
PinMap byOrder(const std::string& order) {
    PinMap m;
    std::istringstream in(order);
    std::string pin;
    for (int pad = 1; std::getline(in, pin, '-'); ++pad) m[pin] = std::to_string(pad);
    return m;
}

struct Options {
    std::vector<FootprintChoice> list;
    void add(const std::string& footprint, PinMap pins, const std::string& order = {}, const std::string& examples = {}) {
        list.push_back({footprint, std::move(pins), order, examples});
    }
    // Pin order that depends on the part number.
    void ordered(const std::string& footprint, const std::string& order, const std::string& examples = {}) {
        add(footprint, byOrder(order), order, examples);
    }
    void each(std::initializer_list<const char*> footprints, const PinMap& pins) {
        for (const char* f : footprints) add(f, pins);
    }
};

const std::set<std::string> kNothing{"ground", "voltmeter", "clock", "lswitch", "lled", "lhex"};
const std::set<std::string> kPower{"vterm", "vgen"};

void boxChoices(Options& o, const Component& c, const BoxDefinition& def) {
    const int n = int(def.pins.size());
    const bool numbered = isPackageLayout(def);
    PinMap pads;
    int highest = 0;
    // Pins with the same name (the GND pins of a board) are told apart by
    // their number, which is the key in the pin map of a box.
    for (int i = 0; i < n; ++i) {
        const int pad = numbered ? def.pins[i].number : i + 1;
        highest = std::max(highest, pad);
        pads[c.pins()[i].number] = std::to_string(pad);
    }
    const ChipInfo* chip = def.behavior == BoxDefinition::Behavior::Microcontroller ? chipInfo(def.chip) : nullptr;
    if (chip && chip->esp && numbered) {
        // The ground pad under the module goes with its ground pin.
        const auto module = [&](const char* id, const std::string& ground, const std::string& under) {
            pads[ground] = ground + "," + under;
            o.add(id, pads);
        };
        if (def.chip == "esp32" && n == 38) return module("WROOM-32", "1", "39");
        if (def.chip == "esp32s3" && n == 40) return module("WROOM-S3", "1", "41");
        if (def.chip == "esp32c3" && n == 18) return module("WROOM-C3", "9", "19");
    }
    // The flat version of an AVR has its pins in another order.
    const auto flat = [&](const char* id, std::initializer_list<const char*> order) {
        PinMap m;
        for (int i = 0; i < n; ++i) m[c.pins()[i].number] = order.begin()[def.pins[i].number - 1];
        o.add(id, m);
    };
    if (numbered && !isDipLayout(def) && n == 100) return o.add("TQFP-100", pads);
    if (numbered && !isDipLayout(def) && n == 48) return o.add("LQFP-48", pads);
    const std::string count = std::to_string(n);
    if (!numbered && n >= 4 && n % 2 == 0) {
        // A ready-made board on two rows of pins. The distance between the
        // rows changes from maker to maker.
        const int left = int(std::count_if(def.pins.begin(), def.pins.end(), [](const BoxPinDef& p) { return p.side == 'L'; }));
        const int right = int(std::count_if(def.pins.begin(), def.pins.end(), [](const BoxPinDef& p) { return p.side == 'R'; }));
        if (left == right && left + right == n) {
            std::vector<const char*> widths{"25.4", "22.86", "17.78", "15.24"};
            if (n == 16) widths = {"15.24", "17.78", "22.86", "25.4"};
            if (def.chip.rfind("stm32", 0) == 0) widths = {"15.24", "17.78", "22.86", "25.4"};
            for (const char* w : widths) o.add("MODULE-" + count + "-" + w, pads);
        }
    }
    if (n >= 4 && highest % 2 == 0 && highest <= 64 && (numbered ? isDipLayout(def) : !chip)) {
        o.add("DIP-" + std::to_string(highest), pads);
        if (highest <= 40) o.add("DIP-" + std::to_string(highest) + "S", pads);
        if (!chip && highest >= 24 && highest <= 28) o.add("DIP-" + std::to_string(highest) + "W", pads);
        // A chip we know keeps its own package; one of the user may be SMD.
        if (!chip && highest <= 16) o.add("SOIC-" + std::to_string(highest), pads);
        if (!chip && highest > 16 && highest <= 28) o.add("SOIC-" + std::to_string(highest) + "W", pads);
        if (def.chip == "attiny85") o.add("SOIC-8W", pads);
        if (def.chip == "attiny84") o.add("SOIC-14", pads);
        if (def.chip == "attiny2313") o.add("SOIC-20W", pads);
        if (n == 28 && highest == 28 && (def.chip == "atmega8" || def.chip == "atmega88p" || def.chip == "atmega168p" || def.chip == "atmega328" || def.chip == "atmega328p"))
            flat("TQFP-32", {"29", "30", "31", "32", "1", "2", "4,6", "3,5", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "20", "21", "23", "24", "25", "26", "27", "28"});
        if (n == 40 && highest == 40 && (def.chip == "atmega16" || def.chip == "atmega32" || def.chip == "atmega644p" || def.chip == "atmega1284p"))
            flat("TQFP-44", {"40", "41", "42", "43", "44", "1", "2", "3", "4", "5,17,38", "6,18", "7", "8", "9", "10", "11", "12", "13", "14", "15",
                             "16", "19", "20", "21", "22", "23", "24", "25", "26", "27", "28,39", "29", "30", "31", "32", "33", "34", "35", "36", "37"});
    }
    if (!chip && n <= 40) o.add("HEADER-" + count, pads);
    if (!chip && n >= 2 && n <= 12) o.add("TERMINAL-" + count, pads);
}

std::vector<FootprintChoice> build(const Component& c) {
    Options o;
    const std::string kind = c.kindId();
    const PinMap two{{"1", "1"}, {"2", "2"}}, polar{{"+", "1"}, {"-", "2"}}, diode{{"K", "1"}, {"A", "2"}};
    if (const BoxDefinition* def = c.boxDefinition()) {
        boxChoices(o, c, *def);
    } else if (kind == "resistor") {
        o.add("R-AXIAL", two, {}, "1/4 W");
        o.add("R-AXIAL-S", two, {}, "1/8 W");
        o.add("R-AXIAL-L", two, {}, "1 W");
        o.add("R-POWER", two, {}, "5 W");
        o.each({"R-2512", "R-1206", "R-0805", "R-0603"}, two);
    } else if (kind == "capacitor") {
        o.each({"C-DISC", "C-FILM", "C-MLCC", "C-DISC-L", "R-1206", "R-0805", "R-0603"}, two);
        o.each({"CP-5", "CP-6.3"}, two);
    } else if (kind == "ecap") {
        o.each({"CP-5", "CP-6.3", "CP-8", "CP-10", "CP-13", "CP-16", "CP-SMD-6.3", "CP-SMD-10", "TANT-5", "TANT-A", "TANT-B"}, polar);
    } else if (kind == "crystal") {
        o.each({"HC49-S", "HC49"}, two);
    } else if (kind == "inductor") {
        o.each({"L-RADIAL", "R-AXIAL", "L-TOROID", "L-SMD-7", "L-SMD-12", "R-1206"}, two);
    } else if (kind == "diode") {
        o.add("DO-41", diode, {}, "1N4007");
        o.add("DO-35", diode, {}, "1N4148");
        o.add("DO-201", diode, {}, "1N5408");
        o.add("SMA", diode, {}, "M7");
        o.add("SMB", diode, {}, "S2M");
        o.add("SOD-123", diode, {}, "1N4148W");
        o.add("MINIMELF", diode, {}, "LL4148");
    } else if (kind == "zener") {
        o.add("DO-35", diode, {}, "BZX55C");
        o.add("DO-41", diode, {}, "1N4733A");
        o.add("SMA", diode, {}, "1SMA47xx");
        o.add("SOD-123", diode, {}, "MMSZ52xx");
        o.add("MINIMELF", diode, {}, "ZMM");
    } else if (kind == "schottky") {
        o.add("DO-41", diode, {}, "1N5819");
        o.add("DO-201", diode, {}, "1N5822");
        o.add("SMA", diode, {}, "SS14");
        o.add("SMB", diode, {}, "SS24");
        o.add("SOD-123", diode, {}, "MBR0540");
    } else if (kind == "led") {
        o.each({"LED-5", "LED-3", "LED-8", "LED-10", "LED-RECT", "LED-0805", "LED-1206", "LED-3020"}, diode);
    } else if (kind == "diac") {
        o.each({"DO-35", "MINIMELF"}, two);
    } else if (kind == "npn") {
        o.ordered("TO-92", "E-B-C", "2N3904, 2N4401, PN2222A");
        o.ordered("TO-92", "C-B-E", "BC547, BC337");
        o.ordered("TO-92", "E-C-B", "2SC1815");
        o.ordered("TO-220", "B-C-E", "TIP31, TIP41, TIP120");
        o.ordered("TO-220-H", "B-C-E", "TIP31, TIP41, TIP120");
        o.ordered("TO-126", "E-C-B", "BD135, BD139");
        o.ordered("TO-247", "B-C-E", "TIP35C");
        o.ordered("TO-3", "B-E-C", "2N3055");
        o.ordered("SOT-23", "B-E-C", "MMBT3904, BC847");
        o.ordered("SOT-223", "B-C-E", "BCP56");
        o.ordered("TO-252", "B-C-E", "MJD31C");
    } else if (kind == "pnp") {
        o.ordered("TO-92", "E-B-C", "2N3906, 2N4403");
        o.ordered("TO-92", "C-B-E", "BC557, BC327");
        o.ordered("TO-92", "E-C-B", "2SA1015");
        o.ordered("TO-220", "B-C-E", "TIP32, TIP42, TIP125");
        o.ordered("TO-220-H", "B-C-E", "TIP32, TIP42, TIP125");
        o.ordered("TO-126", "E-C-B", "BD136, BD140");
        o.ordered("TO-247", "B-C-E", "TIP36C");
        o.ordered("TO-3", "B-E-C", "MJ2955");
        o.ordered("SOT-23", "B-E-C", "MMBT3906, BC857");
        o.ordered("SOT-223", "B-C-E", "BCP53");
        o.ordered("TO-252", "B-C-E", "MJD32C");
    } else if (kind == "nmos") {
        o.ordered("TO-220", "G-D-S", "IRF540N, IRLZ44N");
        o.ordered("TO-220-H", "G-D-S", "IRF540N, IRLZ44N");
        o.ordered("TO-247", "G-D-S", "IRFP250N, IRFP460");
        o.ordered("TO-92", "S-G-D", "2N7000");
        o.ordered("TO-92", "D-G-S", "BS170");
        o.ordered("SOT-23", "G-S-D", "2N7002, AO3400");
        o.ordered("SOT-223", "G-D-S", "IRLL014N");
        o.ordered("TO-252", "G-D-S", "IRLR024N");
        o.ordered("TO-263", "G-D-S", "IRF540NS");
    } else if (kind == "pmos") {
        o.ordered("TO-220", "G-D-S", "IRF9540N");
        o.ordered("TO-220-H", "G-D-S", "IRF9540N");
        o.ordered("TO-247", "G-D-S", "IRFP9240");
        o.ordered("TO-92", "S-G-D");
        o.ordered("TO-92", "D-G-S");
        o.ordered("SOT-23", "G-S-D", "AO3401");
        o.ordered("TO-252", "G-D-S", "IRFR9024N");
        o.ordered("TO-263", "G-D-S", "IRF9540NS");
    } else if (kind == "njf" || kind == "pjf") {
        o.ordered("TO-92", "D-S-G", kind == "njf" ? "2N5457, J113" : "");
        o.ordered("TO-92", "D-G-S");
        o.ordered("SOT-23", "D-S-G");
    } else if (kind == "scr") {
        o.ordered("TO-220", "K-A-G", "TIC106, BT151");
        o.ordered("TO-220-H", "K-A-G", "TIC106, BT151");
        o.ordered("TO-126", "K-A-G", "C106");
        o.ordered("TO-92", "K-G-A", "MCR100");
        o.ordered("TO-92", "A-G-K", "BT169");
    } else if (kind == "triac") {
        o.ordered("TO-220", "MT1-MT2-G", "BT136, BT139, TIC226");
        o.ordered("TO-220-H", "MT1-MT2-G", "BT136, BT139, TIC226");
        o.ordered("TO-92", "MT1-G-MT2", "MAC97");
        o.ordered("SOT-223", "MT1-MT2-G", "Z0103MN");
    } else if (kind == "bridge") {
        const PinMap row{{"+", "1"}, {"AC1", "2"}, {"AC2", "3"}, {"-", "4"}};
        o.add("KBP", row, {}, "KBP206, 2KBP");
        o.add("GBU", row, {}, "GBU4J, GBU8J");
        o.add("BR-ROUND", {{"+", "1"}, {"AC1", "2"}, {"-", "3"}, {"AC2", "4"}}, {}, "W04M, 2W10");
        o.add("BR-DIP", {{"+", "1"}, {"-", "2"}, {"AC1", "3"}, {"AC2", "4"}}, {}, "DB107, DF04M");
    } else if (kind == "opamp") {
        const PinMap single{{"-", "2"}, {"+", "3"}, {"V-", "4"}, {"OUT", "6"}, {"V+", "7"}};
        o.add("DIP-8", single, {}, "TL071, LM741");
        o.add("DIP-8S", single, {}, "TL071, LM741");
        o.add("SOIC-8", single, {}, "TL071, LM741");
        o.add("SOT-23-5", {{"OUT", "1"}, {"V-", "2"}, {"+", "3"}, {"-", "4"}, {"V+", "5"}}, {}, "MCP6001");
        o.add("SOT-23-5", {{"+", "1"}, {"V-", "2"}, {"-", "3"}, {"OUT", "4"}, {"V+", "5"}}, {}, "LMV321");
    } else if (kind == "regulator") {
        // 78xx parts start at 5 V; the 3.3 V ones have another pin order.
        const bool low = c.parameter("vout").value_or(5.0) < 4.5;
        if (low) o.ordered("TO-220", "GND-OUT-IN", "LD1117V33, LM1117T");
        else o.ordered("TO-220", "IN-GND-OUT", "7805, 7812");
        o.ordered("SOT-223", "GND-OUT-IN", "AMS1117, LD1117");
        o.ordered("TO-92", low ? "GND-IN-OUT" : "OUT-GND-IN", low ? "MCP1700" : "78L05, 78L12");
        if (low) o.ordered("TO-220", "IN-GND-OUT");
        else o.ordered("TO-220", "GND-OUT-IN", "LM1117T");
        o.ordered("TO-220-H", low ? "GND-OUT-IN" : "IN-GND-OUT", low ? "LD1117V33, LM1117T" : "7805, 7812");
        o.ordered("TO-252", low ? "GND-OUT-IN" : "IN-GND-OUT", low ? "LD1117DT33" : "78M05");
        if (!low) o.ordered("TO-263", "IN-GND-OUT", "L7805CD2T");
        o.ordered("SOT-89", low ? "GND-IN-OUT" : "OUT-GND-IN", low ? "HT7333" : "78L05");
    } else if (kind == "button") {
        o.each({"BUTTON-6", "BUTTON-6L", "BUTTON-12", "BUTTON-SMD", "HEADER-2", "TERMINAL-2"}, two);
    } else if (kind == "switch") {
        o.each({"SLIDE", "TOGGLE", "SWITCH-DIP", "HEADER-2", "TERMINAL-2"}, two);
    } else if (kind == "spdt") {
        const PinMap m{{"A", "1"}, {"C", "2"}, {"B", "3"}};
        o.each({"SLIDE", "TOGGLE", "HEADER-3", "TERMINAL-3"}, m);
    } else if (kind == "potentiometer") {
        o.each({"POT-16", "POT-16H", "POT-9", "POT-SLIDE", "POT-3296", "TRIM-3386", "TRIM-6", "HEADER-3"}, {{"1", "1"}, {"W", "2"}, {"3", "3"}});
    } else if (kind == "servo") {
        // The plug of the servo: ground, supply, signal.
        o.each({"HEADER-3"}, {{"GND", "1"}, {"V+", "2"}, {"SIG", "3"}});
    } else if (kind == "seg7" || kind == "seg7x4") {
        const Footprint f = *makeFootprint(kind == "seg7" ? "SEG7" : "SEG7X4");
        o.add(f.id, pinsInOrder(c, f));
    } else if (kind == "conn-dc") {
        o.add("JACK-DC", {{"+", "1"}, {"-", "2"}, {"SW", "3"}});
        o.each({"TERMINAL-2", "HEADER-2", "JST-XH-2"}, polar);
    } else if (kind == "conn-usbc") {
        o.add("USB-C", {{"VBUS", "A9,B9"}, {"GND", "A12,B12,SH"}, {"CC1", "A5"}, {"CC2", "B5"}});
    } else if (kind == "conn-audio") {
        o.each({"JACK-P2"}, {{"T", "T"}, {"R", "R"}, {"S", "S"}});
        o.each({"HEADER-3", "TERMINAL-3"}, {{"T", "1"}, {"R", "2"}, {"S", "3"}});
    } else if (Connector::spec(kind)) {
        // The kind in the drawing first, then what fits in its place.
        static const std::map<std::string, std::vector<const char*>> families{
            {"conn-header", {"HEADER-", "HEADERA-", "SOCKET-", "JST-XH-", "TERMINAL-"}}, {"conn-socket", {"SOCKET-", "HEADER-"}},
            {"conn-header2", {"HEADER2-", "SOCKET2-"}}, {"conn-socket2", {"SOCKET2-", "HEADER2-"}}, {"conn-icsp", {"HEADER2-", "SOCKET2-"}},
            {"conn-screw", {"TERMINAL-", "TERMINAL35-", "HEADER-"}}, {"conn-jst", {"JST-XH-", "JST-PH-", "HEADER-"}}};
        PinMap pins;
        for (const auto& pin : c.pins()) pins[pin.name] = pin.number;
        for (const char* family : families.at(kind))
            if (const std::string id = family + std::to_string(c.pinCount()); makeFootprint(id)) o.add(id, pins);
    } else if (boardRole(c) == BoardRole::Mounted) {
        // Outside the board, on wires: sources, motors, lamps, displays.
        const int n = c.pinCount();
        const std::string count = std::to_string(n);
        const bool plug = c.kindId().rfind("lcd", 0) == 0 || isSmartDisplayKind(kind) || kind == "joystick" || kind == "keypad4x4" || kind == "hcsr04" || kind == "dht11" || isBusModuleKind(kind) || isSdCardKind(kind) || kind == "ammeter" ||
                          kind.rfind("stepper", 0) == 0;
        std::vector<std::string> ids{"TERMINAL-" + count, "HEADER-" + count};
        if (plug) std::swap(ids[0], ids[1]);
        for (const auto& id : ids)
            if (const auto f = makeFootprint(id)) o.add(id, pinsInOrder(c, *f));
        for (const std::string& id : {"HEADERA-" + count, "SOCKET-" + count, "JST-XH-" + count, "TERMINAL35-" + count}) {
            if (id[0] == 'T' && plug) continue;
            if (id[0] == 'J' && (kind == "vdc" || kind == "battery")) continue; // below, with its polarity
            if (const auto f = makeFootprint(id)) o.add(id, pinsInOrder(c, *f));
        }
        if (kind == "transformer") o.add("TRAFO-EI30", {{"P1", "1"}, {"P2", "5"}, {"S1", "9"}, {"S2", "7"}});
        if (kind == "vdc") o.each({"JACK-DC", "JST-XH-2"}, polar);
        if (kind == "battery") o.each({"JST-PH-2", "JST-XH-2", "JACK-DC", "BAT-2032", "BAT-AAA", "BAT-18650"}, polar);
    }
    return o.list;
}

} // namespace

BoardRole boardRole(const Component& c) {
    const std::string kind = c.kindId();
    if (kNothing.count(kind)) return BoardRole::Nothing;
    if (kPower.count(kind)) return BoardRole::Power;
    if (c.isDigital() && !c.boxDefinition()) return BoardRole::Ideal;
    return BoardRole::Mounted;
}

PinMap pinsInOrder(const Component& c, const Footprint& f) {
    PinMap m;
    const auto pads = f.padNumbers();
    if (c.boxDefinition()) {
        // The number of the pin is the number of the pad, when they agree.
        for (const auto& pin : c.pins())
            if (std::find(pads.begin(), pads.end(), pin.number) != pads.end()) m[pin.number] = pin.number;
        if (int(m.size()) == c.pinCount()) return m;
        m.clear();
    }
    for (int i = 0; i < c.pinCount() && i < int(pads.size()); ++i)
        m[c.boxDefinition() ? c.pins()[i].number : c.pins()[i].name] = pads[i];
    return m;
}

std::vector<FootprintChoice> footprintChoices(const Component& c) {
    if (boardRole(c) != BoardRole::Mounted) return {};
    return build(c);
}

} // namespace simc::pcb

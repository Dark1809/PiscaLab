// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Modules.h"

namespace simc {
namespace {

// Contact of a membrane key: conductive ink, not metal.
const char* const kKeyOhms = "100";

std::string p(int pin) { return "p" + std::to_string(pin); }

// Without the co-simulation: keys that stay as they are.
std::string keypadBody(const GenericPart::Values& v) {
    std::string out;
    const auto keys = unsigned(v[0]);
    for (int i = 0; i < 16; ++i)
        out += "Rk" + std::to_string(i) + " " + p(1 + i / 4) + " " + p(5 + i % 4) + " " + (keys >> i & 1 ? kKeyOhms : "1e9") + "\n";
    for (int pin = 1; pin <= 8; ++pin) out += "Rl" + std::to_string(pin) + " " + p(pin) + " 0 1e9\n";
    return out;
}

// About 15 mA at 5 V, the working current of the datasheet. TRIG without a
// wire stays low.
std::string ultrasonicBody(const GenericPart::Values&) {
    return "Rs p1 p4 330\nRt p2 p4 100k\nRe p3 p4 1meg\nRlg p4 0 1e9\nRlv p1 0 1e9\n";
}

// Standby current of the datasheet (0.1 mA), and the pull-up resistor of the
// data wire, which the modules with three pins carry on their board.
std::string dhtBody(const GenericPart::Values&) {
    return "Rs p1 p3 47k\nRp p2 p1 4.7k\nRlg p3 0 1e9\nRlv p1 0 1e9\n";
}

// A module of the bus: what it draws, and the pull-up resistors that these
// boards bring.
GenericPart::Spec busModule(const char* kind, const char* prefix, const char* ohms, std::vector<GenericPart::Param> params,
                            std::vector<std::string> live, std::vector<std::string> addresses) {
    params.push_back({"address", "", 0.0, 0.0, double(addresses.size() - 1), addresses});
    const std::string supply = std::string("Rs p1 p2 ") + ohms + "\n";
    GenericPart::Spec s{kind, prefix, {"VCC", "GND", "SCL", "SDA"}, std::move(params), nullptr, [supply](const GenericPart::Values&) {
                            return supply + "Rc p3 p1 4.7k\nRd p4 p1 4.7k\nRlg p2 0 1e9\nRlv p1 0 1e9\n";
                        }};
    s.live = std::move(live);
    return s;
}

} // namespace

bool isBusModuleKind(const std::string& kind) {
    return kind == "bmp280" || kind == "mpu6050" || kind == "bh1750" || kind == "ds3231" || kind == "eeprom24c32";
}

bool isSdCardKind(const std::string& kind) { return kind == "sdcard"; }

bool isKeypadKind(const std::string& kind) { return kind == "keypad4x4"; }
bool isSensorKind(const std::string& kind) { return kind == "hcsr04" || kind == "dht11"; }

const std::vector<std::string>& keypadLabels() {
    static const std::vector<std::string> labels{"1", "2", "3", "A", "4", "5", "6", "B", "7", "8", "9", "C", "*", "0", "#", "D"};
    return labels;
}

std::string sensorOutput(const std::string& liveSource) { return liveSource + "_out"; }

std::vector<GenericPart::Spec> moduleSpecs() {
    std::vector<GenericPart::Spec> s;
    s.push_back({"keypad4x4", "KP", {"R1", "R2", "R3", "R4", "C1", "C2", "C3", "C4"}, {{"keys", "", 0.0, 0.0, 65535.0}}, nullptr, keypadBody});
    s.back().live = {"keys"};
    // A program that reads fewer keys leaves lines open.
    s.back().optionalPins = s.back().pins;
    s.push_back({"hcsr04", "US", {"VCC", "TRIG", "ECHO", "GND"}, {{"distance", "cm", 20.0, 2.0, 410.0}}, nullptr, ultrasonicBody});
    s.back().live = {"distance"};
    s.push_back({"dht11", "DHT", {"VCC", "DATA", "GND"},
                 {{"celsius", "°C", 25.0, 0.0, 50.0}, {"humidity", "%", 60.0, 20.0, 90.0}}, nullptr, dhtBody});
    s.back().live = {"celsius", "humidity"};
    const GenericPart::Param ambient{"ambient", "°C", 25.0, -40.0, 85.0};
    s.push_back(busModule("bmp280", "BMP", "1meg", {ambient, {"pressure", "hPa", 1013.0, 300.0, 1100.0}}, {"ambient", "pressure"}, {"0x76", "0x77"}));
    // 3.9 mA at 3.3 V.
    s.push_back(busModule("mpu6050", "MPU", "850", {{"roll", "°", 0.0, -90.0, 90.0}, {"pitch", "°", 0.0, -90.0, 90.0}, ambient}, {"roll", "pitch"},
                          {"0x68", "0x69"}));
    // 0.12 mA at 3 V.
    s.push_back(busModule("bh1750", "LUX", "25k", {{"lux", "lx", 200.0, 0.0, 50000.0}}, {"lux"}, {"0x23", "0x5C"}));
    s.push_back(busModule("ds3231", "RTC", "33k", {ambient}, {}, {"0x68"}));
    s.push_back(busModule("eeprom24c32", "EE", "1meg", {}, {}, {"0x50", "0x51", "0x52", "0x53", "0x54", "0x55", "0x56", "0x57"}));
    // What the regulator and a card at rest take, and the resistors of the board
    // on the signal wires.
    s.push_back({"sdcard", "SD", {"GND", "VCC", "MISO", "MOSI", "SCK", "CS"}, {}, nullptr, [](const GenericPart::Values&) {
                     return std::string("Rs p2 p1 1k\nRo p3 p2 10k\nRi p4 p2 10k\nRk p5 p2 10k\nRc p6 p2 10k\nRlg p1 0 1e9\nRlv p2 0 1e9\n");
                 }});
    return s;
}

std::string liveModuleLines(const std::string& kind, const std::string& name, const std::vector<std::string>& nodes,
                            const std::string& liveSource) {
    const std::string c = liveSource.substr(1);
    std::string out;
    if (isKeypadKind(kind)) {
        for (int i = 0; i < 16; ++i) {
            const std::string source = Component::liveSourceName(liveSource, std::size_t(i)), n = source.substr(1);
            out += "\n" + source + " " + n + " 0 external\nS" + n + " " + nodes[size_t(i / 4)] + " " + nodes[size_t(4 + i % 4)] + " " + n +
                   " 0 " + c + "_sw";
        }
        for (size_t i = 0; i < nodes.size(); ++i) out += "\nR" + c + "_" + std::to_string(i) + " " + nodes[i] + " 0 1e9";
        return out + "\n.model " + c + "_sw sw(vt=0.5 vh=0.1 ron=" + kKeyOhms + " roff=1e9)";
    }
    const std::string v = "V(" + c + "_out)";
    out = "\n" + sensorOutput(liveSource) + " " + c + "_out 0 external\nB" + name + "o ";
    const auto across = [&](int a, int b) { return "(V(" + nodes[size_t(a)] + ")-V(" + nodes[size_t(b)] + "))"; };
    // ECHO: driven to the supply or to ground, through 100 ohms.
    if (kind == "hcsr04") return out + nodes[2] + " " + nodes[3] + " I=(" + across(2, 3) + "-" + v + "*" + across(0, 3) + ")*0.01";
    // DATA: the sensor only pulls it down (open drain).
    return out + nodes[1] + " " + nodes[2] + " I=" + across(1, 2) + "*(1e-9+0.02*" + v + ")";
}

} // namespace simc

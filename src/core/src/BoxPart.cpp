// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/BoxPart.h"
#include "simc/core/AvrClock.h"
#include "simc/core/Netlist.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
#include <sstream>

namespace simc {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool isPower(const std::string& t) { return t == "VCC" || t == "GND" || t == "AVCC" || t == "VIN" || t == "3V3"; }

struct PinRow {
    int number;
    const char* name;
    const char* function;
    const char* target; // nullptr = same as name
};

std::vector<std::string> ports(const std::string& letters, int bits = 8) {
    std::vector<std::string> v;
    for (char c : letters)
        for (int b = 0; b < bits; ++b) v.push_back(std::string("P") + c + std::to_string(b));
    return v;
}

// DIP: pins 1..N/2 down the left side, N..N/2+1 down the right side, as
// the chip is seen from above.
std::vector<BoxPinDef> dip(std::vector<PinRow> rows) {
    const int n = int(rows.size());
    std::sort(rows.begin(), rows.end(), [](const PinRow& a, const PinRow& b) { return a.number < b.number; });
    std::vector<BoxPinDef> out;
    auto put = [&](const PinRow& r, char side) {
        out.push_back({r.name, r.function, r.target ? r.target : r.name, side, r.number});
    };
    for (int i = 0; i < n / 2; ++i) put(rows[i], 'L');
    for (int i = n - 1; i >= n / 2; --i) put(rows[i], 'R');
    return out;
}

// QFP: counter-clockwise from pin 1 at the top of the left side.
std::vector<BoxPinDef> qfp(std::vector<PinRow> rows) {
    const int n = int(rows.size()), q = n / 4;
    std::sort(rows.begin(), rows.end(), [](const PinRow& a, const PinRow& b) { return a.number < b.number; });
    std::vector<BoxPinDef> out;
    auto put = [&](const PinRow& r, char side) {
        out.push_back({r.name, r.function, r.target ? r.target : r.name, side, r.number});
    };
    for (int i = 0; i < q; ++i) put(rows[i], 'L');              // 1..25, top to bottom
    for (int i = q; i < 2 * q; ++i) put(rows[i], 'B');          // 26..50, left to right
    for (int i = 3 * q - 1; i >= 2 * q; --i) put(rows[i], 'R'); // 75..51, top to bottom
    for (int i = n - 1; i >= 3 * q; --i) put(rows[i], 'T');     // 100..76, left to right
    return out;
}

// ATmega48/88/168/328 family and ATmega8: the same PDIP-28 pinout.
std::vector<PinRow> mega28(bool mega8) {
    return {{1, "RESET", "PC6 · reset (ativo em 0)", nullptr},
            {2, "PD0", "RXD (serial)", nullptr},
            {3, "PD1", "TXD (serial)", nullptr},
            {4, "PD2", "INT0", nullptr},
            {5, "PD3", mega8 ? "INT1" : "INT1 · OC2B (PWM)", nullptr},
            {6, "PD4", "T0 · XCK", nullptr},
            {7, "VCC", "alimentação", nullptr},
            {8, "GND", "terra", nullptr},
            {9, "XTAL1", "PB6 · cristal (veja Fonte do clock)", nullptr},
            {10, "XTAL2", "PB7 · cristal", nullptr},
            {11, "PD5", mega8 ? "T1" : "T1 · OC0B (PWM)", nullptr},
            {12, "PD6", mega8 ? "AIN0" : "AIN0 · OC0A (PWM)", nullptr},
            {13, "PD7", "AIN1", nullptr},
            {14, "PB0", "ICP1", nullptr},
            {15, "PB1", "OC1A (PWM)", nullptr},
            {16, "PB2", "SS · OC1B (PWM)", nullptr},
            {17, "PB3", mega8 ? "MOSI · OC2 (PWM)" : "MOSI · OC2A (PWM)", nullptr},
            {18, "PB4", "MISO", nullptr},
            {19, "PB5", "SCK", nullptr},
            {20, "AVCC", "alimentação do ADC", nullptr},
            {21, "AREF", "referência do ADC", nullptr},
            {22, mega8 ? "AGND" : "GND", "terra", "GND"},
            {23, "PC0", "ADC0", nullptr},
            {24, "PC1", "ADC1", nullptr},
            {25, "PC2", "ADC2", nullptr},
            {26, "PC3", "ADC3", nullptr},
            {27, "PC4", "ADC4 · SDA", nullptr},
            {28, "PC5", "ADC5 · SCL", nullptr}};
}

// ATmega16/32/164/324/644/1284: the same PDIP-40 pinout.
std::vector<PinRow> mega40() {
    return {{1, "PB0", "XCK0 · T0", nullptr},   {2, "PB1", "T1", nullptr},
            {3, "PB2", "INT2 · AIN0", nullptr}, {4, "PB3", "OC0A (PWM) · AIN1", nullptr},
            {5, "PB4", "SS · OC0B (PWM)", nullptr}, {6, "PB5", "MOSI", nullptr},
            {7, "PB6", "MISO", nullptr},        {8, "PB7", "SCK", nullptr},
            {9, "RESET", "reset (ativo em 0)", nullptr}, {10, "VCC", "alimentação", nullptr},
            {11, "GND", "terra", nullptr},      {12, "XTAL2", "cristal", nullptr},
            {13, "XTAL1", "cristal (veja Fonte do clock)", nullptr},
            {14, "PD0", "RXD0 (serial)", nullptr}, {15, "PD1", "TXD0 (serial)", nullptr},
            {16, "PD2", "INT0", nullptr},       {17, "PD3", "INT1", nullptr},
            {18, "PD4", "OC1B (PWM)", nullptr}, {19, "PD5", "OC1A (PWM)", nullptr},
            {20, "PD6", "ICP1", nullptr},       {21, "PD7", "OC2 (PWM)", nullptr},
            {22, "PC0", "SCL", nullptr},        {23, "PC1", "SDA", nullptr},
            {24, "PC2", "TCK", nullptr},        {25, "PC3", "TMS", nullptr},
            {26, "PC4", "TDO", nullptr},        {27, "PC5", "TDI", nullptr},
            {28, "PC6", "TOSC1", nullptr},      {29, "PC7", "TOSC2", nullptr},
            {30, "AVCC", "alimentação do ADC", nullptr}, {31, "GND", "terra", nullptr},
            {32, "AREF", "referência do ADC", nullptr},
            {33, "PA7", "ADC7", nullptr},       {34, "PA6", "ADC6", nullptr},
            {35, "PA5", "ADC5", nullptr},       {36, "PA4", "ADC4", nullptr},
            {37, "PA3", "ADC3", nullptr},       {38, "PA2", "ADC2", nullptr},
            {39, "PA1", "ADC1", nullptr},       {40, "PA0", "ADC0", nullptr}};
}

std::vector<PinRow> tiny85() {
    // PB3/PB4 are I/O with the internal oscillator (the usual setting).
    return {{1, "RESET", "PB5 · reset (ativo em 0) · ADC0", nullptr},
            {2, "PB3", "ADC3 · XTAL1", nullptr},
            {3, "PB4", "ADC2 · XTAL2 · OC1B (PWM)", nullptr},
            {4, "GND", "terra", nullptr},
            {5, "PB0", "MOSI · SDA · OC0A (PWM) · AREF", nullptr},
            {6, "PB1", "MISO · OC0B · OC1A (PWM)", nullptr},
            {7, "PB2", "SCK · SCL · ADC1 · INT0", nullptr},
            {8, "VCC", "alimentação", nullptr}};
}

std::vector<PinRow> tiny84() {
    return {{1, "VCC", "alimentação", nullptr},
            {2, "PB0", "XTAL1", nullptr},
            {3, "PB1", "XTAL2", nullptr},
            {4, "RESET", "PB3 · reset (ativo em 0)", nullptr},
            {5, "PB2", "INT0 · OC0A (PWM)", nullptr},
            {6, "PA7", "ADC7 · OC0B (PWM)", nullptr},
            {7, "PA6", "ADC6 · MOSI · SDA · OC1A (PWM)", nullptr},
            {8, "PA5", "ADC5 · MISO · OC1B (PWM)", nullptr},
            {9, "PA4", "ADC4 · SCK · SCL", nullptr},
            {10, "PA3", "ADC3", nullptr},
            {11, "PA2", "ADC2 · AIN1", nullptr},
            {12, "PA1", "ADC1 · AIN0", nullptr},
            {13, "PA0", "ADC0 · AREF", nullptr},
            {14, "GND", "terra", nullptr}};
}

std::vector<PinRow> tiny2313() {
    return {{1, "RESET", "PA2 · reset (ativo em 0)", nullptr},
            {2, "PD0", "RXD (serial)", nullptr},
            {3, "PD1", "TXD (serial)", nullptr},
            {4, "PA1", "XTAL2", nullptr},
            {5, "PA0", "XTAL1", nullptr},
            {6, "PD2", "INT0", nullptr},
            {7, "PD3", "INT1", nullptr},
            {8, "PD4", "T0", nullptr},
            {9, "PD5", "T1 · OC0B (PWM)", nullptr},
            {10, "GND", "terra", nullptr},
            {11, "PD6", "ICP", nullptr},
            {12, "PB0", "AIN0", nullptr},
            {13, "PB1", "AIN1", nullptr},
            {14, "PB2", "OC0A (PWM)", nullptr},
            {15, "PB3", "OC1A (PWM)", nullptr},
            {16, "PB4", "OC1B (PWM)", nullptr},
            {17, "PB5", "MOSI · SDA", nullptr},
            {18, "PB6", "MISO", nullptr},
            {19, "PB7", "SCK · SCL", nullptr},
            {20, "VCC", "alimentação", nullptr}};
}

std::vector<PinRow> mega2560() {
    std::vector<PinRow> r{{1, "PG5", "OC0B (PWM)", nullptr},   {2, "PE0", "RXD0 (serial)", nullptr},
                          {3, "PE1", "TXD0 (serial)", nullptr}, {4, "PE2", "XCK0", nullptr},
                          {5, "PE3", "OC3A (PWM)", nullptr},    {6, "PE4", "OC3B (PWM) · INT4", nullptr},
                          {7, "PE5", "OC3C (PWM) · INT5", nullptr}, {8, "PE6", "INT6", nullptr},
                          {9, "PE7", "INT7", nullptr},          {10, "VCC", "alimentação", nullptr},
                          {11, "GND", "terra", nullptr},        {12, "PH0", "RXD2", nullptr},
                          {13, "PH1", "TXD2", nullptr},         {14, "PH2", "XCK2", nullptr},
                          {15, "PH3", "OC4A (PWM)", nullptr},   {16, "PH4", "OC4B (PWM)", nullptr},
                          {17, "PH5", "OC4C (PWM)", nullptr},   {18, "PH6", "OC2B (PWM)", nullptr},
                          {19, "PB0", "SS", nullptr},           {20, "PB1", "SCK", nullptr},
                          {21, "PB2", "MOSI", nullptr},         {22, "PB3", "MISO", nullptr},
                          {23, "PB4", "OC2A (PWM)", nullptr},   {24, "PB5", "OC1A (PWM)", nullptr},
                          {25, "PB6", "OC1B (PWM)", nullptr},   {26, "PB7", "OC0A · OC1C (PWM)", nullptr},
                          {27, "PH7", "T4", nullptr},           {28, "PG3", "TOSC2", nullptr},
                          {29, "PG4", "TOSC1", nullptr},        {30, "RESET", "reset (ativo em 0)", nullptr},
                          {31, "VCC", "alimentação", nullptr},  {32, "GND", "terra", nullptr},
                          {33, "XTAL2", "cristal", nullptr},
                          {34, "XTAL1", "cristal (veja Fonte do clock)", nullptr},
                          {43, "PD0", "SCL · INT0", nullptr},   {44, "PD1", "SDA · INT1", nullptr},
                          {45, "PD2", "RXD1 · INT2", nullptr},  {46, "PD3", "TXD1 · INT3", nullptr},
                          {47, "PD4", "ICP1", nullptr},         {48, "PD5", "XCK1", nullptr},
                          {49, "PD6", "T1", nullptr},           {50, "PD7", "T0", nullptr},
                          {51, "PG0", "WR", nullptr},           {52, "PG1", "RD", nullptr},
                          {61, "VCC", "alimentação", nullptr},  {62, "GND", "terra", nullptr},
                          {63, "PJ0", "RXD3", nullptr},         {64, "PJ1", "TXD3", nullptr},
                          {70, "PG2", "ALE", nullptr},          {79, "PJ7", "", nullptr},
                          {80, "VCC", "alimentação", nullptr},  {81, "GND", "terra", nullptr},
                          {98, "AREF", "referência do ADC", nullptr}, {99, "GND", "terra", nullptr},
                          {100, "AVCC", "alimentação do ADC", nullptr}};
    static const char* const names[] = {"PL0", "PL1", "PL2", "PL3", "PL4", "PL5", "PL6", "PL7"};
    static const char* const lfn[] = {"ICP4", "ICP5", "T5", "OC5A (PWM)", "OC5B (PWM)", "OC5C (PWM)", "", ""};
    for (int i = 0; i < 8; ++i) r.push_back({35 + i, names[i], lfn[i], nullptr});
    static const char* const c[] = {"PC0", "PC1", "PC2", "PC3", "PC4", "PC5", "PC6", "PC7"};
    for (int i = 0; i < 8; ++i) r.push_back({53 + i, c[i], "", nullptr});
    static const char* const j[] = {"PJ2", "PJ3", "PJ4", "PJ5", "PJ6"};
    static const char* const jfn[] = {"XCK3", "", "", "", ""};
    for (int i = 0; i < 5; ++i) r.push_back({65 + i, j[i], jfn[i], nullptr});
    static const char* const a[] = {"PA7", "PA6", "PA5", "PA4", "PA3", "PA2", "PA1", "PA0"};
    for (int i = 0; i < 8; ++i) r.push_back({71 + i, a[i], "", nullptr});
    static const char* const k[] = {"PK7", "PK6", "PK5", "PK4", "PK3", "PK2", "PK1", "PK0"};
    static const char* const kfn[] = {"ADC15", "ADC14", "ADC13", "ADC12", "ADC11", "ADC10", "ADC9", "ADC8"};
    for (int i = 0; i < 8; ++i) r.push_back({82 + i, k[i], kfn[i], nullptr});
    static const char* const f[] = {"PF7", "PF6", "PF5", "PF4", "PF3", "PF2", "PF1", "PF0"};
    static const char* const ffn[] = {"ADC7", "ADC6", "ADC5", "ADC4", "ADC3", "ADC2", "ADC1", "ADC0"};
    for (int i = 0; i < 8; ++i) r.push_back({90 + i, f[i], ffn[i], nullptr});
    return r;
}

// A module drawn as seen from above: `rows` in pin order, counter-clockwise
// from the top left; the first `left` go on the left and the next `bottom`
// at the bottom.
std::vector<BoxPinDef> module(const std::vector<PinRow>& rows, int left, int bottom) {
    std::vector<BoxPinDef> out;
    auto put = [&](const PinRow& r, char side) {
        out.push_back({r.name, r.function, r.target ? r.target : r.name, side, r.number});
    };
    const int n = int(rows.size());
    for (int i = 0; i < left; ++i) put(rows[size_t(i)], 'L');
    for (int i = left; i < left + bottom; ++i) put(rows[size_t(i)], 'B');
    for (int i = n - 1; i >= left + bottom; --i) put(rows[size_t(i)], 'R');
    return out;
}

// ESP32-WROOM-32 module, pins 1..38 counter-clockwise from the top left.
// Pin 39 is the ground pad under the module.
std::vector<BoxPinDef> wroom32() {
    static const char* const flash = "memória flash do módulo: não use";
    const std::vector<PinRow> rows{
        {1, "GND", "terra", nullptr},
        {2, "3V3", "alimentação (3,0 a 3,6 V)", "VCC"},
        {3, "EN", "liga o chip (em 0 fica em reset)", "RESET"},
        {4, "SENSOR_VP", "GPIO36 · ADC1_0 · só entrada", "GPIO36"},
        {5, "SENSOR_VN", "GPIO39 · ADC1_3 · só entrada", "GPIO39"},
        {6, "IO34", "ADC1_6 · só entrada", "GPIO34"},
        {7, "IO35", "ADC1_7 · só entrada", "GPIO35"},
        {8, "IO32", "ADC1_4", "GPIO32"},
        {9, "IO33", "ADC1_5", "GPIO33"},
        {10, "IO25", "DAC1 · ADC2_8", "GPIO25"},
        {11, "IO26", "DAC2 · ADC2_9", "GPIO26"},
        {12, "IO27", "ADC2_7", "GPIO27"},
        {13, "IO14", "ADC2_6", "GPIO14"},
        {14, "IO12", "ADC2_5 · lido ao ligar", "GPIO12"},
        {15, "GND", "terra", nullptr},
        {16, "IO13", "ADC2_4", "GPIO13"},
        {17, "SD2", flash, ""},
        {18, "SD3", flash, ""},
        {19, "CMD", flash, ""},
        {20, "CLK", flash, ""},
        {21, "SD0", flash, ""},
        {22, "SD1", flash, ""},
        {23, "IO15", "ADC2_3 · lido ao ligar", "GPIO15"},
        {24, "IO2", "ADC2_2 · lido ao ligar", "GPIO2"},
        {25, "IO0", "ADC2_1 · lido ao ligar", "GPIO0"},
        {26, "IO4", "ADC2_0", "GPIO4"},
        {27, "IO16", "RX2", "GPIO16"},
        {28, "IO17", "TX2", "GPIO17"},
        {29, "IO5", "SS · lido ao ligar", "GPIO5"},
        {30, "IO18", "SCK", "GPIO18"},
        {31, "IO19", "MISO", "GPIO19"},
        {32, "NC", "sem ligação", ""},
        {33, "IO21", "SDA", "GPIO21"},
        {34, "RXD0", "GPIO3 · serial (entrada)", "GPIO3"},
        {35, "TXD0", "GPIO1 · serial (saída)", "GPIO1"},
        {36, "IO22", "SCL", "GPIO22"},
        {37, "IO23", "MOSI", "GPIO23"},
        {38, "GND", "terra", nullptr}};
    return module(rows, 14, 10);
}

// ESP32-C3-WROOM-02. Pin 19 is the ground pad under the module.
std::vector<BoxPinDef> c3Wroom02() {
    return module({{1, "3V3", "alimentação (3,0 a 3,6 V)", "VCC"},
                   {2, "EN", "liga o chip (em 0 fica em reset)", "RESET"},
                   {3, "IO4", "ADC1_4 · SCK", "GPIO4"},
                   {4, "IO5", "MISO · sem leitura analógica", "GPIO5"},
                   {5, "IO6", "MOSI", "GPIO6"},
                   {6, "IO7", "SS", "GPIO7"},
                   {7, "IO8", "SDA · lido ao ligar", "GPIO8"},
                   {8, "IO9", "SCL · lido ao ligar", "GPIO9"},
                   {9, "GND", "terra", nullptr},
                   {10, "IO10", "", "GPIO10"},
                   {11, "RXD", "GPIO20 · serial (entrada)", "GPIO20"},
                   {12, "TXD", "GPIO21 · serial (saída)", "GPIO21"},
                   {13, "IO18", "USB D−", "GPIO18"},
                   {14, "IO19", "USB D+", "GPIO19"},
                   {15, "IO3", "ADC1_3", "GPIO3"},
                   {16, "IO2", "ADC1_2 · lido ao ligar", "GPIO2"},
                   {17, "IO1", "ADC1_1", "GPIO1"},
                   {18, "IO0", "ADC1_0", "GPIO0"}}, 9, 0);
}

// ESP32-S3-WROOM-1. Pin 41 is the ground pad under the module.
std::vector<BoxPinDef> s3Wroom1() {
    static const char* const psram = "ocupado nos módulos com PSRAM octal (R8)";
    return module({{1, "GND", "terra", nullptr},
                   {2, "3V3", "alimentação (3,0 a 3,6 V)", "VCC"},
                   {3, "EN", "liga o chip (em 0 fica em reset)", "RESET"},
                   {4, "IO4", "ADC1_3", "GPIO4"},
                   {5, "IO5", "ADC1_4", "GPIO5"},
                   {6, "IO6", "ADC1_5", "GPIO6"},
                   {7, "IO7", "ADC1_6", "GPIO7"},
                   {8, "IO15", "ADC2_4", "GPIO15"},
                   {9, "IO16", "ADC2_5", "GPIO16"},
                   {10, "IO17", "ADC2_6", "GPIO17"},
                   {11, "IO18", "ADC2_7", "GPIO18"},
                   {12, "IO8", "ADC1_7 · SDA", "GPIO8"},
                   {13, "IO19", "ADC2_8 · USB D−", "GPIO19"},
                   {14, "IO20", "ADC2_9 · USB D+", "GPIO20"},
                   {15, "IO3", "ADC1_2 · lido ao ligar", "GPIO3"},
                   {16, "IO46", "lido ao ligar", "GPIO46"},
                   {17, "IO9", "ADC1_8 · SCL", "GPIO9"},
                   {18, "IO10", "ADC1_9 · SS", "GPIO10"},
                   {19, "IO11", "ADC2_0 · MOSI", "GPIO11"},
                   {20, "IO12", "ADC2_1 · SCK", "GPIO12"},
                   {21, "IO13", "ADC2_2 · MISO", "GPIO13"},
                   {22, "IO14", "ADC2_3", "GPIO14"},
                   {23, "IO21", "", "GPIO21"},
                   {24, "IO47", "", "GPIO47"},
                   {25, "IO48", "", "GPIO48"},
                   {26, "IO45", "lido ao ligar", "GPIO45"},
                   {27, "IO0", "lido ao ligar", "GPIO0"},
                   {28, "IO35", psram, "GPIO35"},
                   {29, "IO36", psram, "GPIO36"},
                   {30, "IO37", psram, "GPIO37"},
                   {31, "IO38", "", "GPIO38"},
                   {32, "IO39", "", "GPIO39"},
                   {33, "IO40", "", "GPIO40"},
                   {34, "IO41", "", "GPIO41"},
                   {35, "IO42", "", "GPIO42"},
                   {36, "RXD0", "GPIO44 · serial (entrada)", "GPIO44"},
                   {37, "TXD0", "GPIO43 · serial (saída)", "GPIO43"},
                   {38, "IO2", "ADC1_1", "GPIO2"},
                   {39, "IO1", "ADC1_0", "GPIO1"},
                   {40, "GND", "terra", nullptr}}, 14, 12);
}

ChipInfo esp32() {
    ChipInfo c;
    c.esp = true;
    c.id = "esp32";
    c.label = "ESP32";
    c.package = "WROOM-32 (38 pinos)";
    c.clock = 240e6;
    // GPIO6..11 belong to the flash memory; 20, 24 and 28..31 do not exist
    // on the module.
    for (int n : {0, 1, 2, 3, 4, 5, 12, 13, 14, 15, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33, 34, 35, 36, 39})
        c.io.push_back("GPIO" + std::to_string(n));
    for (int n : {0, 2, 4, 12, 13, 14, 15, 25, 26, 27, 32, 33, 34, 35, 36, 39}) c.adc["GPIO" + std::to_string(n)] = n;
    c.pins = wroom32();
    c.examplePin = "GPIO2";
    c.example = "esp32-wroom-32/exemplos/pisca-led.bin";
    c.vcc = 3.3;
    c.minSupply = 2.43; // default brownout level
    c.maxSupply = 3.6;
    c.maxAbovePin = 0.3;
    c.inputLow = 0.25;
    c.inputHigh = 0.75;
    c.pullOhms = 45e3;
    c.supplyOhms = 68.0; // about 50 mA with both cores running, radio off
    c.ownClock = true;
    c.programFiles = "*.bin *.elf";
    return c;
}

ChipInfo esp32c3() {
    ChipInfo c = esp32(); // same process, supply and input levels
    c.id = "esp32c3";
    c.label = "ESP32-C3";
    c.package = "WROOM-02 (18 pinos)";
    c.clock = 160e6;
    c.io.clear();
    c.adc.clear();
    // GPIO11..17 belong to the flash memory. ADC2 (GPIO5) does not work in
    // the real chip either (errata of the ESP32-C3).
    for (int n : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 18, 19, 20, 21}) c.io.push_back("GPIO" + std::to_string(n));
    for (int n = 0; n <= 4; ++n) c.adc["GPIO" + std::to_string(n)] = n;
    c.pins = c3Wroom02();
    c.examplePin = "GPIO8";
    c.example = "esp32-c3-wroom-02/exemplos/pisca-led.bin";
    c.minSupply = 2.51;
    c.supplyOhms = 130.0; // about 25 mA with the core running, radio off
    c.rgbLed = true;
    return c;
}

ChipInfo esp32s3() {
    ChipInfo c = esp32();
    c.id = "esp32s3";
    c.label = "ESP32-S3";
    c.package = "WROOM-1 (40 pinos)";
    c.io.clear();
    c.adc.clear();
    // GPIO26..32 belong to the flash memory; 22..25 do not exist and 33/34
    // do not reach the pins of the module.
    for (int n = 0; n <= 48; ++n)
        if (n <= 21 || n >= 35) c.io.push_back("GPIO" + std::to_string(n));
    for (int n = 1; n <= 20; ++n) c.adc["GPIO" + std::to_string(n)] = n;
    c.pins = s3Wroom1();
    c.minSupply = 2.44;
    c.example = "esp32-s3-wroom-1/exemplos/pisca-led.bin"; // GPIO2, as on the ESP32
    c.rgbLed = true;
    return c;
}

// STM32F103x8 datasheet, LQFP48.
std::vector<PinRow> stm32f103() {
    return {{1, "VBAT", "bateria do relógio (RTC): não simulada", ""},
            {2, "PC13", "", nullptr},
            {3, "PC14", "OSC32_IN", nullptr},
            {4, "PC15", "OSC32_OUT", nullptr},
            {5, "OSC_IN", "cristal de 8 MHz (já simulado)", "XTAL1"},
            {6, "OSC_OUT", "cristal de 8 MHz (já simulado)", "XTAL2"},
            {7, "NRST", "reset", "RESET"},
            {8, "VSSA", "terra do ADC", "GND"},
            {9, "VDDA", "alimentação e referência do ADC", "AVCC"},
            {10, "PA0", "ADC0 · TIM2_CH1", nullptr},
            {11, "PA1", "ADC1 · TIM2_CH2", nullptr},
            {12, "PA2", "ADC2 · TIM2_CH3 · USART2_TX", nullptr},
            {13, "PA3", "ADC3 · TIM2_CH4 · USART2_RX", nullptr},
            {14, "PA4", "ADC4 · SPI1_NSS", nullptr},
            {15, "PA5", "ADC5 · SPI1_SCK", nullptr},
            {16, "PA6", "ADC6 · TIM3_CH1 · SPI1_MISO", nullptr},
            {17, "PA7", "ADC7 · TIM3_CH2 · SPI1_MOSI", nullptr},
            {18, "PB0", "ADC8 · TIM3_CH3", nullptr},
            {19, "PB1", "ADC9 · TIM3_CH4", nullptr},
            {20, "PB2", "BOOT1", nullptr},
            {21, "PB10", "I2C2_SCL · USART3_TX", nullptr},
            {22, "PB11", "I2C2_SDA · USART3_RX", nullptr},
            {23, "VSS", "terra", "GND"},
            {24, "VDD", "alimentação", "VCC"},
            {25, "PB12", "SPI2_NSS", nullptr},
            {26, "PB13", "SPI2_SCK · TIM1_CH1N", nullptr},
            {27, "PB14", "SPI2_MISO · TIM1_CH2N", nullptr},
            {28, "PB15", "SPI2_MOSI · TIM1_CH3N", nullptr},
            {29, "PA8", "TIM1_CH1", nullptr},
            {30, "PA9", "USART1_TX · TIM1_CH2", nullptr},
            {31, "PA10", "USART1_RX · TIM1_CH3", nullptr},
            {32, "PA11", "USB D− · TIM1_CH4", nullptr},
            {33, "PA12", "USB D+", nullptr},
            {34, "PA13", "SWDIO", nullptr},
            {35, "VSS", "terra", "GND"},
            {36, "VDD", "alimentação", "VCC"},
            {37, "PA14", "SWCLK", nullptr},
            {38, "PA15", "JTDI", nullptr},
            {39, "PB3", "JTDO", nullptr},
            {40, "PB4", "NJTRST", nullptr},
            {41, "PB5", "", nullptr},
            {42, "PB6", "I2C1_SCL · TIM4_CH1", nullptr},
            {43, "PB7", "I2C1_SDA · TIM4_CH2", nullptr},
            {44, "BOOT0", "simulado em 0: roda o programa da flash", ""},
            {45, "PB8", "TIM4_CH3", nullptr},
            {46, "PB9", "TIM4_CH4", nullptr},
            {47, "VSS", "terra", "GND"},
            {48, "VDD", "alimentação", "VCC"}};
}

ChipInfo stm32f103c8() {
    ChipInfo c;
    c.id = "stm32f103c8";
    c.label = "STM32F103C8";
    c.package = "LQFP-48";
    c.clock = 72e6;
    c.io = ports("AB", 16);
    for (const char* p : {"PC13", "PC14", "PC15"}) c.io.push_back(p);
    for (int n = 0; n < 8; ++n) c.adc["PA" + std::to_string(n)] = n;
    c.adc["PB0"] = 8;
    c.adc["PB1"] = 9;
    c.pins = qfp(stm32f103());
    c.examplePin = "PC13";
    c.example = "placa-blue-pill/exemplos/pisca-led.bin";
    c.vcc = 3.3;
    c.minSupply = 2.0;
    c.maxSupply = 3.6;
    c.maxAbovePin = 0.3;
    // Marked FT in the pin table of the datasheet.
    c.tolerantPins = {"PB2"};
    for (int n = 8; n < 16; ++n) c.tolerantPins.insert("PA" + std::to_string(n));
    for (int n : {3, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}) c.tolerantPins.insert("PB" + std::to_string(n));
    c.tolerantVolts = 5.5;
    c.inputLow = 0.35;
    c.inputHigh = 0.56;
    c.pullOhms = 40e3;
    c.supplyOhms = 110.0; // about 30 mA at 72 MHz
    c.ownClock = true;
    c.programFiles = "*.bin *.hex *.elf";
    return c;
}

std::map<std::string, int> adcOn(char port, int count, int first = 0) {
    std::map<std::string, int> m;
    for (int i = 0; i < count; ++i) m[std::string("P") + port + char('0' + i)] = first + i;
    return m;
}

std::vector<ChipInfo> makeChips() {
    std::vector<ChipInfo> v;
    const auto io28 = [] {
        std::vector<std::string> io;
        for (const auto& p : ports("B")) io.push_back(p); // PB6 and PB7 without a crystal
        for (const auto& p : ports("C", 6)) io.push_back(p);
        for (const auto& p : ports("D")) io.push_back(p);
        return io;
    }();
    auto add28 = [&](const char* id, const char* label, bool mega8) {
        v.push_back({id, label, "PDIP-28", 16e6, io28, adcOn('C', 6), dip(mega28(mega8)), "PB5"});
    };
    add28("atmega328p", "ATmega328P", false);
    add28("atmega328", "ATmega328", false);
    add28("atmega168p", "ATmega168P", false);
    add28("atmega88p", "ATmega88P", false);
    add28("atmega8", "ATmega8", true);
    auto add40 = [&](const char* id, const char* label) {
        v.push_back({id, label, "PDIP-40", 16e6, ports("ABCD"), adcOn('A', 8), dip(mega40()), "PB0"});
    };
    add40("atmega16", "ATmega16");
    add40("atmega32", "ATmega32");
    add40("atmega644p", "ATmega644P");
    add40("atmega1284p", "ATmega1284P");
    {
        std::vector<std::string> io = ports("ABCDEF");
        for (const auto& p : ports("G", 6)) io.push_back(p);
        for (const auto& p : ports("HJKL")) io.push_back(p);
        auto adc = adcOn('F', 8);
        for (const auto& [p, ch] : adcOn('K', 8, 8)) adc[p] = ch;
        v.push_back({"atmega2560", "ATmega2560", "TQFP-100", 16e6, io, adc, qfp(mega2560()), "PB7"});
    }
    v.push_back({"attiny85", "ATtiny85", "PDIP-8", 8e6, ports("B", 5),
                 {{"PB2", 1}, {"PB4", 2}, {"PB3", 3}}, dip(tiny85()), "PB0"});
    {
        std::vector<std::string> io = ports("A");
        for (const auto& p : ports("B", 3)) io.push_back(p);
        v.push_back({"attiny84", "ATtiny84", "PDIP-14", 8e6, io, adcOn('A', 8), dip(tiny84()), "PB2"});
    }
    {
        std::vector<std::string> io = ports("A", 2);
        for (const auto& p : ports("B")) io.push_back(p);
        for (const auto& p : ports("D", 7)) io.push_back(p);
        v.push_back({"attiny2313", "ATtiny2313", "PDIP-20", 8e6, io, {}, dip(tiny2313()), "PB0"});
    }
    // The ATmega328 runs the ATmega328P example: the same chip with another signature.
    for (auto& c : v) c.example = (c.id == "atmega328" ? "atmega328p" : c.id) + "/exemplos/pisca-led.hex";
    v.push_back(esp32());
    v.push_back(esp32c3());
    v.push_back(esp32s3());
    v.push_back(stm32f103c8());
    return v;
}

} // namespace

const std::vector<ChipInfo>& supportedChips() {
    static const std::vector<ChipInfo> chips = makeChips();
    return chips;
}

const ChipInfo* chipInfo(const std::string& id) {
    for (const auto& c : supportedChips())
        if (c.id == id) return &c;
    return nullptr;
}

const std::vector<std::string>& mcuIoPins(const std::string& chip) {
    const ChipInfo* c = chipInfo(chip);
    return c ? c->io : supportedChips().front().io;
}

const std::vector<std::string>& mcuTargets(const std::string& chip) {
    static const std::map<std::string, std::vector<std::string>> all = [] {
        std::map<std::string, std::vector<std::string>> m;
        for (const auto& c : supportedChips()) {
            std::vector<std::string> v = c.io;
            if (c.esp) {
                for (const char* x : {"VCC", "GND", "RESET", "VIN"}) v.push_back(x);
                m[c.id] = v;
                continue;
            }
            if (c.vcc < 4.0) { // no reference pin, and a 3.3 V regulator makes VCC
                for (const char* x : {"VCC", "GND", "AVCC", "RESET", "XTAL1", "XTAL2", "VIN"}) v.push_back(x);
                m[c.id] = v;
                continue;
            }
            for (const char* x : {"VCC", "GND", "AVCC", "AREF", "RESET", "XTAL1", "XTAL2", "VIN", "3V3"}) v.push_back(x);
            m[c.id] = v;
        }
        return m;
    }();
    const auto it = all.find(chip);
    return it != all.end() ? it->second : all.at("atmega328p");
}

BoxDefinition chipDefinition(const std::string& chip) {
    const ChipInfo* c = chipInfo(chip);
    if (!c) c = &supportedChips().front();
    BoxDefinition d;
    d.title = c->label;
    d.subtitle = c->package;
    d.pins = c->pins;
    d.chip = c->id;
    d.clock = c->clock;
    return d;
}

namespace {
// Name on the board and where it goes, top to bottom with the USB connector
// at the bottom, or on top where the comment says so.
using BoardRow = std::vector<std::pair<const char*, const char*>>;
struct ReadyBoard {
    const char* id;
    const char* chip;
    const char* title;
    const char* subtitle;
    const char* led;
    BoxDefinition::LedKind ledKind;
    BoardRow left, right;
};

const std::vector<ReadyBoard>& boards() {
    using Led = BoxDefinition::LedKind;
    static const std::vector<ReadyBoard> all{
        {"placa-esp32", "esp32", "ESP32", "placa de 38 pinos", "GPIO2", Led::ToGnd,
         {{"3V3", "VCC"}, {"EN", "RESET"}, {"VP", "GPIO36"}, {"VN", "GPIO39"}, {"34", "GPIO34"}, {"35", "GPIO35"},
          {"32", "GPIO32"}, {"33", "GPIO33"}, {"25", "GPIO25"}, {"26", "GPIO26"}, {"27", "GPIO27"}, {"14", "GPIO14"},
          {"12", "GPIO12"}, {"GND", "GND"}, {"13", "GPIO13"}, {"D2", ""}, {"D3", ""}, {"CMD", ""}, {"5V", "VIN"}},
         {{"GND", "GND"}, {"23", "GPIO23"}, {"22", "GPIO22"}, {"TX", "GPIO1"}, {"RX", "GPIO3"}, {"21", "GPIO21"},
          {"GND", "GND"}, {"19", "GPIO19"}, {"18", "GPIO18"}, {"5", "GPIO5"}, {"17", "GPIO17"}, {"16", "GPIO16"},
          {"4", "GPIO4"}, {"0", "GPIO0"}, {"2", "GPIO2"}, {"15", "GPIO15"}, {"D1", ""}, {"D0", ""}, {"CLK", ""}}},
        {"placa-esp32-30", "esp32", "ESP32", "placa de 30 pinos", "GPIO2", Led::ToGnd,
         {{"EN", "RESET"}, {"VP", "GPIO36"}, {"VN", "GPIO39"}, {"D34", "GPIO34"}, {"D35", "GPIO35"}, {"D32", "GPIO32"},
          {"D33", "GPIO33"}, {"D25", "GPIO25"}, {"D26", "GPIO26"}, {"D27", "GPIO27"}, {"D14", "GPIO14"},
          {"D12", "GPIO12"}, {"D13", "GPIO13"}, {"GND", "GND"}, {"VIN", "VIN"}},
         {{"D23", "GPIO23"}, {"D22", "GPIO22"}, {"TX0", "GPIO1"}, {"RX0", "GPIO3"}, {"D21", "GPIO21"}, {"D19", "GPIO19"},
          {"D18", "GPIO18"}, {"D5", "GPIO5"}, {"TX2", "GPIO17"}, {"RX2", "GPIO16"}, {"D4", "GPIO4"}, {"D2", "GPIO2"},
          {"D15", "GPIO15"}, {"GND", "GND"}, {"3V3", "VCC"}}},
        // ESP32-C3-DevKitM-1, headers J1 and J3 of its user guide.
        {"placa-esp32-c3", "esp32c3", "ESP32-C3", "placa de 30 pinos", "GPIO8", Led::Rgb,
         {{"GND", "GND"}, {"3V3", "VCC"}, {"3V3", "VCC"}, {"IO2", "GPIO2"}, {"IO3", "GPIO3"}, {"GND", "GND"},
          {"RST", "RESET"}, {"GND", "GND"}, {"IO0", "GPIO0"}, {"IO1", "GPIO1"}, {"IO10", "GPIO10"}, {"GND", "GND"},
          {"5V", "VIN"}, {"5V", "VIN"}, {"GND", "GND"}},
         {{"GND", "GND"}, {"TX", "GPIO21"}, {"RX", "GPIO20"}, {"GND", "GND"}, {"IO9", "GPIO9"}, {"IO8", "GPIO8"},
          {"GND", "GND"}, {"IO7", "GPIO7"}, {"IO6", "GPIO6"}, {"IO5", "GPIO5"}, {"IO4", "GPIO4"}, {"GND", "GND"},
          {"IO18", "GPIO18"}, {"IO19", "GPIO19"}, {"GND", "GND"}}},
        // The small C3 boards sold as Super Mini; here the USB is on top.
        {"placa-esp32-c3-mini", "esp32c3", "ESP32-C3", "placa mini", "GPIO8", Led::ToVcc,
         {{"5V", "VIN"}, {"GND", "GND"}, {"3V3", "VCC"}, {"4", "GPIO4"}, {"3", "GPIO3"}, {"2", "GPIO2"}, {"1", "GPIO1"},
          {"0", "GPIO0"}},
         {{"5", "GPIO5"}, {"6", "GPIO6"}, {"7", "GPIO7"}, {"8", "GPIO8"}, {"9", "GPIO9"}, {"10", "GPIO10"},
          {"20", "GPIO20"}, {"21", "GPIO21"}}},
        // ESP32-S3-DevKitC-1, headers J1 and J3 of its user guide. The RGB
        // LED is on GPIO48 in version 1.0 (and most copies), GPIO38 in 1.1.
        {"placa-esp32-s3", "esp32s3", "ESP32-S3", "placa de 44 pinos", "GPIO48", Led::Rgb,
         {{"3V3", "VCC"}, {"3V3", "VCC"}, {"RST", "RESET"}, {"4", "GPIO4"}, {"5", "GPIO5"}, {"6", "GPIO6"}, {"7", "GPIO7"},
          {"15", "GPIO15"}, {"16", "GPIO16"}, {"17", "GPIO17"}, {"18", "GPIO18"}, {"8", "GPIO8"}, {"3", "GPIO3"},
          {"46", "GPIO46"}, {"9", "GPIO9"}, {"10", "GPIO10"}, {"11", "GPIO11"}, {"12", "GPIO12"}, {"13", "GPIO13"},
          {"14", "GPIO14"}, {"5V", "VIN"}, {"GND", "GND"}},
         {{"GND", "GND"}, {"TX", "GPIO43"}, {"RX", "GPIO44"}, {"1", "GPIO1"}, {"2", "GPIO2"}, {"42", "GPIO42"},
          {"41", "GPIO41"}, {"40", "GPIO40"}, {"39", "GPIO39"}, {"38", "GPIO38"}, {"37", "GPIO37"}, {"36", "GPIO36"},
          {"35", "GPIO35"}, {"0", "GPIO0"}, {"45", "GPIO45"}, {"48", "GPIO48"}, {"47", "GPIO47"}, {"21", "GPIO21"},
          {"20", "GPIO20"}, {"19", "GPIO19"}, {"GND", "GND"}, {"GND", "GND"}}},
        // The Blue Pill, with the USB on top.
        {"placa-blue-pill", "stm32f103c8", "STM32F103C8", "placa Blue Pill", "PC13", Led::ToVcc,
         {{"B12", "PB12"}, {"B13", "PB13"}, {"B14", "PB14"}, {"B15", "PB15"}, {"A8", "PA8"}, {"A9", "PA9"}, {"A10", "PA10"},
          {"A11", "PA11"}, {"A12", "PA12"}, {"A15", "PA15"}, {"B3", "PB3"}, {"B4", "PB4"}, {"B5", "PB5"}, {"B6", "PB6"},
          {"B7", "PB7"}, {"B8", "PB8"}, {"B9", "PB9"}, {"5V", "VIN"}, {"GND", "GND"}, {"3V3", "VCC"}},
         {{"GND", "GND"}, {"GND", "GND"}, {"3V3", "VCC"}, {"R", "RESET"}, {"B11", "PB11"}, {"B10", "PB10"}, {"B1", "PB1"},
          {"B0", "PB0"}, {"A7", "PA7"}, {"A6", "PA6"}, {"A5", "PA5"}, {"A4", "PA4"}, {"A3", "PA3"}, {"A2", "PA2"},
          {"A1", "PA1"}, {"A0", "PA0"}, {"C15", "PC15"}, {"C14", "PC14"}, {"C13", "PC13"}, {"VB", ""}}},
    };
    return all;
}
} // namespace

const std::vector<std::string>& readyBoards() {
    static const std::vector<std::string> ids = [] {
        std::vector<std::string> v;
        for (const auto& b : boards()) v.push_back(b.id);
        return v;
    }();
    return ids;
}

std::string boardOf(const std::string& chip) {
    for (const auto& b : boards())
        if (chip == b.chip) return b.id;
    return {};
}

BoxDefinition boardDefinition(const std::string& board) {
    const auto it = std::find_if(boards().begin(), boards().end(), [&](const ReadyBoard& b) { return board == b.id; });
    const ReadyBoard& b = it == boards().end() ? boards().front() : *it;
    BoxDefinition d = chipDefinition(b.chip);
    d.title = b.title;
    d.subtitle = b.subtitle;
    d.regulator = true;
    d.boardLed = b.led;
    d.boardLedKind = b.ledKind;
    // The functions of the pins come from the module.
    const std::vector<BoxPinDef> module = std::move(d.pins);
    d.pins.clear();
    auto put = [&](const std::pair<const char*, const char*>& p, char side) {
        BoxPinDef pin{p.first, "", p.second, side, 0};
        for (const auto& m : module)
            if (!pin.target.empty() && m.target == pin.target) {
                pin.function = m.function;
                break;
            }
        if (pin.target.empty())
            pin.function = pin.name == "VB" ? "bateria do relógio (RTC): não simulada" : "memória flash do módulo: não use";
        if (pin.target == "VCC") pin.function = "3,3 V: saída do regulador, ou entrada de 3,3 V";
        if (pin.target == "VIN") pin.function = "entrada de 5 V (a mesma do USB)";
        d.pins.push_back(pin);
    };
    for (const auto& p : b.left) put(p, 'L');
    for (const auto& p : b.right) put(p, 'R');
    return d;
}

BoxDefinition esp32BoardDefinition() { return boardDefinition("placa-esp32"); }

BoxDefinition atmega328pDefinition() { return chipDefinition("atmega328p"); }

bool isPackageLayout(const BoxDefinition& def) {
    if (def.pins.empty()) return false;
    for (const auto& p : def.pins)
        if (p.number <= 0) return false;
    return true;
}

bool isDipLayout(const BoxDefinition& def) {
    if (!isPackageLayout(def)) return false;
    for (const auto& p : def.pins)
        if (p.side != 'L' && p.side != 'R') return false;
    return true;
}

void strokeBounds(const SymbolStroke& s, SymbolStroke::Point& min, SymbolStroke::Point& max) {
    if (s.points.empty()) return void(min = max = {});
    min = max = s.points.front();
    auto add = [&](double x, double y) {
        min = {std::min(min.x, x), std::min(min.y, y)};
        max = {std::max(max.x, x), std::max(max.y, y)};
    };
    for (const auto& p : s.points) add(p.x, p.y);
    if (s.kind == SymbolStroke::Kind::Text) {
        const double w = 0.3 * s.size * double(std::max<size_t>(1, s.text.size())), h = 0.6 * s.size;
        const auto c = s.points.front();
        add(c.x - w, c.y - h);
        add(c.x + w, c.y + h);
    }
}

namespace {
// Pins without a place go around the middle of their side.
SymbolShape ownShape(const BoxDefinition& def) {
    SymbolStroke::Point lo{-2, -2}, hi{2, 2};
    bool any = false;
    for (const auto& d : def.drawing) {
        SymbolStroke::Point a, b;
        strokeBounds(d, a, b);
        lo = any ? SymbolStroke::Point{std::min(lo.x, a.x), std::min(lo.y, a.y)} : a;
        hi = any ? SymbolStroke::Point{std::max(hi.x, b.x), std::max(hi.y, b.y)} : b;
        any = true;
    }
    SymbolShape s;
    s.bodyMin = {int(std::floor(lo.x)), int(std::floor(lo.y))};
    s.bodyMax = {int(std::ceil(hi.x)), int(std::ceil(hi.y))};
    std::set<std::pair<int, int>> used;
    for (const auto& p : def.pins)
        if (p.at) used.insert({p.at->x, p.at->y});
    for (const auto& p : def.pins) {
        GridPoint at;
        if (p.at) at = *p.at;
        else {
            const bool upright = p.side == 'T' || p.side == 'B';
            const int many = int(std::count_if(def.pins.begin(), def.pins.end(), [&](const BoxPinDef& o) { return !o.at && o.side == p.side; }));
            const double middle = upright ? (s.bodyMin.x + s.bodyMax.x) / 2.0 : (s.bodyMin.y + s.bodyMax.y) / 2.0;
            for (int i = 0;; ++i) {
                const int along = int(std::floor(middle)) - (many - 1) + 2 * i;
                at = p.side == 'R'   ? GridPoint{s.bodyMax.x + kOwnPinLength, along}
                     : p.side == 'T' ? GridPoint{along, s.bodyMin.y - kOwnPinLength}
                     : p.side == 'B' ? GridPoint{along, s.bodyMax.y + kOwnPinLength}
                                     : GridPoint{s.bodyMin.x - kOwnPinLength, along};
                if (used.insert({at.x, at.y}).second) break;
            }
        }
        s.pins.push_back(at);
    }
    return s;
}
} // namespace

void drawOwnSymbol(BoxDefinition& def) {
    if (def.ownSymbol) return;
    using K = SymbolStroke::Kind;
    const SymbolShape s = boxShape(def);
    const double x0 = s.bodyMin.x, y0 = s.bodyMin.y, x1 = s.bodyMax.x, y1 = s.bodyMax.y;
    def.drawing = {{K::Rect, {{x0, y0}, {x1, y1}}}};
    if (!def.title.empty()) def.drawing.push_back({K::Text, {{0, -0.5}}, false, def.title, 1.0});
    if (!def.subtitle.empty()) def.drawing.push_back({K::Text, {{0, 1}}, false, def.subtitle, 0.7});
    for (size_t i = 0; i < def.pins.size(); ++i) def.pins[i].at = s.pins[i];
    def.ownSymbol = true;
}

SymbolShape boxShape(const BoxDefinition& def) {
    if (def.ownSymbol) return ownShape(def);
    int n[4] = {0, 0, 0, 0}; // L R T B
    auto sideIndex = [](char s) { return s == 'R' ? 1 : s == 'T' ? 2 : s == 'B' ? 3 : 0; };
    for (const auto& p : def.pins) ++n[sideIndex(p.side)];
    // A package with pins on all four sides keeps the corners free, so the
    // names of the side pins and of the top/bottom pins do not touch.
    const int corner = isPackageLayout(def) && (n[2] || n[3]) && (n[0] || n[1]) ? 3 : 0;
    const int hh = std::max({n[0], n[1], 1}) + 1 + corner;
    // Wide enough for the title between the pin names on both sides.
    size_t sideName = 0;
    for (const auto& p : def.pins)
        if (p.side == 'L' || p.side == 'R') sideName = std::max(sideName, p.name.size());
    const int forText = int(std::ceil(0.3 * double(std::max(def.title.size(), def.subtitle.size())) + 0.45 * double(sideName))) + 1;
    // On a package drawing the top and bottom pins are as close as the side
    // pins (their names are drawn upright); otherwise four units apart.
    const int tb = isPackageLayout(def) ? 1 : 2;
    const int hw = std::max({5, tb * n[2] + (tb == 1 ? 1 + corner : 0), tb * n[3] + (tb == 1 ? 1 + corner : 0), forText});
    SymbolShape s;
    s.bodyMin = {-hw, -hh};
    s.bodyMax = {hw, hh};
    int k[4] = {0, 0, 0, 0};
    for (const auto& p : def.pins) {
        const int side = sideIndex(p.side);
        const int i = k[side]++;
        const int count = n[side];
        switch (side) {
        case 0: s.pins.push_back({-hw - 2, -(count - 1) + 2 * i}); break;
        case 1: s.pins.push_back({hw + 2, -(count - 1) + 2 * i}); break;
        case 2: s.pins.push_back({-tb * (count - 1) + 2 * tb * i, -hh - 2}); break;
        default: s.pins.push_back({-tb * (count - 1) + 2 * tb * i, hh + 2}); break;
        }
    }
    return s;
}

std::vector<std::string> subcktNodes(const std::string& text, const std::string& name) {
    // Join continuation lines ("+ ...") first.
    std::vector<std::string> lines;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line[first] == '+' && !lines.empty()) lines.back() += " " + line.substr(first + 1);
        else lines.push_back(line);
    }
    const std::string want = lower(name);
    for (const auto& l : lines) {
        std::istringstream ws(l);
        std::string kw, n;
        ws >> kw >> n;
        if (lower(kw) != ".subckt" || lower(n) != want) continue;
        std::vector<std::string> nodes;
        std::string tok;
        while (ws >> tok) {
            const std::string t = lower(tok);
            if (t.find('=') != std::string::npos || t == "params:") break;
            nodes.push_back(t);
        }
        return nodes;
    }
    return {};
}

std::vector<BoxCheckItem> checkBox(const BoxDefinition& def) {
    std::vector<BoxCheckItem> out;
    if (def.pins.empty()) {
        out.push_back({false, BoxCheck::NoPins, {}});
    } else {
        bool named = true;
        // The same name twice is fine when both go to the same place (two GND).
        std::map<std::string, std::string> seen;
        for (size_t i = 0; i < def.pins.size(); ++i) {
            const std::string& nm = def.pins[i].name;
            if (nm.find_first_not_of(" \t") == std::string::npos) {
                out.push_back({false, BoxCheck::PinNameMissing, std::to_string(i + 1)});
                named = false;
                continue;
            }
            const auto [it, fresh] = seen.emplace(upper(nm), def.pins[i].target);
            if (!fresh && it->second != def.pins[i].target) {
                out.push_back({false, BoxCheck::PinNameRepeated, nm});
                named = false;
            }
        }
        if (named) out.push_back({true, BoxCheck::PinsNamed, {}});
    }

    std::map<std::string, int> uses;
    for (const auto& p : def.pins)
        if (!p.target.empty()) ++uses[def.behavior == BoxDefinition::Behavior::Subcircuit ? lower(p.target) : p.target];

    if (def.behavior == BoxDefinition::Behavior::Microcontroller) {
        bool unique = true;
        for (const auto& p : def.pins) {
            if (p.target.empty()) continue;
            const auto& t = mcuTargets(def.chip);
            if (std::find(t.begin(), t.end(), p.target) == t.end()) {
                out.push_back({false, BoxCheck::TargetUnknown, p.name + "|" + p.target});
                unique = false;
            }
        }
        for (const auto& [t, n] : uses)
            if (n > 1 && !isPower(t)) {
                out.push_back({false, BoxCheck::TargetRepeated, t});
                unique = false;
            }
        if (unique) out.push_back({true, BoxCheck::TargetsUnique, {}});
        const bool known = std::any_of(supportedChips().begin(), supportedChips().end(),
                                       [&](const ChipInfo& c) { return c.id == def.chip; });
        out.push_back({known, known ? BoxCheck::ChipKnown : BoxCheck::ChipUnknown, known ? std::string() : def.chip});
        const bool vcc = uses.count("VCC") || (def.regulator && uses.count("VIN"));
        const bool gnd = uses.count("GND") > 0;
        if (!vcc) out.push_back({false, BoxCheck::NoVcc, {}});
        if (!gnd) out.push_back({false, BoxCheck::NoGnd, {}});
        if (vcc && gnd) out.push_back({true, BoxCheck::PowerOk, {}});
    } else {
        const auto nodes = subcktNodes(def.modelText, def.modelName);
        if (def.modelText.empty() || nodes.empty()) {
            out.push_back({false, BoxCheck::ModelMissing, {}});
        } else {
            bool ok = true;
            for (const auto& n : nodes)
                if (!uses.count(n)) {
                    out.push_back({false, BoxCheck::NodeWithoutPin, n});
                    ok = false;
                }
            for (const auto& p : def.pins)
                if (!p.target.empty() && std::find(nodes.begin(), nodes.end(), lower(p.target)) == nodes.end()) {
                    out.push_back({false, BoxCheck::TargetUnknown, p.name + "|" + p.target});
                    ok = false;
                }
            if (ok) out.push_back({true, BoxCheck::ModelOk, {}});
        }
    }
    if (def.ownSymbol) {
        std::map<std::pair<int, int>, std::string> places;
        for (const auto& p : def.pins)
            if (p.at)
                if (const auto [it, fresh] = places.emplace(std::pair{p.at->x, p.at->y}, p.name); !fresh)
                    out.push_back({false, BoxCheck::PinsTogether, it->second + "|" + p.name});
    }
    if (def.footprint.empty()) out.push_back({false, BoxCheck::FootprintMissing, {}});
    return out;
}

std::string subcktFromCircuit(const Circuit& circuit, const std::string& name, const std::vector<std::string>& ports) {
    Diagnostics d;
    const Netlist nl = NetlistGenerator::generate(circuit, OpAnalysis{}, d, name);
    std::ostringstream o;
    o << ".subckt " << name;
    for (const auto& p : ports) o << " " << lower(p);
    o << "\n";
    int depth = 0;
    std::vector<std::string> lines;
    for (size_t i = 1; i < nl.lines.size(); ++i) { // line 0 is the title
        std::istringstream in(nl.lines[i]);
        std::string one;
        while (std::getline(in, one)) lines.push_back(one);
    }
    for (const std::string& l : lines) {
        const std::string w = lower(l.substr(0, l.find(' ')));
        if (w == ".subckt") ++depth;
        const bool keep = depth > 0 || w == ".model" || w == ".param" || w == ".func" || (!l.empty() && l[0] != '.' && l[0] != '*');
        if (keep) o << l << "\n";
        if (w == ".ends" && depth > 0) --depth;
    }
    o << ".ends " << name << "\n";
    return o.str();
}

void markOpenPins(Circuit& circuit, const NetMap& nets, const std::set<std::string>& keep) {
    for (const auto& comp : circuit.components()) {
        auto* box = dynamic_cast<BoxPart*>(comp.get());
        if (!box) continue;
        std::vector<bool> open(box->pinCount(), false);
        for (int i = 0; i < box->pinCount(); ++i) {
            const std::string n = nets.netOf(box->pin(i));
            // The LED of the board is on its pin even with nothing outside.
            const bool led = !box->definition().boardLed.empty() && box->definition().pins[size_t(i)].target == box->definition().boardLed;
            open[i] = !led && n != "0" && !keep.count(n) && nets.pinsOf(n).size() <= 1;
        }
        box->setOpenPins(open);
    }
}

BoxPart::BoxPart(std::string reference, BoxDefinition def) : Component(std::move(reference)), def_(std::move(def)) {
    rebuildPins();
}

std::string BoxPart::typeId() const { return isMicrocontroller() ? "mcu" : "subckt"; }

std::unique_ptr<Component> BoxPart::clone() const {
    auto c = std::make_unique<BoxPart>(reference(), def_);
    copyBaseInto(*c);
    return c;
}

void BoxPart::setDefinition(BoxDefinition def) {
    def_ = std::move(def);
    rebuildPins();
}

void BoxPart::rebuildPins() {
    clearPins();
    std::set<std::string> powered;
    for (size_t i = 0; i < def_.pins.size(); ++i) {
        const auto& p = def_.pins[i];
        addPin(p.name, std::to_string(p.number > 0 ? p.number : int(i + 1)));
        // Power must be wired (once: the second GND of a chip may stay
        // open); free I/O pins may stay open.
        // With a regulator the supply comes in at VIN (VCC also counts, see tiedPins).
        const bool power = (p.target == supplyTarget() || p.target == "GND") && powered.insert(p.target).second;
        const bool required = isMicrocontroller() ? power : !p.target.empty() && !p.mayFloat;
        setPinOptional(static_cast<int>(i), !required);
    }
}

std::vector<ParamInfo> BoxPart::parameters() const {
    if (!isMicrocontroller()) return {};
    if (const ChipInfo* c = chipInfo(def_.chip); c && c->ownClock) return {{"sync", "s"}};
    // The internal oscillator has its own frequency.
    if (def_.lowFuse >= 0 && avrClockChip(def_.chip) && avrClockOption(def_.chip, def_.lowFuse).source == AvrClockSource::Internal)
        return {{"sync", "s"}};
    return {{"clock", "Hz"}, {"sync", "s"}};
}

std::optional<double> BoxPart::parameter(const std::string& key) const {
    if (isMicrocontroller() && key == "clock") return def_.clock;
    if (isMicrocontroller() && key == "sync") return def_.syncStep;
    return Component::parameter(key);
}

bool BoxPart::setParameter(const std::string& key, double value) {
    if (isMicrocontroller() && key == "clock") {
        if (!(value >= 1e3 && value <= 240e6)) return false;
        def_.clock = value;
        return true;
    }
    if (isMicrocontroller() && key == "sync") {
        if (!(value >= 1e-6 && value <= 1e-3)) return false;
        def_.syncStep = value;
        return true;
    }
    return Component::setParameter(key, value);
}

std::string BoxPart::spiceBase() const {
    std::string b;
    for (char c : lower(reference()))
        b += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return b.empty() ? std::string("u") : b;
}

std::map<std::string, std::string> BoxPart::chipNets(const std::vector<std::string>& nodes) const {
    std::map<std::string, std::string> nets;
    for (size_t i = 0; i < def_.pins.size() && i < nodes.size(); ++i)
        if (!def_.pins[i].target.empty() && !isOpen(int(i))) nets.emplace(def_.pins[i].target, nodes[i]);
    std::vector<std::string> targets = mcuTargets(def_.chip);
    for (const char* t : {"AREF", "RESET", "VIN", "3V3"}) targets.push_back(t); // not every chip has them
    for (const auto& t : targets)
        if (!nets.count(t)) nets[t] = spiceBase() + "_" + lower(t);
    return nets;
}

std::vector<std::string> BoxPart::drivenPins() const {
    std::vector<std::string> out;
    for (const auto& io : mcuIoPins(def_.chip)) {
        bool used = io == def_.boardLed;
        for (size_t i = 0; i < def_.pins.size(); ++i)
            used |= def_.pins[i].target == io && !isOpen(int(i));
        if (used) out.push_back(io);
    }
    return out;
}

std::string BoxPart::levelSource(const std::string& chipPin) const { return "v" + spiceBase() + "_" + lower(chipPin) + "f"; }
std::string BoxPart::conductanceSource(const std::string& chipPin) const {
    return "v" + spiceBase() + "_" + lower(chipPin) + "g";
}

std::string BoxPart::spiceLine(const std::vector<std::string>& nodes) const {
    std::ostringstream o;
    const std::string base = spiceBase();
    const std::string B = upper(base);
    // Part pins that share one target are tied together.
    std::map<std::string, std::string> first;
    for (size_t i = 0; i < def_.pins.size() && i < nodes.size(); ++i) {
        const std::string t = isMicrocontroller() ? def_.pins[i].target : lower(def_.pins[i].target);
        if (t.empty() || (isMicrocontroller() && isOpen(int(i)))) continue;
        auto [it, fresh] = first.emplace(t, nodes[i]);
        if (!fresh && it->second != nodes[i]) o << "R" << B << "_T" << i << " " << nodes[i] << " " << it->second << " 1m\n";
    }

    if (!isMicrocontroller()) {
        const auto sub = subcktNodes(def_.modelText, def_.modelName);
        if (sub.empty()) return {};
        o << "X" << B;
        int nc = 0;
        std::ostringstream extra;
        for (const auto& n : sub) {
            auto it = first.find(n);
            if (it != first.end()) {
                o << " " << it->second;
            } else {
                // A node with no pin: keep it defined with a large resistor.
                const std::string open = base + "_nc" + std::to_string(nc);
                extra << "R" << B << "_NC" << nc++ << " " << open << " 0 1e9\n";
                o << " " << open;
            }
        }
        o << " " << def_.modelName << "\n" << extra.str();
        std::string s = o.str();
        while (!s.empty() && s.back() == '\n') s.pop_back();
        return s;
    }

    const auto nets = chipNets(nodes);
    const std::string vcc = nets.at("VCC"), gnd = nets.at("GND");
    auto V = [](const std::string& n) { return "V(" + n + ")"; };
    const ChipInfo* info = chipInfo(def_.chip);
    const bool low = info && info->vcc < 4.0; // a 3,3 V chip
    // What the chip itself draws.
    o << "R" << B << "_SUP " << vcc << " " << gnd << " " << (info ? info->supplyOhms : 1e3) << "\n";
    // Each wired I/O pin: two switches made of behavioural current sources,
    // one towards VCC and one towards GND. The co-simulation sets the level
    // f (1 = VCC, 0 = GND) and the conductance g through external sources:
    // output 25 Ω, input with pull-up 35 kΩ (45 kΩ on the ESP32, 40 kΩ on the STM32), plain input 1 nS.
    for (const auto& io : drivenPins()) {
        const std::string n = nets.at(io), p = base + "_" + lower(io);
        const std::string P = upper(io);
        o << "V" << B << "_" << P << "F " << p << "f 0 dc 0 external\n";
        o << "V" << B << "_" << P << "G " << p << "g 0 dc 1e-9 external\n";
        o << "B" << B << "_" << P << "H " << vcc << " " << n << " I=" << V(p + "f") << "*" << V(p + "g") << "*("
          << V(vcc) << "-" << V(n) << ")\n";
        o << "B" << B << "_" << P << "L " << n << " " << gnd << " I=(1-" << V(p + "f") << ")*" << V(p + "g") << "*("
          << V(n) << "-" << V(gnd) << ")\n";
    }
    if (first.count("RESET")) o << "R" << B << "_RST " << vcc << " " << nets.at("RESET") << " 35k\n";
    // Pins that only take a voltage in (crystal, ADC reference): a high
    // resistance keeps the node defined when nothing else gives it a DC path.
    for (const char* t : {"XTAL1", "XTAL2", "AREF"})
        if (first.count(t)) o << "R" << B << "_" << t << " " << nets.at(t) << " " << gnd << " 100Meg\n";
    // An RGB LED (WS2812) only listens to its pin: nothing to load it with.
    if (!def_.boardLed.empty() && def_.boardLedKind != BoxDefinition::LedKind::Rgb && [&] { const auto& io = mcuIoPins(def_.chip); return std::find(io.begin(), io.end(), def_.boardLed) != io.end(); }()) {
        const std::string& pin = nets.at(def_.boardLed);
        const bool toVcc = def_.boardLedKind == BoxDefinition::LedKind::ToVcc;
        o << "R" << B << "_LED " << (toVcc ? vcc : pin) << " " << base << "_led 1k\n";
        o << "D" << B << "_LED " << base << "_led " << (toVcc ? pin : gnd) << " " << B << "_LEDL\n";
    }
    if (def_.regulator) {
        const std::string vin = nets.at("VIN"), v33 = nets.at("3V3");
        o << "R" << B << "_VIN " << vin << " " << gnd << " 100k\n";
        // The regulator only gives current: with VIN open, a supply wired
        // to VCC feeds the chip directly.
        const char* drop = low ? "1.1,3.3" : "1.2,5"; // dropout, output
        o << "B" << B << "_REG " << vin << " " << vcc << " I=max(0,min(V(" << vin << ","
          << gnd << ")-" << drop << ")-V(" << vcc << "," << gnd << "))*10\n";
        if (!low) {
            o << "R" << B << "_3V3 " << v33 << " " << gnd << " 100k\n";
            o << "B" << B << "_REG3 " << vcc << " " << v33 << " I=(min(3.3,V(" << vcc << "," << gnd << "))-V(" << v33
              << "," << gnd << "))*10\n";
        }
    }
    std::string s = o.str();
    while (!s.empty() && s.back() == '\n') s.pop_back();
    return s;
}

std::vector<std::string> BoxPart::spiceModelLines() const {
    if (!isMicrocontroller()) {
        if (def_.modelText.empty()) return {};
        return {def_.modelText};
    }
    if (!def_.boardLed.empty()) return {".model " + upper(spiceBase()) + "_LEDL D(is=1e-19 n=1.8 rs=2)"};
    return {};
}

std::string BoxPart::supplyTarget() const {
    const bool vin = std::any_of(def_.pins.begin(), def_.pins.end(), [](const BoxPinDef& p) { return p.target == "VIN"; });
    return def_.regulator && vin ? "VIN" : "VCC";
}

std::string BoxPart::tiedPins(int pin) const {
    if (!isMicrocontroller() || pin < 0 || pin >= int(def_.pins.size())) return {};
    const std::string& target = def_.pins[size_t(pin)].target;
    // Either supply pin of a board with a regulator powers it.
    return def_.regulator && target == "VCC" ? supplyTarget() : target;
}

std::string BoxPart::supplyNeeded() const {
    const ChipInfo* info = chipInfo(def_.chip);
    if (!info) return {};
    const std::string target = supplyTarget();
    std::string pin = target;
    for (const auto& p : def_.pins)
        if (p.target == target) {
            pin = p.name;
            break;
        }
    std::ostringstream o;
    o.imbue(std::locale::classic());
    o << info->minSupply << "|" << (target == "VCC" ? info->vcc : info->vcc < 4.0 ? 5.0 : 9.0) << "|" << pin;
    return o.str();
}

void BoxPart::validate(Diagnostics& d) const {
    if (!isMicrocontroller() && (def_.modelText.empty() || subcktNodes(def_.modelText, def_.modelName).empty()))
        d.warn(DiagCode::ModelMissing, reference());
}

} // namespace simc

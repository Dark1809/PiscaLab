// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#pragma once

#include "simc/core/Component.h"
#include "simc/core/Circuit.h"
#include "simc/core/Schematic.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace simc {

// One pin of a part made by the user (telas/Imagem 8, "Pinos e símbolo").
struct BoxPinDef {
    std::string name;     // what the symbol shows: "D13", "5V"
    std::string function; // free text: "SCK · LED L"
    // What the pin is tied to inside the part. Microcontroller: a chip pin
    // ("PB5", "VCC", "GND", "AVCC", "AREF", "RESET") or a board extra
    // ("VIN", "3V3"). Subcircuit: a node of the .subckt. Empty: nothing.
    std::string target;
    char side = 'L'; // 'L', 'R', 'T' (top) or 'B' (bottom) of the box
    int number = 0;  // physical pin number of the package (1..28 on a DIP), 0 = none
    // May stay without a wire, with no warning (the base of an optocoupler).
    // A microcontroller only needs its supply: its other pins always may.
    bool mayFloat = false;
    // On a symbol drawn by the user: the end of the pin, where the wire goes,
    // in grid units. The pin runs from there to the body, away from `side`.
    // Without it the pin gets a free place on its side.
    std::optional<GridPoint> at = std::nullopt;
};

// One piece of a symbol drawn by the user, in grid units from the centre.
struct SymbolStroke {
    enum class Kind {
        Line,    // through all the points
        Rect,    // two opposite corners
        Ellipse, // two opposite corners of the box around it
        Arc,     // start, a point on the way, end
        Text     // centred on the point
    } kind = Kind::Line;
    struct Point {
        double x = 0, y = 0;
        bool operator==(const Point& o) const { return x == o.x && y == o.y; }
    };
    std::vector<Point> points;
    bool filled = false;
    std::string text = {};
    double size = 1.0; // height of the letters
};

// Everything that defines a box part: the symbol (a box with the pins on
// its sides), the pins and the behaviour.
struct BoxDefinition {
    enum class Behavior { Microcontroller, Subcircuit };
    // The LED on a board: wired to GND (lights with the pin high), wired to
    // the supply (lights with the pin low), or an addressable RGB LED
    // (WS2812) that takes its colour from the pin.
    enum class LedKind { ToGnd, ToVcc, Rgb };

    std::string title;    // big text in the box: "Uno R3"
    std::string subtitle; // small text: "ATmega328P"
    std::vector<BoxPinDef> pins;
    // Symbol drawn by the user in place of the box. Title and subtitle are
    // not written on it.
    bool ownSymbol = false;
    std::vector<SymbolStroke> drawing;
    bool showPinNames = true;
    bool showPinNumbers = true;

    // For the board: a name of docs/pcb.md, or the whole text of a
    // .kicad_mod. Empty: chosen later, on the board. The pads of each pin
    // (Pin::number) are in footprintPins; empty = the pin numbers.
    std::string footprint;
    std::map<std::string, std::string> footprintPins;

    Behavior behavior = Behavior::Microcontroller;

    // Microcontroller
    std::string chip = "atmega328p"; // ChipInfo::id
    double clock = 16e6;             // Hz
    // AVR: the low fuse byte, which chooses where the clock comes from
    // (AvrClock.h). -1: no fuses, just the number above.
    int lowFuse = -1;
    std::string program;             // .hex, .elf or .bin of the user; may be empty
    double syncStep = 50e-6;         // co-simulation step (s)
    std::string boardLed;            // chip pin with an LED (+ 1 kΩ) on the board ("PB5"), or empty
    LedKind boardLedKind = LedKind::ToGnd;
    bool regulator = false;          // VIN -> VCC regulator (and, on 5 V chips, a 3,3 V output)
    bool adc = true;                 // A0–A5 read the circuit voltage

    // Subcircuit: the .subckt text and its name. Pin targets are its nodes.
    std::string modelName;
    std::string modelText;
};

// Microcontrollers the app really simulates: the AVR ones (each id is
// in avr::chips(), src/avr; there is no 328PB) and the ESP32, ESP32-C3
// and ESP32-S3 with QEMU.
// Pin maps are facts of each datasheet "Pin Configurations" page (checked
// against the KiCad symbol library).
struct ChipInfo {
    std::string id;      // "atmega328p"..., "esp32", "esp32c3", "esp32s3", "stm32f103c8"
    std::string label;   // "ATmega328P"
    std::string package; // "PDIP-28", "TQFP-100"
    double clock = 16e6; // usual clock (Hz)
    std::vector<std::string> io;     // port pins the program can drive: "PB5"
    std::map<std::string, int> adc;  // port pin -> ADC channel (ESP32: GPIO number)
    std::vector<BoxPinDef> pins;     // the package, with numbers and sides
    std::string examplePin;          // pin the example program blinks
    std::string example{};           // that program, inside the basic library

    // Electrical data (datasheet, "DC characteristics").
    double vcc = 5.0;           // usual supply (V)
    double minSupply = 1.8;     // below this the chip does not run (V)
    double maxSupply = 0.0;     // above this the real chip is damaged (V), 0 = not checked
    double maxAbovePin = 0.0;   // a pin may go this much above VCC (V), 0 = not checked
    // Pins that take this voltage whatever VCC is ("5 V tolerant").
    std::set<std::string> tolerantPins{};
    double tolerantVolts = 0.0;
    double inputLow = 0.3;      // input thresholds, as a fraction of VCC
    double inputHigh = 0.6;
    double pullOhms = 35e3;     // internal pull-up (and pull-down)
    double supplyOhms = 1e3;    // what the running chip draws from VCC
    bool ownClock = false;      // the program sets the clock: no Clock parameter
    std::string programFiles = "*.hex *.elf";
    bool esp = false;           // ESP32 family: simulated by QEMU, programs of the ESP32 tools
    bool rgbLed = false;        // its simulator tells the colour sent to an RGB LED
};
const std::vector<ChipInfo>& supportedChips();
// The chip with this id, or nullptr.
const ChipInfo* chipInfo(const std::string& id);

// I/O pins of a chip ("PB0".."PD7" for the ATmega328P family).
const std::vector<std::string>& mcuIoPins(const std::string& chip = "atmega328p");
// Every target a microcontroller pin may use: the I/O pins plus VCC, GND,
// AVCC, AREF, RESET, XTAL1, XTAL2, and the board extras VIN and 3V3 (on the
// ESP32: VCC, GND, RESET and VIN).
const std::vector<std::string>& mcuTargets(const std::string& chip = "atmega328p");

// A bare chip drawn like its package, as a box definition.
BoxDefinition chipDefinition(const std::string& chip);
// Common development boards of the ESP32 family. Each has a 3,3 V regulator
// fed by the 5V pin and an LED; the ids are the folders of the basic library.
const std::vector<std::string>& readyBoards();
BoxDefinition boardDefinition(const std::string& board);
// The first board of `readyBoards` with this chip, or an empty id.
std::string boardOf(const std::string& chip);
// "placa-esp32": two rows of 19 pins and an LED on GPIO2.
BoxDefinition esp32BoardDefinition();
// The ATmega328P chip (PDIP-28).
BoxDefinition atmega328pDefinition();

// Box layout: pins on the four sides, two grid units apart (four on top
// and bottom so the names fit). Same order as `def.pins`.
SymbolShape boxShape(const BoxDefinition& def);
// Length of the pins of a symbol drawn by the user, in grid units.
constexpr int kOwnPinLength = 2;
// Smallest box around a piece of the drawing.
void strokeBounds(const SymbolStroke& s, SymbolStroke::Point& min, SymbolStroke::Point& max);
// Turns the box symbol into a drawing with the same look, to change freely.
void drawOwnSymbol(BoxDefinition& def);
// True when every pin has a package number: the symbol is drawn like the
// package (pin numbers; pins on top and bottom two grid units apart).
bool isPackageLayout(const BoxDefinition& def);
// A package layout with pins only left and right: a DIP chip (notch on top).
bool isDipLayout(const BoxDefinition& def);

// Nodes of `.subckt <name> n1 n2 ...` in `text` (continuation lines
// joined), lower case. Empty when the subcircuit is not there.
std::vector<std::string> subcktNodes(const std::string& text, const std::string& name);

// "Verificar e salvar" (telas/Imagem 8): what is fine and what is worth a
// look. These are warnings only: the part is the user's and is saved
// anyway.
enum class BoxCheck {
    PinsNamed,        // ok: every pin has a name
    PinNameMissing,   // detail = pin number (1, 2...)
    PinNameRepeated,  // detail = name
    TargetsUnique,    // ok: no chip pin is tied to two part pins
    TargetRepeated,   // detail = chip pin
    TargetUnknown,    // detail = "<pin>|<target>"
    ChipKnown,        // ok: the app simulates the chip
    ChipUnknown,      // detail = chip id
    PowerOk,          // ok: VCC and GND reach a pin
    NoVcc,
    NoGnd,
    ModelOk,          // ok: the .subckt is there and every node has a pin
    ModelMissing,
    NodeWithoutPin,   // detail = node
    NoPins,
    PinsTogether,     // detail = "<pin>|<pin>": at the same point of the symbol
    FootprintMissing, // PCB later: only a note
};
struct BoxCheckItem {
    bool ok = true;
    BoxCheck code = BoxCheck::PinsNamed;
    std::string detail;
};
std::vector<BoxCheckItem> checkBox(const BoxDefinition& def);

// "Circuito de outros componentes" (telas/Imagem 8): the parts of a circuit
// become a .subckt named `name`; the nets in `ports` (label names) are its
// nodes, in that order. Ground stays the global node 0.
std::string subcktFromCircuit(const Circuit& circuit, const std::string& name, const std::vector<std::string>& ports);

// Marks, on every box part of `circuit`, the pins whose net has no other
// pin. Nets in `keep` (for example the ones a probe reads) count as wired.
void markOpenPins(Circuit& circuit, const NetMap& nets, const std::set<std::string>& keep = {});

// A part with free pins drawn as a box: a microcontroller (chip or a whole
// board made by the user) or a user part made from a .subckt.
class BoxPart final : public Component {
public:
    BoxPart(std::string reference, BoxDefinition def);

    std::string typeId() const override;
    std::unique_ptr<Component> clone() const override;
    std::vector<ParamInfo> parameters() const override;
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double value) override;

    const BoxDefinition* boxDefinition() const override { return &def_; }
    const BoxDefinition& definition() const { return def_; }
    // Replaces the definition; the pins follow the new pin list.
    void setDefinition(BoxDefinition def);
    void setProgram(std::string path) { def_.program = std::move(path); }
    // Pins wired to nothing else in this circuit: they get no driver in the
    // netlist (a chip with 20 free pins would make ngspice several times
    // slower). Set on the circuit about to be simulated (markOpenPins).
    void setOpenPins(std::vector<bool> open) { open_ = std::move(open); }
    bool isOpen(int pin) const { return pin >= 0 && pin < int(open_.size()) && open_[pin]; }

    std::string tiedPins(int pin) const override;
    // What a chip without power is missing, for DiagCode::McuUnpowered:
    // "<minimum>|<usual supply>|<name of the pin that takes it>".
    std::string supplyNeeded() const;

    bool isMicrocontroller() const { return def_.behavior == BoxDefinition::Behavior::Microcontroller; }

    // Lower-case base for the names of the SPICE elements: "u1".
    std::string spiceBase() const;
    // Net of every chip pin (microcontroller): from the part pins that
    // target it, or an internal node "<base>_<pin>" when no pin does.
    // `nodes` are the nets of the part pins, in pin order.
    std::map<std::string, std::string> chipNets(const std::vector<std::string>& nodes) const;
    // Names of the two external sources that drive an I/O pin: the target
    // level (0 = GND, 1 = VCC) and the conductance towards it (S).
    std::string levelSource(const std::string& chipPin) const;
    std::string conductanceSource(const std::string& chipPin) const;
    // I/O pins that are wired (a part pin or the board LED uses them): only
    // these get drivers in the netlist and the co-simulation.
    std::vector<std::string> drivenPins() const;

    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> spiceModelLines() const override;
    void validate(Diagnostics& d) const override;

protected:
    char spicePrefix() const override { return 'X'; }

private:
    std::string supplyTarget() const; // "VIN" on a board with a regulator, else "VCC"
    void rebuildPins();
    BoxDefinition def_;
    std::vector<bool> open_;
};

} // namespace simc

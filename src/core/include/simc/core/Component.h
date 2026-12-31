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

#include "simc/core/Diagnostics.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace simc {

using ComponentId = std::uint64_t;

// A pin as drawn on the symbol.
// Electrical role of a pin. Analog pins are Passive; digital components
// mark their pins as logic inputs or outputs.
enum class PinRole { Passive, Input, Output };

struct PinDef {
    std::string name;   // e.g. "A", "K", "+", "1"
    std::string number; // physical/symbol number, e.g. "1"
    PinRole role = PinRole::Passive;
    // Optional pins (unused microcontroller I/O, AREF...) give no
    // "pino sem ligação" warning when left open.
    bool optional = false;
};

// Reference to one pin of one component inside a Circuit.
struct PinRef {
    ComponentId component = 0;
    int pin = -1;
    bool operator==(const PinRef& o) const { return component == o.component && pin == o.pin; }
    bool operator<(const PinRef& o) const {
        return component != o.component ? component < o.component : pin < o.pin;
    }
};

// Accuracy level chosen per component (see the specification, 4.3).
struct BoxDefinition;

enum class PrecisionLevel { Basic, Intermediate, Advanced };

// A user-editable numeric parameter. The UI translates `key` into a label.
struct ParamInfo {
    std::string key;  // "value", "tolerance", "frequency"...
    std::string unit; // "Ω", "F", "V", "Hz", "%", "s"
};

// Base class for every circuit element.
//
// A component owns two orders of pins:
//  * symbol order: the pins as they appear on the drawing (pins()).
//  * model order: the order the SPICE model expects its nodes in.
// modelPinOrder()[i] is the symbol pin that feeds model node i. Keeping this
// mapping explicit is what prevents the classic "diode in backwards" mistake
// when a vendor model lists its nodes in an unexpected order.
class Component {
public:
    explicit Component(std::string reference);
    virtual ~Component() = default;

    Component(const Component&) = delete;
    Component& operator=(const Component&) = delete;

    ComponentId id() const { return id_; }
    const std::string& reference() const { return reference_; }
    void setReference(std::string r) { reference_ = std::move(r); }

    // Stable identifier of the component kind, e.g. "resistor".
    virtual std::string typeId() const = 0;
    // Identifier of the library entry this component was made from, e.g.
    // "vpulse" for a voltage source with a pulse waveform. Used by the
    // schematic file and by the editor to pick the symbol.
    virtual std::string kindId() const { return typeId(); }

    // Deep copy (same reference, parameters and pin mapping; no id).
    virtual std::unique_ptr<Component> clone() const = 0;

    // Editable parameters, in display order.
    virtual std::vector<ParamInfo> parameters() const { return {}; }
    virtual std::optional<double> parameter(const std::string& key) const;
    // Returns false if the key is unknown or the value is rejected.
    virtual bool setParameter(const std::string& key, double value);
    // For parameters that pick one of a list (LED colour, waveform): the
    // option ids, in order; the value is the index. Empty for numbers.
    virtual std::vector<std::string> choices(const std::string& /*key*/) const { return {}; }
    // Whether the parameter has any effect with the options picked now (a
    // sine has no duty cycle). The others are kept, but not shown.
    virtual bool usesParameter(const std::string& /*key*/) const { return true; }

    // Library entry (folder id) and variant this part was placed from;
    // empty for parts that are not tied to a library component.
    const std::string& libraryId() const { return libraryId_; }
    const std::string& variantId() const { return variantId_; }
    void setLibraryRef(std::string id, std::string variant) {
        libraryId_ = std::move(id);
        variantId_ = std::move(variant);
    }

    PrecisionLevel precision() const { return precision_; }
    void setPrecision(PrecisionLevel p) { precision_ = p; }
    // Levels this part offers (a library component lists them). When the
    // chosen level is not offered, the closest one is used (the lower one
    // on a tie) and the netlist warns.
    bool supports(PrecisionLevel p) const { return levelsMask_ & (1u << int(p)); }
    void setSupportedLevels(const std::vector<PrecisionLevel>& levels);
    PrecisionLevel effectivePrecision() const;
    // Level a parameter belongs to (it only takes effect from that level
    // on), or nullopt when the parameter is always used.
    virtual std::optional<PrecisionLevel> parameterLevel(const std::string& /*key*/) const { return std::nullopt; }

    // Datasheet limits ("vmax", "imax", "pmax", "tjmax"): after a run the
    // app checks them and marks the part as burnt when one is passed.
    const std::map<std::string, double>& limits() const { return limits_; }
    void setLimit(const std::string& key, double value) { limits_[key] = value; }
    void clearLimits() { limits_.clear(); }
    // Min/max range of a parameter from the datasheet ("is" -> {1n, 5n}):
    // Monte Carlo (advanced level) draws values inside it.
    const std::map<std::string, std::pair<double, double>>& spreads() const { return spreads_; }
    void setSpread(const std::string& key, double min, double max) { spreads_[key] = {min, max}; }

    const std::vector<PinDef>& pins() const { return pins_; }
    int pinCount() const { return static_cast<int>(pins_.size()); }
    // Index of the pin with this name or number, or -1.
    int pinIndex(const std::string& nameOrNumber) const;
    // Convenience for wiring: circuit.connect(r1.pin("2"), c1.pin("1")).
    PinRef pin(const std::string& nameOrNumber) const;
    PinRef pin(int index) const { return PinRef{id_, index}; }

    const std::vector<int>& modelPinOrder() const { return modelPinOrder_; }
    // Returns false (and keeps the old mapping) if `order` is not a
    // permutation of the symbol pins.
    bool setModelPinOrder(std::vector<int> order);

    // Parts with free pins drawn as a box (BoxPart): their definition.
    virtual const BoxDefinition* boxDefinition() const { return nullptr; }
    // Pins with the same non-empty name here are tied together inside the
    // part (the GND pins of a board): wiring one of them is enough.
    virtual std::string tiedPins(int /*pin*/) const { return {}; }

    // Ground symbols tie their only pin to SPICE node 0 and emit no element.
    virtual bool isGround() const { return false; }
    // Digital components connect to event-driven (logic) nets.
    virtual bool isDigital() const { return false; }
    // Only joins wires (connectors): no electrical behaviour, on digital nets
    // or on analog ones.
    virtual bool isPassThrough() const { return false; }
    // Measuring instruments (voltmeter, ammeter) placed in the circuit.
    virtual bool isInstrument() const { return false; }
    // Sets an independent source to zero (a voltage source becomes a short,
    // a current source an open circuit), as the ohmmeter needs. Returns
    // false for parts that are not sources.
    virtual bool turnOffSources() { return false; }

    // SPICE element line, without the trailing newline. `nodes` is already
    // in model order. Return an empty string to emit nothing; several lines
    // may be returned separated by '\n'.
    virtual std::string spiceLine(const std::vector<std::string>& nodes) const = 0;
    // Extra lines such as ".model" cards.
    virtual std::vector<std::string> spiceModelLines() const { return {}; }
    // Name SPICE uses for this element ("R1", "V1"). Prefix letter is added
    // when the reference does not already start with it.
    std::string spiceName() const;

    virtual void validate(Diagnostics&) const {}

    // Live control while a microcontroller runs (docs/co-simulacao.md):
    // when set, inputs the user operates (switch, button, potentiometer)
    // read their state from the external source `name` instead of a fixed
    // value, so clicking them does not restart the simulation. Only parts
    // that return true from supportsLiveControl() use it.
    virtual bool supportsLiveControl() const { return false; }
    // The source line must not carry a "dc" value: ngspice would add it to
    // the external one.
    // Value the external source starts with (switch: 0/1, pot: 0..1).
    virtual double liveValue() const { return 0.0; }
    void setLiveSource(std::string name) { liveSource_ = std::move(name); }
    const std::string& liveSource() const { return liveSource_; }
    // Parts with several things to operate (joystick: X, Y, button) have one
    // external source for each, named by liveSourceName(source, index).
    virtual std::vector<double> liveValues() const { return {liveValue()}; }
    static std::string liveSourceName(const std::string& source, std::size_t index) {
        return index == 0 ? source : source + "_" + std::to_string(index);
    }

protected:
    void addPin(std::string name, std::string number, PinRole role = PinRole::Passive);
    void clearPins();
    void setPinOptional(int index, bool optional) { pins_[index].optional = optional; }
    // Copies reference, pin mapping and precision into a freshly built clone.
    void copyBaseInto(Component& target) const;
    virtual char spicePrefix() const = 0;

private:
    friend class Circuit;
    ComponentId id_ = 0;
    std::string reference_;
    std::vector<PinDef> pins_;
    std::vector<int> modelPinOrder_;
    PrecisionLevel precision_ = PrecisionLevel::Basic;
    unsigned levelsMask_ = 7;
    std::map<std::string, double> limits_;
    std::map<std::string, std::pair<double, double>> spreads_;
    std::string libraryId_;
    std::string variantId_;
    std::string liveSource_;
};

} // namespace simc

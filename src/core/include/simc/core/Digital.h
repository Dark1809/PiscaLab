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
#include "simc/core/Logic.h"

#include <utility>
#include <vector>

namespace simc {

// Base of every digital (logic) component.
//
// The same object serves both simulation modes:
//  * Fast: the event-driven simulator calls evaluate() whenever an input
//    changes and applies the outputs after delay().
//  * Accurate: spiceLine() emits XSPICE digital models for ngspice.
class DigitalComponent : public Component {
public:
    explicit DigitalComponent(std::string reference) : Component(std::move(reference)) {}

    bool isDigital() const override { return true; }

    std::vector<int> inputPins() const;
    std::vector<int> outputPins() const;

    // Restores the power-on state (flip-flops start at 0).
    virtual void reset() {}
    // New outputs (in outputPins() order) for the given inputs (in
    // inputPins() order). Sequential parts detect clock edges themselves.
    virtual std::vector<Logic> evaluate(const std::vector<Logic>& inputs) = 0;

    // Pins that decide what the memory of the part does (clock, clear, set,
    // enable, address). With one of them loose nobody can tell what a real
    // part would do: all its outputs read X. A loose data input only spoils
    // what depends on it.
    virtual std::vector<int> controlPins() const { return {}; }

    // Sources produce events on their own (clock, switch).
    virtual bool isSource() const { return false; }
    virtual std::vector<std::pair<double, std::vector<Logic>>> schedule(double /*stop*/) const { return {}; }
    // The events with from < time <= to: what a run without a fixed end
    // asks for, piece by piece.
    virtual std::vector<std::pair<double, std::vector<Logic>>> scheduleBetween(double from, double to) const;

    // Propagation delay (parameter "tpd").
    double delay() const { return tpd_; }

    std::vector<ParamInfo> parameters() const override { return {{"tpd", "s"}}; }
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;

protected:
    char spicePrefix() const override { return 'A'; }
    // Unique, lower-case prefix for internal SPICE node and model names.
    std::string tag() const;
    void copyDigitalInto(DigitalComponent& target) const;

    double tpd_ = 10e-9;
};

// AND, OR, NAND, NOR (two to four inputs), XOR, XNOR, NOT and buffer.
class LogicGate final : public DigitalComponent {
public:
    enum class Function { And, Or, Nand, Nor, Xor, Xnor, Not, Buffer };
    LogicGate(std::string reference, Function f, int inputs = 2);

    Function function() const { return fn_; }
    std::string typeId() const override { return "logic-gate"; }
    std::string kindId() const override;
    std::unique_ptr<Component> clone() const override;
    std::vector<Logic> evaluate(const std::vector<Logic>& in) override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> spiceModelLines() const override;

private:
    Function fn_;
    int inputs_; // 1 for NOT and buffer
};

// Edge-triggered flip-flops (rising clock edge) and the SR latch.
class FlipFlop final : public DigitalComponent {
public:
    enum class Type { D, JK, T, SR };
    FlipFlop(std::string reference, Type t);

    Type type() const { return type_; }
    std::string typeId() const override { return "flip-flop"; }
    std::string kindId() const override;
    std::unique_ptr<Component> clone() const override;
    void reset() override;
    std::vector<int> controlPins() const override;
    std::vector<Logic> evaluate(const std::vector<Logic>& in) override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> spiceModelLines() const override;

private:
    Type type_;
    Logic q_ = Logic::Low;
    Logic lastClock_ = Logic::Unknown;
};

// Synchronous 4-bit binary counter: counts on the rising edge of CLK,
// CLR = 1 clears it at once. Outputs Q0 (LSB) to Q3.
class Counter4 final : public DigitalComponent {
public:
    explicit Counter4(std::string reference);
    std::string typeId() const override { return "counter4"; }
    std::unique_ptr<Component> clone() const override;
    void reset() override;
    std::vector<int> controlPins() const override;
    std::vector<Logic> evaluate(const std::vector<Logic>& in) override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> spiceModelLines() const override;

private:
    int count_ = 0;
    Logic lastClock_ = Logic::Unknown;
};

// 2:1 multiplexer: Y = S ? B : A.
class Mux2 final : public DigitalComponent {
public:
    explicit Mux2(std::string reference);
    std::string typeId() const override { return "mux2"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<Logic> evaluate(const std::vector<Logic>& in) override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> spiceModelLines() const override;
};

// Block built from gates and one-bit memories, as the basic library asks:
// "montados com as portas". Decoders, adders, registers, counters... are all
// described the same way (LogicBlocks.cpp): each operation reads signals and
// drives one or two. The fast mode evaluates that description; the accurate
// mode writes one XSPICE device per operation, so both always agree.
struct LogicOp {
    enum class Fn {
        Inv, Buf, And, Or, Nor, Xor, // in: the inputs; out[0]
        Tri,                         // in: data, enable; out[0]
        Dff,                         // in: d, clock, set, reset; out: q, not q
        Latch,                       // in: d, enable; out: q, not q
        SrLatch,                     // in: s, r, enable; out: q, not q
    } fn;
    std::vector<int> in; // signal numbers, -1 = not used
    std::vector<int> out;
};

struct LogicBlockSpec {
    std::string kind;
    std::string title;  // written on the symbol
    std::string group;  // group of ComponentFactory::kinds()
    int halfWidth = 3;  // of the body, in grid units
    // Pins, clockwise names as drawn: left, bottom (inputs) and right (outputs).
    std::vector<std::string> left, bottom, right;
    std::vector<std::string> nets;    // the pins first, in the order above
    std::vector<LogicOp> ops;
};

class LogicBlock final : public DigitalComponent {
public:
    static const std::vector<LogicBlockSpec>& specs();
    static const LogicBlockSpec* spec(const std::string& kind); // nullptr if unknown
    static std::unique_ptr<LogicBlock> make(const std::string& kind, std::string reference);
    LogicBlock(std::string reference, const LogicBlockSpec& spec);
    std::string typeId() const override { return "logic-block"; }
    std::string kindId() const override { return spec_->kind; }
    std::unique_ptr<Component> clone() const override;
    void reset() override;
    std::vector<int> controlPins() const override;
    std::vector<Logic> evaluate(const std::vector<Logic>& in) override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> spiceModelLines() const override;

private:
    void settle();
    const LogicBlockSpec* spec_; // in specs(), which never changes
    std::vector<Logic> value_;   // of each signal
    std::vector<Logic> clock_;   // last clock seen by each operation
};

// Square-wave clock generator (parameter "frequency", 50 % duty).
class ClockSource final : public DigitalComponent {
public:
    explicit ClockSource(std::string reference, double frequency = 1e3);
    std::string typeId() const override { return "clock"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<Logic> evaluate(const std::vector<Logic>&) override { return {}; }
    bool isSource() const override { return true; }
    std::vector<std::pair<double, std::vector<Logic>>> schedule(double stop) const override;
    std::vector<std::pair<double, std::vector<Logic>>> scheduleBetween(double from, double to) const override;
    std::vector<ParamInfo> parameters() const override { return {{"frequency", "Hz"}}; }
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> spiceModelLines() const override;

private:
    double frequency_;
};

// Fixed logic level, like a switch to VCC or GND (parameter "state": 0/1).
class LogicSwitch final : public DigitalComponent {
public:
    explicit LogicSwitch(std::string reference, bool high = true);
    std::string typeId() const override { return "logic-switch"; }
    std::string kindId() const override { return "lswitch"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<Logic> evaluate(const std::vector<Logic>&) override { return {}; }
    bool isSource() const override { return true; }
    std::vector<std::pair<double, std::vector<Logic>>> schedule(double stop) const override;
    bool supportsLiveControl() const override { return true; }
    double liveValue() const override { return high_ ? 1.0 : 0.0; }
    std::vector<ParamInfo> parameters() const override { return {{"state", ""}}; }
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> spiceModelLines() const override;

private:
    bool high_;
};

// Logic indicator (LED): lights when its input is 1.
class LogicLed final : public DigitalComponent {
public:
    explicit LogicLed(std::string reference);
    std::string typeId() const override { return "logic-led"; }
    std::string kindId() const override { return "lled"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<Logic> evaluate(const std::vector<Logic>&) override { return {}; }
    std::vector<ParamInfo> parameters() const override { return {}; }
    std::string spiceLine(const std::vector<std::string>&) const override { return {}; }
};

// Shows a 4-bit number as a digit, 0 to F: a 7-segment display with the
// decoder inside. Q0 is the bit that is worth 1.
class HexDisplay final : public DigitalComponent {
public:
    explicit HexDisplay(std::string reference);
    std::string typeId() const override { return "logic-hex"; }
    std::string kindId() const override { return "lhex"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<Logic> evaluate(const std::vector<Logic>&) override { return {}; }
    std::vector<ParamInfo> parameters() const override { return {}; }
    std::string spiceLine(const std::vector<std::string>&) const override { return {}; }
};

// Segments a (bit 0) to g (bit 6) that draw a hexadecimal digit.
unsigned sevenSegmentPattern(int digit);

} // namespace simc

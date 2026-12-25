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

#include <optional>
#include <string>
#include <vector>

namespace simc {

// Instruments placed in the circuit (telas/Imagem 2). They load the circuit
// like the real ones: the voltmeter has 10 MOhm of input resistance and the
// ammeter a 0.05 Ohm shunt protected by a 500 mA fuse.
class Meter : public Component {
public:
    explicit Meter(std::string reference);
    bool isInstrument() const override { return true; }
};

class Voltmeter final : public Meter {
public:
    static constexpr double kInputOhms = 10e6;
    static constexpr double kMaxVolts = 1000.0; // above this the display shows OL

    explicit Voltmeter(std::string reference) : Meter(std::move(reference)) {}
    std::string typeId() const override { return "voltmeter"; }
    std::unique_ptr<Component> clone() const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;

protected:
    char spicePrefix() const override { return 'R'; }
};

class Ammeter final : public Meter {
public:
    static constexpr double kShuntOhms = 0.05;
    static constexpr double kFuseAmps = 0.5;

    explicit Ammeter(std::string reference) : Meter(std::move(reference)) {}
    std::string typeId() const override { return "ammeter"; }
    std::unique_ptr<Component> clone() const override;
    // A zero-volt source (it reports the current) in series with the shunt.
    // With the fuse blown the meter is an open circuit.
    std::string spiceLine(const std::vector<std::string>& nodes) const override;

    bool fuseBlown() const { return fuseBlown_; }
    void setFuseBlown(bool b) { fuseBlown_ = b; }

protected:
    char spicePrefix() const override { return 'V'; }

private:
    bool fuseBlown_ = false;
};

// What a meter shows after a simulation, and what is wrong with how it is
// wired. The UI turns `issue` into the messages of telas/Imagem 2.
enum class MeterStatus { NotRun, Ok, Warning, Error, Info };

enum class MeterIssue {
    None,
    AmmeterInParallel,  // shorts the components in `others`; `original` = their current without the meter
    AmmeterOnSource,    // straight across a voltage source: fuse blows
    FuseBlown,          // more than 500 mA through the ammeter
    VoltmeterInSeries,  // `others` = components left with no voltage drop
    ReversedPolarity,   // negative reading; the circuit works normally
    OverRange,          // beyond the largest range: OL
    NoReading,          // the analysis gives no DC value (AC analysis)
};

struct MeterReading {
    std::string reference;
    char unit = 'V';               // 'V' or 'A'
    std::optional<double> value;   // empty when the display shows OL or nothing
    bool overload = false;         // display shows OL
    MeterStatus status = MeterStatus::NotRun;
    MeterIssue issue = MeterIssue::None;
    std::vector<std::string> others; // components involved in the issue
    std::optional<double> original;  // value before the meter changed the circuit
    std::optional<double> circuitCurrent; // current through a voltmeter in series
};

} // namespace simc

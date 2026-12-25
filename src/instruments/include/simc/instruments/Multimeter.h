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

#include "simc/core/Circuit.h"

#include <optional>
#include <string>
#include <vector>

namespace simc::instruments {

// The multimeter panel of telas/Imagem 1: a red lead (DMM+) and a black lead
// (DMM-) touch two points of the circuit without changing it, like the
// oscilloscope probes. The ohmmeter and the diode test are the exception:
// as on the bench they are measured with the circuit switched off, with the
// meter's own test current (see ohmmeterTest).
enum class DmmMode { VoltsDc, VoltsAc, Ohms, AmpsDc, AmpsAc, Diode };

enum class DmmState {
    Reading,   // digits are valid
    Overload,  // "OL": above the range
    NoLeads,   // a lead is missing: the display stays blank, as on a real meter
    NoClamp,   // current modes need a current probe (clamp) in the circuit
    NoData,    // nothing simulated yet, or the analysis has no answer for this mode
};

struct DmmDisplay {
    DmmState state = DmmState::NoData;
    std::string digits; // "3,30", "OL" or "----"
    std::string unit;   // "V", "mV", "kΩ", "mA"...
    double value = 0.0; // in base units (V, A, Ω)
};

// Ranges of a mode, smallest first, in base units. The panel offers "Auto"
// plus these.
std::vector<double> dmmRanges(DmmMode mode);
// Base unit of a mode: "V", "A" or "Ω".
const char* dmmUnit(DmmMode mode);

// Formats a value like a 3½-digit meter (up to 1999 counts): the range sets
// the unit prefix and the decimals ("3,30 V" on the 20 V range). rangeIndex
// 0 means auto range; 1.. picks dmmRanges(mode)[rangeIndex - 1]. A value at
// or above the range shows "OL".
DmmDisplay dmmFormat(DmmMode mode, double value, int rangeIndex = 0);
DmmDisplay dmmBlank(DmmState state);

// Value of a signal at a time (linear interpolation; the last sample when
// time is empty or beyond the end). Used for the DC modes: the meter reads
// the instant shown by the oscilloscope cursor, or the end of the run.
std::optional<double> valueAtTime(const std::vector<double>& time, const std::vector<double>& values, double at);
// True RMS of the AC part (the average removed), time-weighted. 0 for a
// single sample (operating point).
double acRms(const std::vector<double>& time, const std::vector<double>& values);

// Test current of the ohmmeter and of the diode test.
constexpr double kOhmmeterCurrent = 1e-3;
// Resistance of the meter itself across its leads (keeps an open circuit
// solvable; the reading is corrected for it).
constexpr double kOhmmeterLeak = 1e9;
// Diode test: above this the display shows OL (open or reversed diode).
constexpr double kDiodeTestMax = 2.0;

// Ohmmeter / diode test: turns every independent source of the circuit off,
// pushes kOhmmeterCurrent into the red lead and back out of the black one,
// and returns V(red) - V(black) from an operating point. nullopt if the
// simulator failed. Runs ngspice: call it from a worker thread.
std::optional<double> ohmmeterTest(Circuit& circuit, PinRef red, PinRef black);
// Resistance from the test voltage, corrected for kOhmmeterLeak. Infinity
// for an open circuit.
double ohmsFromTest(double volts);

} // namespace simc::instruments

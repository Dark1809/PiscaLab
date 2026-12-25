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

#include <optional>
#include <string>
#include <string_view>

namespace simc {

// Parses a user-entered value with an optional power of ten, SI prefix and
// unit, e.g. "10k", "4,7 uF", "10 µF", "2.2M", "1meg", "100 mV", "1E-3",
// "2x10^-3", "4k7".
//
// Prefixes follow SI, not SPICE: "M" is mega and "m" is milli. "meg" is also
// accepted as mega. Both '.' and ',' are accepted as decimal separators.
// Any trailing unit (Ω, ohm, F, H, V, A, Hz, s, %, rpm...) is ignored.
//
// `plainFactor` is for a field whose label already has a unit: in "If (mA)"
// it is 1e-3, so "10" is 10 mA while "10m", "10 mA" and "100u" say for
// themselves what they are.
std::optional<double> parseValue(std::string_view text, double plainFactor = 1.0);

// Formats a value with an SI prefix: formatValue(10000, "Ω") -> "10 kΩ".
// Units that take no prefix (%, °C, rpm) use a power of ten when the number
// is long ("1E-6 kg·m²"). parseValue() reads back everything written here.
// `decimalSeparator` lets the UI use ',' for pt-BR.
std::string formatValue(double value, std::string_view unit = {},
                        int significantDigits = 4, char decimalSeparator = '.');

// Writes a number in a form SPICE cannot misread (no SI suffixes at all,
// since SPICE reads "M" as milli). Uses up to 15 significant digits.
std::string toSpiceNumber(double value);

} // namespace simc

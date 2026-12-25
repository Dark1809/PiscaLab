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
#include "simc/core/Units.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace simc;
using Catch::Approx;

TEST_CASE("parseValue understands SI prefixes and units", "[units]") {
    CHECK(*parseValue("10k") == Approx(10e3));
    CHECK(*parseValue("1 kΩ") == Approx(1e3));
    CHECK(*parseValue("10 µF") == Approx(10e-6));
    CHECK(*parseValue("10uF") == Approx(10e-6));
    CHECK(*parseValue("4,7n") == Approx(4.7e-9));
    CHECK(*parseValue("2.2M") == Approx(2.2e6));   // SI: M is mega
    CHECK(*parseValue("1meg") == Approx(1e6));
    CHECK(*parseValue("100 mV") == Approx(0.1));   // m is milli
    CHECK(*parseValue("1e-3") == Approx(1e-3));
    CHECK(*parseValue("-5 V") == Approx(-5.0));
    CHECK(*parseValue("20 Hz") == Approx(20.0));
    CHECK(*parseValue("5") == Approx(5.0));
}

TEST_CASE("parseValue rejects garbage", "[units]") {
    CHECK_FALSE(parseValue(""));
    CHECK_FALSE(parseValue("abc"));
    CHECK_FALSE(parseValue("10 xyz"));
}

TEST_CASE("formatValue picks the right prefix", "[units]") {
    CHECK(formatValue(1000, "Ω") == "1 kΩ");
    CHECK(formatValue(10e-6, "F") == "10 µF");
    CHECK(formatValue(3.3, "V", 3, ',') == "3,3 V");
    CHECK(formatValue(0.0017, "A", 3, ',') == "1,7 mA");
    CHECK(formatValue(0, "V") == "0 V");
}

TEST_CASE("toSpiceNumber never uses SI suffixes", "[units]") {
    CHECK(toSpiceNumber(1e-5) == "1e-05");
    CHECK(toSpiceNumber(1000) == "1000");
    CHECK(toSpiceNumber(0.5) == "0.5");
}

TEST_CASE("parseValue understands powers of ten", "[units]") {
    CHECK(parseValue("1E1") == 10.0);
    CHECK(parseValue("1E10") == 1e10);
    CHECK(parseValue("4,7E-3") == 4.7e-3);
    CHECK(parseValue("10 E3 Ω") == 10e3);
    CHECK(parseValue("E-3") == 1e-3);
    CHECK(parseValue("1e+3V") == 1e3);
    CHECK(parseValue("2x10^-3") == 2e-3);
    CHECK(parseValue("2 × 10^6") == 2e6);
    CHECK(parseValue("10^3") == 1e3);
    CHECK(parseValue("−5") == -5.0);
    // The same number, bit by bit, whichever way it is written.
    CHECK(parseValue("10u") == parseValue("10E-6"));
    CHECK(parseValue("4,7u") == parseValue("0,0000047"));
}

TEST_CASE("M is mega and m is milli, whatever the unit", "[units]") {
    CHECK(parseValue("1M") == 1e6);
    CHECK(parseValue("1m") == 1e-3);
    CHECK(parseValue("1 MHz") == 1e6);
    CHECK(parseValue("1 mHz") == 1e-3);
    CHECK(parseValue("1G") == 1e9);
    CHECK(parseValue("1f") == 1e-15);
    CHECK(parseValue("1 F") == 1.0);
}

TEST_CASE("parseValue understands the prefix in the place of the point", "[units]") {
    CHECK(parseValue("4k7") == 4700.0);
    CHECK(parseValue("2M2") == 2.2e6);
    CHECK(parseValue("4u7F") == 4.7e-6);
    CHECK(parseValue("4R7") == 4.7);
    CHECK(parseValue("3V3") == 3.3);
    CHECK_FALSE(parseValue("4,7k7"));
    CHECK_FALSE(parseValue("4k7k"));
}

TEST_CASE("parseValue is not picky about the case of units", "[units]") {
    CHECK(parseValue("10uf") == 10e-6);
    CHECK(parseValue("10kohms") == 10e3);
    CHECK(parseValue("50hz") == 50.0);
    CHECK(parseValue("5 %") == 5.0);
    CHECK(parseValue("25 °C") == 25.0);
    CHECK(parseValue("9000 rpm") == 9000.0);
}

TEST_CASE("parseValue rejects half-typed powers of ten", "[units]") {
    for (const char* t : {"10e", "10E-", "E", "e", "k", "10 x", "2x10^", "2^3", ".E3", "1E999", "10k20 30", "-", "x10^3"}) {
        INFO(t);
        CHECK_FALSE(parseValue(t));
    }
}

TEST_CASE("A field with its own unit takes plain numbers in it", "[units]") {
    CHECK(*parseValue("10", 1e-3) == Approx(10e-3));
    CHECK(*parseValue("1E2", 1e-3) == Approx(100e-3));
    CHECK(parseValue("10m", 1e-3) == 10e-3);
    CHECK(parseValue("10 mA", 1e-3) == 10e-3);
    CHECK(parseValue("100u", 1e-3) == 100e-6);
    CHECK(parseValue("1 A", 1e-3) == 1.0);
}

TEST_CASE("formatValue stays readable where a prefix does not fit", "[units]") {
    CHECK(formatValue(0.5, "%") == "0.5 %");
    CHECK(formatValue(12000, "rpm") == "12000 rpm");
    CHECK(formatValue(2.5e-6, "kg·m²", 4, ',') == "2,5E-6 kg·m²");
    CHECK(formatValue(0.4) == "0.4");
    CHECK(formatValue(1000) == "1000");
    CHECK(formatValue(100000) == "100 k");
    CHECK(formatValue(999.96, "Ω") == "1 kΩ");
    CHECK(formatValue(999.6, "Ω", 3) == "1 kΩ");
    CHECK(formatValue(1e-16, "A") == "0.1 fA");
    CHECK(formatValue(1e18, "Ω") == "1E18 Ω");
}

TEST_CASE("Every parameter of every component reads back what it shows", "[units]") {
    int checked = 0;
    for (const auto& kind : ComponentFactory::kinds()) {
        const auto c = ComponentFactory::create(kind.id, "X1");
        REQUIRE(c);
        for (const auto& info : c->parameters())
            for (double v : {c->parameter(info.key).value_or(0.0), 1e-16, 2.5e-9, 1e-6, 4.7e-4, 0.05, 0.5, 5.0, 330.0, 1e4, 2.2e6, 1e9}) {
                for (char sep : {'.', ','}) {
                    const std::string text = formatValue(v, info.unit, 6, sep);
                    INFO(kind.id << "." << info.key << ": " << text);
                    const auto back = parseValue(text);
                    CHECK(back.value_or(NAN) == Approx(v).epsilon(1e-5));
                }
                ++checked;
            }
    }
    CHECK(checked > 1000);
}

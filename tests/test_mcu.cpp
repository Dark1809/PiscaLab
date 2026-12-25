// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/mcu/SimavrBackend.h"

#include <catch2/catch_test_macros.hpp>

using namespace simc::mcu;

TEST_CASE("SimavrBackend runs blink.hex and toggles D13 (PB5)", "[mcu]") {
    SimavrBackend mcu;
    std::string error;
    REQUIRE(mcu.load(SIMC_EXAMPLES_DIR "/mcu/blink.hex", error));

    auto d13 = [&] {
        for (const auto& p : mcu.pins())
            if (p.name == "PB5") return p;
        return PinState{};
    };
    int toggles = 0;
    bool last = d13().high;
    for (int i = 0; i < 300; ++i) { // 3 s in 10 ms steps
        REQUIRE(mcu.runFor(0.01));
        const PinState p = d13();
        CHECK(p.output);
        if (p.high != last) ++toggles;
        last = p.high;
    }
    CHECK(toggles >= 2);
    CHECK(mcu.time() > 2.9);
}

TEST_CASE("SimavrBackend reports a bad file", "[mcu]") {
    SimavrBackend mcu;
    std::string error;
    CHECK_FALSE(mcu.load("/nonexistent.hex", error));
    CHECK_FALSE(error.empty());
}

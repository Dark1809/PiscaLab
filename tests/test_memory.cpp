// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The memory that lasts without power: the EEPROM of the AVR, and the parts
// of the flash that the programs of the ESP32 and of the STM32 write.
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/Esp32Image.h"
#include "simc/mcu/EspChip.h"
#include "simc/mcu/QemuBackend.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <filesystem>
#include <fstream>

using namespace simc;

namespace {
const std::string kLibrary = SIMC_SOURCE_DIR "/data/biblioteca-basica/";
const std::string kData = SIMC_SOURCE_DIR "/tests/data/";

std::unique_ptr<mcu::McuBackend> chip(const std::string& id, const std::string& program, const ChipMemory* kept = nullptr) {
    std::string error;
    auto b = mcu::createBackend(id, 16e6, program, error, kept);
    INFO(error);
    REQUIRE(b);
    return b;
}

void run(mcu::McuBackend& b, double seconds) {
    const double end = b.time() + seconds;
    while (b.time() < end) REQUIRE(b.runFor(50e-6));
}

bool high(const mcu::McuBackend& b, const std::string& pin) {
    for (const auto& p : b.pins())
        if (p.name == pin) return p.output && p.high;
    FAIL(pin);
    return false;
}
} // namespace

TEST_CASE("AVR: what the program writes in the EEPROM is there in the next run", "[memory]") {
    const std::string program = kLibrary + "atmega328p/exemplos/led-lembra.hex";
    auto first = chip("atmega328p", program);
    first->setInput("PD2", true);
    run(*first, 0.05);
    CHECK_FALSE(high(*first, "PB5"));
    CHECK(first->memory().empty()); // nothing written: like a new chip
    first->setInput("PD2", false);
    run(*first, 0.05);
    first->setInput("PD2", true);
    run(*first, 0.05);
    CHECK(high(*first, "PB5"));
    const ChipMemory kept = first->memory();
    REQUIRE(kept.blocks.size() == 1);
    CHECK(kept.chip == "atmega328p");
    CHECK(kept.blocks.at(0).size() == 1024);
    CHECK(kept.blocks.at(0)[0] == 1);

    auto second = chip("atmega328p", program, &kept);
    second->setInput("PD2", true);
    run(*second, 0.01);
    CHECK(high(*second, "PB5"));
    CHECK(second->memory() == kept);
    // Another program finds the same data: a new upload does not erase it.
    auto other = chip("atmega328p", kLibrary + "atmega328p/exemplos/pisca-led.hex", &kept);
    run(*other, 0.01);
    CHECK(other->memory() == kept);
    // The memory of another chip is not for this one.
    auto small = chip("attiny85", kLibrary + "attiny85/exemplos/pisca-led.hex", &kept);
    run(*small, 0.01);
    CHECK(small->memory().empty());
}

TEST_CASE("STM32: the page of the flash that the program writes is there in the next run", "[memory]") {
    ChipMemory kept;
    for (int i = 1; i <= 3; ++i) {
        auto b = chip("stm32f103c8", kData + "conta-stm32.bin", i > 1 ? &kept : nullptr);
        run(*b, 0.1);
        kept = b->memory();
        INFO(i);
        REQUIRE(kept.blocks.size() == 1);
        CHECK(kept.blocks.begin()->first == 0xFC00);
        CHECK(kept.blocks.begin()->second.size() == 1024);
        CHECK(int(kept.blocks.begin()->second[0]) == i);
    }
}

TEST_CASE("ESP32: where a program keeps its data in the flash", "[memory][esp32]") {
    std::vector<uint8_t> flash;
    std::string error;
    REQUIRE(mcu::buildEsp32Flash(*mcu::espChip("esp32"), kLibrary + "placa-esp32/exemplos/conta-ligadas.bin", flash, error));
    // The table of the Arduino has NVS at 0x9000 and files (SPIFFS) at
    // 0x290000. Not in the list: the state of the updates and the core dump.
    using Area = std::pair<size_t, size_t>;
    CHECK(mcu::esp32DataAreas(flash) == std::vector<Area>{{0x9000, 0xE000}, {0x290000, 0x3F0000}});
    CHECK(mcu::esp32DataAreas(std::vector<uint8_t>(0x10000, 0xFF)).empty());
}

TEST_CASE("ESP32: Preferences counts the times that it was turned on", "[memory][esp32][qemu]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
    // Each family reads its flash through a controller of its own.
    const auto [id, program] = GENERATE(table<std::string, std::string>({
        {"esp32", kLibrary + "placa-esp32/exemplos/conta-ligadas.bin"},
        {"esp32c3", kData + "conta-ligadas-c3.bin"},
        {"esp32s3", kData + "conta-ligadas-s3.bin"},
    }));
    INFO(id);
    ChipMemory kept;
    for (int i = 1; i <= 3; ++i) {
        auto b = chip(id, program, i > 1 ? &kept : nullptr);
        std::string text;
        const std::string says = "Vezes que ligou: " + std::to_string(i) + "\n";
        while (b->time() < 3 && text.find(says) == std::string::npos) {
            REQUIRE(b->runFor(1e-3));
            text += b->serialRead();
        }
        INFO(text);
        REQUIRE(text.find(says) != std::string::npos);
        if (i == 3) {
            // The reset button of the board does not erase it either.
            b->reset();
            text.clear();
            while (b->time() < 3 && text.find("ligou: 4") == std::string::npos) {
                REQUIRE(b->runFor(1e-3));
                text += b->serialRead();
            }
            CHECK(text.find("ligou: 4") != std::string::npos);
        }
        kept = b->memory();
        CHECK(kept.chip == id);
        REQUIRE_FALSE(kept.empty());
        for (const auto& [at, bytes] : kept.blocks) {
            CHECK(at >= 0x9000);
            CHECK(at < 0xE000); // only the settings
            CHECK(bytes.size() == mcu::kEspSector);
        }
    }
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/stm32/ChipData.h"

#include <algorithm>

namespace simc::stm32 {
namespace {

// RM0008, "Alternate function I/O and debug configuration": TIM1..TIM4,
// USART1..3, I2C and SPI, for the pins of the chips up to 128 KB.
const std::vector<ChipData::Route>& mediumDensityRoutes() {
    constexpr std::uint32_t kSpi1 = 1, kI2c1 = 1u << 1, kUsart1 = 1u << 2, kUsart2 = 1u << 3, kUsart3 = 3u << 4, kTim1 = 3u << 6,
                            kTim3 = 3u << 10, kTim4 = 1u << 12;
    static const std::vector<ChipData::Route> all{
        // TIM1: 0 none, 1 partial, 3 full
        {"TIM1_ETR", "PA12", 1u << 7, 0}, {"TIM1_CH1", "PA8", 1u << 7, 0}, {"TIM1_CH2", "PA9", 1u << 7, 0},
        {"TIM1_CH3", "PA10", 1u << 7, 0}, {"TIM1_CH4", "PA11", 1u << 7, 0},
        {"TIM1_BKIN", "PB12", kTim1, 0}, {"TIM1_CH1N", "PB13", kTim1, 0}, {"TIM1_CH2N", "PB14", kTim1, 0}, {"TIM1_CH3N", "PB15", kTim1, 0},
        {"TIM1_BKIN", "PA6", kTim1, 1u << 6}, {"TIM1_CH1N", "PA7", kTim1, 1u << 6}, {"TIM1_CH2N", "PB0", kTim1, 1u << 6},
        {"TIM1_CH3N", "PB1", kTim1, 1u << 6},
        {"TIM1_ETR", "PE7", kTim1, kTim1}, {"TIM1_CH1", "PE9", kTim1, kTim1}, {"TIM1_CH2", "PE11", kTim1, kTim1},
        {"TIM1_CH3", "PE13", kTim1, kTim1}, {"TIM1_CH4", "PE14", kTim1, kTim1}, {"TIM1_BKIN", "PE15", kTim1, kTim1},
        {"TIM1_CH1N", "PE8", kTim1, kTim1}, {"TIM1_CH2N", "PE10", kTim1, kTim1}, {"TIM1_CH3N", "PE12", kTim1, kTim1},
        // TIM2: bit 8 moves channels 1 and 2, bit 9 moves 3 and 4
        {"TIM2_CH1", "PA0", 1u << 8, 0}, {"TIM2_ETR", "PA0", 1u << 8, 0}, {"TIM2_CH2", "PA1", 1u << 8, 0},
        {"TIM2_CH1", "PA15", 1u << 8, 1u << 8}, {"TIM2_ETR", "PA15", 1u << 8, 1u << 8}, {"TIM2_CH2", "PB3", 1u << 8, 1u << 8},
        {"TIM2_CH3", "PA2", 1u << 9, 0}, {"TIM2_CH4", "PA3", 1u << 9, 0},
        {"TIM2_CH3", "PB10", 1u << 9, 1u << 9}, {"TIM2_CH4", "PB11", 1u << 9, 1u << 9},
        // TIM3: 0 none, 2 partial, 3 full
        {"TIM3_CH1", "PA6", kTim3, 0}, {"TIM3_CH2", "PA7", kTim3, 0}, {"TIM3_CH3", "PB0", kTim3, 0}, {"TIM3_CH4", "PB1", kTim3, 0},
        {"TIM3_CH1", "PB4", kTim3, 2u << 10}, {"TIM3_CH2", "PB5", kTim3, 2u << 10}, {"TIM3_CH3", "PB0", kTim3, 2u << 10},
        {"TIM3_CH4", "PB1", kTim3, 2u << 10},
        {"TIM3_CH1", "PC6", kTim3, kTim3}, {"TIM3_CH2", "PC7", kTim3, kTim3}, {"TIM3_CH3", "PC8", kTim3, kTim3}, {"TIM3_CH4", "PC9", kTim3, kTim3},
        {"TIM4_CH1", "PB6", kTim4, 0}, {"TIM4_CH2", "PB7", kTim4, 0}, {"TIM4_CH3", "PB8", kTim4, 0}, {"TIM4_CH4", "PB9", kTim4, 0},
        {"TIM4_CH1", "PD12", kTim4, kTim4}, {"TIM4_CH2", "PD13", kTim4, kTim4}, {"TIM4_CH3", "PD14", kTim4, kTim4}, {"TIM4_CH4", "PD15", kTim4, kTim4},
        {"USART1_TX", "PA9", kUsart1, 0}, {"USART1_TX", "PB6", kUsart1, kUsart1},
        {"USART2_TX", "PA2", kUsart2, 0}, {"USART2_TX", "PD5", kUsart2, kUsart2},
        {"USART3_TX", "PB10", kUsart3, 0}, {"USART3_TX", "PC10", kUsart3, 1u << 4}, {"USART3_TX", "PD8", kUsart3, kUsart3},
        {"I2C1_SCL", "PB6", kI2c1, 0}, {"I2C1_SDA", "PB7", kI2c1, 0}, {"I2C1_SCL", "PB8", kI2c1, kI2c1}, {"I2C1_SDA", "PB9", kI2c1, kI2c1},
        {"I2C2_SCL", "PB10", 0, 0}, {"I2C2_SDA", "PB11", 0, 0},
        {"SPI1_NSS", "PA4", kSpi1, 0}, {"SPI1_SCK", "PA5", kSpi1, 0}, {"SPI1_MISO", "PA6", kSpi1, 0}, {"SPI1_MOSI", "PA7", kSpi1, 0},
        {"SPI1_NSS", "PA15", kSpi1, kSpi1}, {"SPI1_SCK", "PB3", kSpi1, kSpi1}, {"SPI1_MISO", "PB4", kSpi1, kSpi1}, {"SPI1_MOSI", "PB5", kSpi1, kSpi1},
        {"SPI2_NSS", "PB12", 0, 0}, {"SPI2_SCK", "PB13", 0, 0}, {"SPI2_MISO", "PB14", 0, 0}, {"SPI2_MOSI", "PB15", 0, 0},
        {"MCO", "PA8", 0, 0},
    };
    return all;
}

std::vector<std::string> lqfp48Pins() {
    std::vector<std::string> v;
    for (char port : {'A', 'B'})
        for (int i = 0; i < 16; ++i) v.push_back(std::string("P") + port + std::to_string(i));
    for (int i = 13; i < 16; ++i) v.push_back("PC" + std::to_string(i));
    return v;
}

std::vector<ChipData> makeChips() {
    ChipData c;
    c.id = "stm32f103c8";
    c.pins = lqfp48Pins();
    c.routes = mediumDensityRoutes();
    c.peripherals = {"TIM1", "TIM2", "TIM3", "TIM4", "USART1", "USART2", "USART3", "I2C1", "I2C2", "SPI1", "SPI2", "ADC1", "ADC2", "DMA1"};
    std::vector<ChipData> v{c};
    c.id = "stm32f103cb"; // the same chip with twice the flash
    c.flashBytes = 128 * 1024;
    v.push_back(c);
    return v;
}

} // namespace

bool ChipData::has(const std::string& peripheral) const {
    return std::find(peripherals.begin(), peripherals.end(), peripheral) != peripherals.end();
}

const std::vector<ChipData>& chips() {
    static const std::vector<ChipData> all = makeChips();
    return all;
}

const ChipData* chip(const std::string& id) {
    for (const auto& c : chips())
        if (c.id == id) return &c;
    return nullptr;
}

} // namespace simc::stm32

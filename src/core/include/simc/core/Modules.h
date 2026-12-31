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

#include "simc/core/GenericParts.h"

#include <string>
#include <vector>

namespace simc {

// Modules that a program reads (docs/modulos.md), as kinds of GenericPart:
//   keypad4x4   16 keys between 4 rows and 4 columns; only contacts
//   hcsr04      ultrasonic distance sensor: VCC, TRIG, ECHO, GND
//   dht11       temperature and humidity, one data wire: VCC, DATA, GND
// The sensors answer in times of microseconds, so the co-simulation works
// them (simc/sim/Sensor.h); without a chip or anything live they stay quiet.
bool isKeypadKind(const std::string& kind);
bool isSensorKind(const std::string& kind);

// Modules on an I2C bus, with four pins each (simc/sim/BusModule.h):
//   bmp280        pressure and temperature
//   mpu6050       accelerometer and gyroscope
//   bh1750        light
//   ds3231        clock with a battery
//   eeprom24c32   memory of 4 KB
bool isBusModuleKind(const std::string& kind);

// SD card on a board with 3.3 V regulator and level shifter (simc/sim/SdCard.h):
// GND, VCC, MISO, MOSI, SCK, CS.
bool isSdCardKind(const std::string& kind);

// Label of each key, row by row from the top left. The parameter "keys" has
// one bit for each, in this order.
const std::vector<std::string>& keypadLabels();

// Farther than this the HC-SR04 gets no echo back (cm).
inline constexpr double kUltrasonicReach = 400.0;

// Source that turns the output of a sensor on, from its live source.
std::string sensorOutput(const std::string& liveSource);

std::vector<GenericPart::Spec> moduleSpecs();
// Lines of a sensor or keypad in the netlist while it is live.
std::string liveModuleLines(const std::string& kind, const std::string& name, const std::vector<std::string>& nodes,
                            const std::string& liveSource);

} // namespace simc

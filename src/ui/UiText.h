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
#include "simc/core/Meters.h"
#include "simc/core/Schematic.h"

#include <QCoreApplication>
#include <QString>

namespace simc::ui {

// Translated names shown to the user for kinds and parameters.
class UiText {
    Q_DECLARE_TR_FUNCTIONS(UiText)
public:
    static QString kindName(const std::string& kindId);
    static QString parameterName(const std::string& key);
    // Name of a SPICE model parameter as written in datasheets ("Is", "Cjo").
    static QString spiceName(const std::string& key);
    // What the parameter changes in the circuit (Imagem 3).
    static QString parameterEffect(const std::string& key);
    static QString parameterHelp(const std::string& key);
    // How values can be typed (10k, 1E-3...): one line, and the full table.
    static QString notationHelp();
    static QString notationTable();
    // A number of the datasheet tables, named for the kind of part ("vmax" of a
    // diode is the reverse voltage, of a transistor Vce or Vds).
    static QString datasheetName(const std::string& key, const std::string& base);
    // Label of one option of a choice parameter ("red" -> "vermelho").
    static QString choiceName(const std::string& key, const std::string& option);
    // Short value shown next to the symbol: "1 kΩ", "0–5 V · 20 Hz".
    // What a sensor measures now: "25 cm", "60 %".
    static QString sensorValue(const std::string& key, double value);
    static QString valueText(const Component& c);
    // Short text of a generator: "12V", "5V 1kHz", "5V 1kHz 50%".
    static QString generatorLabel(const Component& c);
    static QString format(double value, const std::string& unit, int digits = 4);
    // Simulated time that may be long: "12,5 s", "2 min 05 s", "1 h 02 min 05 s".
    static QString duration(double seconds);
    // Of a sheet, by its place; "Folha 2" when it has none.
    static QString pageName(const Schematic& s, int index);
    // A size in points of the grid, and on paper when there is a sheet.
    static QString noteSize(int width, int height, const DrawingSheet& sheet);

    // Multimeter display: "3,00 mA", "-6,00 V", "OL", "—" before running.
    static QString meterDisplay(const MeterReading& r);
    // Short title and full message (what is wrong and how to fix it) for a
    // meter, with the texts of telas/Imagem 2.
    static QString meterTitle(const MeterReading& r);
    static QString meterMessage(const MeterReading& r);
};

} // namespace simc::ui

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

#include <memory>
#include <string>
#include <vector>

namespace simc {
class Component;
}

namespace simc::importer {

// Reading a SPICE file of the user (telas/Imagem 5): the .model and
// .subckt it defines, the nodes of each .subckt, and what to warn about
// (encrypted, depends on other files, the vendor says the model pin order
// is not the package pin order). The file stays on the user's computer.
struct FoundModel {
    enum class Kind { Model, Subckt } kind = Kind::Model;
    std::string name;               // as in the file
    std::string type;               // .model type in upper case: D, NPN, PNP, NMOS, PMOS, NJF, PJF...
    std::vector<std::string> nodes; // .subckt nodes, in order
    std::vector<std::string> lines; // the block, as in the file
};

struct ScanResult {
    std::vector<FoundModel> models;
    bool encrypted = false;
    std::vector<std::string> includes; // .include / .lib lines: other files it needs
    std::vector<std::string> pinNotes; // comments that talk about the pin order
};

ScanResult scanSpice(const std::string& text);

// The text to put in a netlist for model `index`: its block plus the
// top-level .model / .subckt blocks it uses.
std::string modelText(const ScanResult& scan, int index);

// Which kind of part fits ("diode", "npn", "nmos"...), or empty when the
// user must choose (a .subckt does not say).
std::string suggestedBase(const FoundModel& m);

// Polarity test (telas/Imagem 5): +1 V through 1 kΩ on the anode (diode)
// or on base and collector (BJT), then the same reversed. The part must
// conduct the right way. Uses ngspice, so it also tells whether ngspice
// understands the file.
struct PolarityResult {
    bool ran = false;      // false: the simulator failed (see error) or the kind has no test
    bool supported = true; // false: no test for this kind of part (yet)
    bool ok = false;       // conducts the right way
    bool reversed = false; // conducts the wrong way: pins swapped
    double forward = 0;    // A, with the right polarity
    double reverse = 0;    // A, reversed
    std::string error;     // first simulator error line
};
PolarityResult polarityTest(const Component& part);

} // namespace simc::importer

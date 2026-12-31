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

#include <string>
#include <vector>

namespace simc {

// The core has no Qt and no translations. It reports problems as codes plus
// the names involved; the UI turns each code into a translated message that
// says what is wrong and how to fix it.
enum class DiagCode {
    UnconnectedPin,      // subject = "R1", detail = pin name
    NoGround,            // the circuit has no ground symbol
    NetWithoutGroundPath,// subject = net name: no DC path to ground (not yet detected)
    DuplicateReference,  // subject = reference used more than once
    InvalidValue,        // subject = reference, detail = parameter name
    ConflictingLabels,   // two names on one net: subject = the one shown, detail = the other
    InvalidPinMapping,   // subject = reference
    UnknownSource,       // subject = source reference used by a DC sweep
    EmptyCircuit,
    SimulatorError,      // detail = text reported by the simulator
    SimulatorStopped,
    AnalogIgnoredInFastMode, // fast digital mode skipped analog parts
    TooManyEvents,           // fast digital mode hit its event limit
    PrecisionNotAvailable,   // subject = reference, detail = "<chosen>><used>" (0 basic, 1 intermediate, 2 advanced)
    LimitExceeded,           // subject = reference, detail = "<limit key>|<value>|<limit>"
    ParameterNotInformed,    // subject = reference or part number, detail = parameter key
    NoProgram,               // subject = microcontroller reference: no .hex/.elf chosen
    ProgramError,            // subject = reference, detail = why the program did not load
    McuUnpowered,            // subject = reference, detail = "<minimum>|<usual supply>|<pin>": VCC stayed too low
    McuOvervoltage,          // subject = reference, detail = "<pin>|<value>|<limit>"
    McuStopped,              // subject = reference, detail = time (s): the chip simulator stopped
    // Clock of an AVR, chosen by its fuses (AvrClock.h). subject = reference.
    McuCrystalWiring,        // a crystal on only one of the XTAL pins: does not run
    McuWrongCrystal,         // detail = "<crystal>|<lowest>|<highest>" (Hz): does not run
    McuCrystalRange,         // the same, and it runs
    McuCrystalCaps,          // detail = reference of the crystal
    McuClockGuessed,         // detail = Hz: XTAL1 has a signal of unknown frequency
    McuBadFuse,              // detail = low fuse: reserved, or not simulated; does not run
    McuTooFast,              // detail = "<clock>|<limit>" (Hz)
    McuNoRadio,              // subject = reference, detail = chip: the program needs Wi-Fi or Bluetooth
    DisplayUnpowered,        // subject = reference, detail = usual supply (V)
    DisplayNoContrast,       // subject = reference: the V0 pin of an LCD hides the text
    DisplaySilent,           // subject = reference: no program sets it up
    DisplayWrongAddress,     // subject = reference, detail = "address called|address of the display"
    DisplaySwappedWires,     // subject = reference: SDA and SCL are swapped
    DisplayOldSimulator,     // subject = reference: the ESP32 simulator is older than the displays
    DisplayOnlyReads,        // subject = reference: RW is high, so the LCD takes nothing
    SensorUnpowered,         // subject = reference, detail = usual supply (V)
    MemoryOldSimulator,      // subject = reference: the ESP32 simulator cannot read back what the program writes in the flash
    KeypadOldSimulator,      // subject = reference: the ESP32 simulator is older than the keypad
    BusSilent,               // subject = reference: no program called this I2C module
    BusWrongAddress,         // as DisplayWrongAddress
    BusSwappedWires,         // subject = reference: SDA and SCL are swapped
    WiresOldSimulator,       // subject = reference: the ESP32 simulator is older than what answers on its wires
    CardSilent,              // subject = reference: no program starts this SD card
    CardWrongPins,           // subject = reference: MOSI, MISO or SCK not on the pins of the SPI hardware
    CardOnlyAvr,             // subject = reference: on a chip whose SPI does not read it
    DisplayTooHigh,          // subject = reference, detail = volts on the signal pins of a 3.3 V display
    ModelMissing,            // subject = reference: a user part without its .subckt
};

enum class Severity { Warning, Error };

struct Diagnostic {
    Severity severity = Severity::Warning;
    DiagCode code = DiagCode::SimulatorError;
    std::string subject;
    std::string detail;
};

class Diagnostics {
public:
    void warn(DiagCode c, std::string subject = {}, std::string detail = {}) {
        items_.push_back({Severity::Warning, c, std::move(subject), std::move(detail)});
    }
    void error(DiagCode c, std::string subject = {}, std::string detail = {}) {
        items_.push_back({Severity::Error, c, std::move(subject), std::move(detail)});
    }
    const std::vector<Diagnostic>& items() const { return items_; }
    bool hasErrors() const {
        for (const auto& d : items_)
            if (d.severity == Severity::Error) return true;
        return false;
    }
    bool contains(DiagCode c) const {
        for (const auto& d : items_)
            if (d.code == c) return true;
        return false;
    }
    void append(const Diagnostics& other) {
        items_.insert(items_.end(), other.items_.begin(), other.items_.end());
    }
    void clear() { items_.clear(); }

private:
    std::vector<Diagnostic> items_;
};

} // namespace simc

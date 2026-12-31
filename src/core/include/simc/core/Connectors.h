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

namespace simc {

// Connectors of a board: pin headers, sockets, screw terminals, plugs and
// jacks. Each kind is a table entry. Kinds of variable size have the
// parameter "pins" (pins per row); pin 1 stays where it is when it changes, so
// the wires already drawn stay on their pins.
//
// A connector does nothing in the simulation, except the power ones (DC jack
// and USB-C): with the source plugged in they supply the circuit.
struct ConnectorSpec {
    std::string kind;                  // always starts with "conn-"
    std::vector<std::string> pins;     // names, when their number is fixed
    int rows = 1;                      // of the variable ones
    int least = 0, most = 0, usual = 0; // pins per row; 0: fixed
    bool supply = false;               // first pin +, second pin -
};

class Connector final : public Component {
public:
    static const std::vector<ConnectorSpec>& specs();
    static const ConnectorSpec* spec(const std::string& kind);

    Connector(const ConnectorSpec& spec, std::string reference);
    std::string typeId() const override { return spec_->kind; }
    std::unique_ptr<Component> clone() const override;
    std::vector<ParamInfo> parameters() const override;
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double value) override;
    std::vector<std::string> choices(const std::string& key) const override;
    bool usesParameter(const std::string& key) const override;
    bool turnOffSources() override;
    bool isPassThrough() const override { return !spec_->supply; }
    std::string spiceLine(const std::vector<std::string>& nodes) const override;

    int rows() const { return spec_->rows; }
    // Supplies the circuit now: a power connector with its source plugged in.
    bool supplies() const { return spec_->supply && plug_ == 0.0; }
    double supplyVoltage() const { return voltage_; }

protected:
    char spicePrefix() const override { return 'V'; }

private:
    void makePins(int perRow);
    const ConnectorSpec* spec_;
    int perRow_ = 0;
    double voltage_ = 0.0;
    double plug_ = 0.0; // index in choices("plug"): 0 = plugged in
};

} // namespace simc

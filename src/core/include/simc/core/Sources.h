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

#include <variant>

namespace simc {

struct DcWave {
    double value = 0.0;
};

// SPICE PULSE(v1 v2 delay rise fall width period).
struct PulseWave {
    double v1 = 0.0, v2 = 5.0;
    double delay = 0.0, rise = 1e-9, fall = 1e-9;
    double width = 1e-3, period = 2e-3;
};

// SPICE SIN(offset amplitude frequency delay damping phase).
struct SineWave {
    double offset = 0.0, amplitude = 1.0, frequency = 1e3;
    double delay = 0.0, damping = 0.0, phaseDeg = 0.0;
};

using Waveform = std::variant<DcWave, PulseWave, SineWave>;

// Independent source. Pins: "+" (pin 0) and "-" (pin 1).
class IndependentSource : public Component {
public:
    IndependentSource(std::string reference, Waveform w);

    const Waveform& waveform() const { return waveform_; }
    void setWaveform(Waveform w) { waveform_ = std::move(w); }

    // Small-signal magnitude/phase used by AC analysis (0 = not an AC input).
    double acMagnitude() const { return acMag_; }
    double acPhaseDeg() const { return acPhase_; }
    void setAc(double magnitude, double phaseDeg = 0.0) { acMag_ = magnitude; acPhase_ = phaseDeg; }

    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    void validate(Diagnostics& d) const override;

    std::vector<ParamInfo> parameters() const override;
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;

    // Value used at the operating point (t = 0).
    double dcValue() const;
    bool turnOffSources() override {
        waveform_ = DcWave{0.0};
        acMag_ = 0.0;
        return true;
    }

protected:
    // "V" or "A".
    virtual const char* unit() const = 0;
    void copySourceInto(IndependentSource& target) const;

private:
    Waveform waveform_;
    double acMag_ = 0.0;
    double acPhase_ = 0.0;
};

class VoltageSource final : public IndependentSource {
public:
    explicit VoltageSource(std::string reference, Waveform w = DcWave{5.0})
        : IndependentSource(std::move(reference), std::move(w)) {}
    std::string typeId() const override { return "voltage-source"; }
    std::string kindId() const override;
    std::unique_ptr<Component> clone() const override;

protected:
    char spicePrefix() const override { return 'V'; }
    const char* unit() const override { return "V"; }
};

// Current flows from "+" through the source to "-" (SPICE convention: the
// source pushes current out of "-" into the external circuit).
class CurrentSource final : public IndependentSource {
public:
    explicit CurrentSource(std::string reference, Waveform w = DcWave{1e-3})
        : IndependentSource(std::move(reference), std::move(w)) {}
    std::string typeId() const override { return "current-source"; }
    std::string kindId() const override;
    std::unique_ptr<Component> clone() const override;

protected:
    char spicePrefix() const override { return 'I'; }
    const char* unit() const override { return "A"; }
};

} // namespace simc

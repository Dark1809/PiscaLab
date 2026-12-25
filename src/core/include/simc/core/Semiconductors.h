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

#include <optional>

namespace simc {

// Generic semiconductors of the basic library: SPICE default parameters,
// a starting point to duplicate and adjust (the parameter editor and the
// datasheet variants come in Phase 5).
//
// Each one carries the main model parameters, starting at the SPICE
// defaults, so that a copy saved in "Minha biblioteca" can be adjusted
// with values taken from a datasheet.
class Semiconductor : public Component {
public:
    struct ModelParam {
        const char* key;  // SPICE parameter name, lower case ("is", "bf")
        const char* unit; // "A", "V", "Ω", "F", "s", "A/V²", "1/V", ""
        double spiceDefault;
        bool inModel = true; // false: used by the app only (LED colour, temperature)
        // Level from which the parameter is used (specification 4.3):
        // basic = the few numbers an ideal part needs, intermediate = the
        // main datasheet parameters, advanced = temperature behaviour.
        PrecisionLevel level = PrecisionLevel::Basic;
        bool omitZero = false; // 0 means "not set" (SPICE then uses infinity)
    };

    Semiconductor(std::string reference, std::vector<ModelParam> params);

    // A model from a file of the user (a manufacturer .model or .subckt,
    // telas/Imagem 5). It is the advanced level: at that level the netlist
    // uses this text instead of the parameters; below it, the parameters.
    struct ExternalModel {
        std::string name;    // .model or .subckt name, as in the file
        bool subckt = false; // .subckt: the element is "X... <nodes> name"
        std::string text;    // the block (and the models it uses), as in the file
    };
    void setExternalModel(std::optional<ExternalModel> m) { ext_ = std::move(m); }
    const std::optional<ExternalModel>& externalModel() const { return ext_; }
    bool usesExternalModel() const;
    bool usesExternalSubckt() const { return usesExternalModel() && ext_->subckt; }
    std::vector<std::string> spiceModelLines() const override;
    std::vector<ParamInfo> parameters() const override;
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double value) override;
    std::optional<PrecisionLevel> parameterLevel(const std::string& key) const override;
    // The model's own default for a parameter (what SPICE uses when the
    // card leaves it out).
    std::optional<double> defaultValue(const std::string& key) const;
    // Junction temperature of this part in °C (advanced level; 27 otherwise).
    double temperature() const;

protected:
    std::string modelName() const; // "m_d1", or the name of the external .model
    std::string subcktLine(const std::vector<std::string>& nodes) const;
    // " temp=85" on the element line at the advanced level, when the part
    // has its own temperature.
    std::string instanceTemperature() const;
    virtual std::string spiceModelType() const = 0;
    // Parameters left out of the .model card when they hold this value
    // (0 for "not set", such as the breakdown voltage of a plain diode).
    virtual bool omitWhenZero(const std::string&) const { return false; }
    void copyModelInto(Semiconductor& target) const {
        target.values_ = values_;
        target.ext_ = ext_;
    }
    void setRaw(const std::string& key, double value);

private:
    std::vector<ModelParam> params_;
    std::vector<double> values_;
    std::optional<ExternalModel> ext_;
};

// Diode: symbol pins A (anode), K (cathode). The style only changes the
// drawing and the starting parameters: a zener is a diode with a breakdown
// voltage, a Schottky one with a large Is, an LED one with a high Vf.
class Diode final : public Semiconductor {
public:
    enum class Style { Standard, Zener, Schottky, Led };
    // LED colours: index of the "color" parameter.
    enum LedColor { Red, Green, Blue, Yellow, White, LedColorCount };

    explicit Diode(std::string reference, Style style = Style::Standard);
    std::string typeId() const override { return "diode"; }
    std::string kindId() const override;
    std::unique_ptr<Component> clone() const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    std::vector<std::string> choices(const std::string& key) const override;
    bool setParameter(const std::string& key, double value) override;
    Style style() const { return style_; }

    // Diode equation with series resistance: current for a voltage across
    // the diode (used to light LEDs from node voltages).
    double currentAt(double volts) const;
    // LED forward voltage at 10 mA for each colour (generic values).
    static double ledForwardVoltage(int color);

protected:
    char spicePrefix() const override { return usesExternalSubckt() ? 'X' : 'D'; }
    std::string spiceModelType() const override { return "D"; }
    bool omitWhenZero(const std::string& key) const override { return key == "bv" || key == "ibv"; }

private:
    Style style_;
};

// Bipolar transistor: symbol pins B, C, E; SPICE order C B E.
class Bjt final : public Semiconductor {
public:
    Bjt(std::string reference, bool pnp);
    std::string typeId() const override { return pnp_ ? "pnp" : "npn"; }
    std::unique_ptr<Component> clone() const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    bool isPnp() const { return pnp_; }

protected:
    char spicePrefix() const override { return usesExternalSubckt() ? 'X' : 'Q'; }
    std::string spiceModelType() const override { return pnp_ ? "PNP" : "NPN"; }

private:
    bool pnp_;
};

// MOSFET (level 1): symbol pins G, D, S; SPICE order D G S B, body tied to S.
class Mosfet final : public Semiconductor {
public:
    Mosfet(std::string reference, bool pChannel);
    std::string typeId() const override { return p_ ? "pmos" : "nmos"; }
    std::unique_ptr<Component> clone() const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;

protected:
    char spicePrefix() const override { return usesExternalSubckt() ? 'X' : 'M'; }
    std::string spiceModelType() const override { return p_ ? "PMOS" : "NMOS"; }

private:
    bool p_;
};

// JFET: symbol pins G, D, S; SPICE order D G S.
class Jfet final : public Semiconductor {
public:
    Jfet(std::string reference, bool pChannel);
    std::string typeId() const override { return p_ ? "pjf" : "njf"; }
    std::unique_ptr<Component> clone() const override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;

protected:
    char spicePrefix() const override { return usesExternalSubckt() ? 'X' : 'J'; }
    std::string spiceModelType() const override { return p_ ? "PJF" : "NJF"; }

private:
    bool p_;
};

// Switch and push button (telas/Imagem 7, "Chaves"): ideal, open or closed.
// The button is momentary: closed only while held during the simulation.
class AnalogSwitch final : public Component {
public:
    static constexpr double kOnOhms = 1e-3;
    static constexpr double kOffOhms = 1e9;
    AnalogSwitch(std::string reference, bool momentary);
    std::string typeId() const override { return momentary_ ? "button" : "switch"; }
    std::unique_ptr<Component> clone() const override;
    std::vector<ParamInfo> parameters() const override { return {{"state", ""}}; }
    std::optional<double> parameter(const std::string& key) const override;
    bool setParameter(const std::string& key, double v) override;
    std::string spiceLine(const std::vector<std::string>& nodes) const override;
    bool closed() const { return closed_; }
    bool supportsLiveControl() const override { return true; }
    double liveValue() const override { return closed_ ? 1.0 : 0.0; }
    bool momentary() const { return momentary_; }

protected:
    char spicePrefix() const override { return 'R'; }

private:
    bool momentary_;
    bool closed_ = false;
};

} // namespace simc

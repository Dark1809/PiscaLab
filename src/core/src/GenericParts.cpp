// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/GenericParts.h"
#include "simc/core/Displays.h"
#include "simc/core/Modules.h"
#include "simc/core/SignalWave.h"
#include "simc/core/Units.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace simc {

namespace {

std::string n(double v) { return toSpiceNumber(v); }

// Generic transistor models used inside the thyristors (ours, CC0). The
// transistors start "off" in the operating point: a thyristor has two
// stable states and, without a trigger, it must start blocking.
const char* kThyristorModels =
    ".model qn NPN (bf=50 is=1e-14 cje=10p cjc=10p tf=10n)\n.model qp PNP (bf=20 is=1e-14 cje=10p cjc=10p tf=10n)\n";

std::vector<GenericPart::Spec> buildSpecs() {
    using V = GenericPart::Values;
    std::vector<GenericPart::Spec> s;

    // --- Thyristors (two-transistor models, approximate) ---
    s.push_back({"scr", "SCR", {"A", "K", "G"}, {{"rgk", "Ω", 1e3, 1.0, 1e7}}, nullptr, [](const V& v) {
                     return std::string("Qp p3 x p1 qp off\nQn x p3 p2 qn off\nRgk p3 p2 ") + n(v[0]) +
                            "\nRx x p1 " + n(v[0]) + "\nRoff p1 p2 1e9\n" + kThyristorModels;
                 }});
    // TRIAC: two SCRs in antiparallel. Positive gate (to MT1) fires the one
    // that conducts MT2 -> MT1; negative gate fires the other one. The
    // anode-side bases have no resistor: with one, the reverse-biased SCR
    // would leak into the shared gate and fire the other one by itself.
    s.push_back({"triac", "TR", {"MT1", "MT2", "G"}, {{"rgk", "Ω", 1e3, 1.0, 1e7}}, nullptr, [](const V& v) {
                     const std::string r = n(v[0]);
                     return "Rg1 p3 g1 10\nRg2 p3 g2 10\n"
                            "Qa g1 x1 p2 qp off\nQb x1 g1 p1 qn off\nRk1 g1 p1 " + r + "\n"
                            "Qc y1 g2 p1 qp off\nQd g2 y1 p2 qn off\nRk2 g2 p1 " + r + "\n"
                            "Roff p1 p2 1e9\n" + kThyristorModels;
                 }});
    // DIAC: the same pair, fired by a breakdown at the breakover voltage.
    s.push_back({"diac", "D", {"1", "2"}, {{"vbo", "V", 32.0, 5.0, 300.0}}, nullptr, [](const V& v) {
                     return std::string(
                                "Qa g1 x1 p2 qp off\nQb x1 g1 p1 qn off\nRk1 g1 p1 1k\nDz1 m1 p2 dz\nDb1 m1 g1 db\n"
                                "Qc y1 g2 p1 qp off\nQd g2 y1 p2 qn off\nRk2 g2 p1 1k\nDz2 m2 g2 dz\nDb2 m2 p2 db\n"
                                "Roff p1 p2 1e9\n.model db D\n.model dz D (bv=") + n(std::max(v[0] - 1.4, 1.0)) +
                            " ibv=1e-6)\n" + kThyristorModels;
                 }});
    s.push_back({"bridge", "BR", {"AC1", "AC2", "+", "-"},
                 {{"is", "A", 1e-14, 1e-30, 1.0}, {"n", "", 1.0, 0.1, 10.0}, {"rs", "Ω", 0.01, 0.0, 1e3}}, nullptr,
                 [](const V& v) {
                     return "D1 p1 p3 dr\nD2 p2 p3 dr\nD3 p4 p1 dr\nD4 p4 p2 dr\n.model dr D (is=" + n(v[0]) +
                            " n=" + n(v[1]) + " rs=" + n(v[2]) + ")\n";
                 }});

    // --- Analog ICs (ideal, behavioural) ---
    // Op-amp: gain with one pole (GBW), output limited to the supply pins.
    // What leaves the output comes in by V+, and what enters goes out by V-:
    // the supply sees the load.
    s.push_back({"opamp", "U", {"+", "-", "OUT", "V+", "V-"},
                 {{"gain", "", 1e5, 1.0, 1e9}, {"gbw", "Hz", 1e6, 1.0, 1e11}, {"rout", "Ω", 1.0, 0.0, 1e4}}, nullptr,
                 [](const V& v) {
                     const double c = v[0] / (2.0 * M_PI * v[1] * 1e3);
                     return "Rin p1 p2 1e12\nRl4 p4 0 1e9\nRl5 p5 0 1e9\n"
                            "B1 a 0 V=max(min(" + n(v[0]) + "*V(p1,p2), V(p4)+1), V(p5)-1)\n"
                            "R1 a b 1k\nC1 b 0 " + n(c) + "\n"
                            "B2 c 0 V=max(min(V(b), V(p4)), V(p5))\n"
                            "Ro c p3 " + n(std::max(v[2], 1e-3)) + "\n"
                            "B3 p4 0 I=max(V(c,p3), 0)/" + n(std::max(v[2], 1e-3)) + "\n"
                            "B4 0 p5 I=max(V(p3,c), 0)/" + n(std::max(v[2], 1e-3)) + "\n";
                 }});
    // Linear regulator: the current of the load comes in by IN.
    s.push_back({"regulator", "U", {"IN", "GND", "OUT"},
                 {{"vout", "V", 5.0, 0.1, 100.0}, {"dropout", "V", 2.0, 0.0, 20.0}}, nullptr, [](const V& v) {
                     return "Rq p1 p2 100k\nB1 a p2 V=max(min(" + n(v[0]) + ", V(p1,p2)-" + n(v[1]) +
                            "), 0)\nRo a p3 0.01\nB2 p1 p2 I=max(V(a,p3), 0)/0.01\n";
                 }});

    // --- Passives ---
    s.push_back({"transformer", "T", {"P1", "P2", "S1", "S2"},
                 {{"lp", "H", 1.0, 1e-9, 1e6}, {"ratio", "", 10.0, 1e-3, 1e3}, {"k", "", 0.999, 0.1, 1.0},
                  {"rw", "Ω", 0.1, 1e-6, 1e4}},
                 nullptr, [](const V& v) {
                     return "Rp p1 a " + n(v[3]) + "\nLp a p2 " + n(v[0]) + "\nRs p3 b " + n(v[3]) + "\nLs b p4 " +
                            n(v[0] / (v[1] * v[1])) + "\nK1 Lp Ls " + n(v[2]) + "\nRl2 p2 0 1e9\nRl4 p4 0 1e9\n";
                 }});
    s.push_back({"ecap", "C", {"+", "-"}, {{"value", "F", 100e-6, 1e-15, 10.0}},
                 [](const std::string& name, const std::vector<std::string>& nd, const V& v) {
                     return name + " " + nd[0] + " " + nd[1] + " " + n(v[0]);
                 },
                 nullptr, 'C'});
    s.push_back({"lamp", "LP", {"1", "2"}, {{"vnom", "V", 12.0, 0.1, 1e3}, {"pnom", "W", 5.0, 1e-3, 1e4}},
                 [](const std::string& name, const std::vector<std::string>& nd, const V& v) {
                     return name + " " + nd[0] + " " + nd[1] + " " + n(v[0] * v[0] / v[1]);
                 },
                 nullptr, 'R'});
    // Quartz crystal. The chip takes its frequency from the drawing: in the
    // circuit it is only the capacitance between its two plates, because a
    // real one would make ngspice follow each of its millions of cycles.
    s.push_back({"crystal", "Y", {"1", "2"}, {{"frequency", "Hz", 16e6, 1e4, 1e8}}, nullptr,
                 [](const V&) { return std::string("C1 p1 p2 5p\nR1 p1 p2 100Meg\n"); }});
    // Changeover switch: C goes to A (state 0) or to B (state 1).
    s.push_back({"spdt", "S", {"C", "A", "B"}, {{"state", "", 0.0, 0.0, 1.0}},
                 [](const std::string& name, const std::vector<std::string>& nd, const V& v) {
                     const bool b = v[0] == 1.0;
                     return name + "a " + nd[0] + " " + nd[1] + " " + n(b ? 1e9 : 1e-3) + "\n" + name + "b " +
                            nd[0] + " " + nd[2] + " " + n(b ? 1e-3 : 1e9);
                 },
                 nullptr, 'R'});
    s.back().live = {"state"};

    // --- Motors (electrical + mechanical model in one subcircuit) ---
    // The shaft speed is the voltage of internal node "w" (rad/s); the
    // angle, when there is one, is node "th" (rad) or "ang" (degrees).
    // Mechanics as an electrical analogue: torque = current into node w,
    // inertia = capacitor, friction = resistor.
    auto dcMotor = [](double r, double l, double ke, double j, double b, double tload) {
        return "R1 p1 a " + n(std::max(r, 1e-6)) + "\nL1 a c " + n(std::max(l, 1e-9)) +
               "\nVs c d 0\nBemf d p2 V=" + n(ke) + "*V(w)\n" +
               "Bt 0 w I=" + n(ke) + "*I(Vs)-" + n(tload) + "*tanh(V(w)/0.5)\n" +
               "Cj w 0 " + n(std::max(j, 1e-12)) + "\nRfr w 0 " + n(1.0 / std::max(b, 1e-12)) + "\n";
    };
    // Simple DC motor: only the rated voltage and the no-load speed.
    s.push_back({"motor-dc", "M", {"+", "-"}, {{"vnom", "V", 12.0, 0.1, 1e4}, {"rpm", "rpm", 3000.0, 1.0, 1e6}},
                 nullptr, [dcMotor](const V& v) {
                     const double w0 = v[1] * 2.0 * M_PI / 60.0;
                     return dcMotor(1.0, 1e-3, v[0] / w0, 1e-5, 1e-7, 0.0);
                 }});
    s.push_back({"motor-dcp", "M", {"+", "-"},
                 {{"r", "Ω", 2.0, 1e-6, 1e6}, {"l", "H", 1e-3, 1e-9, 10.0}, {"ke", "V·s/rad", 0.01, 1e-6, 100.0},
                  {"j", "kg·m²", 1e-5, 1e-12, 100.0}, {"b", "N·m·s", 1e-6, 1e-12, 100.0}, {"tload", "N·m", 0.0, 0.0, 1e4}},
                 nullptr, [dcMotor](const V& v) { return dcMotor(v[0], v[1], v[2], v[3], v[4], v[5]); }});
    // Hobby servo: reads the pulse width on SIG (50 Hz frame) and turns the
    // horn to the matching angle at a limited speed.
    s.push_back({"servo", "M", {"V+", "GND", "SIG"},
                 {{"anglemax", "°", 180.0, 1.0, 360.0}, {"pmin", "s", 1e-3, 1e-5, 0.02}, {"pmax", "s", 2e-3, 1e-5, 0.02},
                  {"t60", "s", 0.1, 1e-3, 10.0}},
                 nullptr, [](const V& v) {
                     const double frame = 20e-3;
                     // high = 1 while SIG is above half of V+; averaged over 0.1 s
                     // in two stages, so the angle does not shake with the pulses.
                     return "Rs p1 p2 1k\nRin p3 p2 1Meg\n"
                            "Bh h 0 V=0.5*(1+tanh(20*(V(p3,p2)-0.5*V(p1,p2))))\nRh h d1 100k\nCh d1 0 0.5u\n"
                            "Rd d1 duty 10Meg\nCd duty 0 5n\n"
                            "Bt t 0 V=" + n(v[0]) + "*max(min((V(duty)*" + n(frame) + "-" + n(v[1]) + ")/" +
                            n(v[2] - v[1]) + ",1),0)\n" +
                            // first-order follow: 60° in t60 seconds
                            "Ra t ang " + n(v[3] / 2.2 / 1e-3) + "\nCa ang 0 1m\n";
                 }});
    auto stepper = [](bool unipolar) {
        return [unipolar](const V& v) {
            // poles (v[0]) N and S poles on the rotor, gear (v[1]) reduction to
            // the output shaft. Two phases: 4 full steps per pole pair, so
            // steps per turn = 2 * poles * gear. The model works on the
            // output shaft (the rest is lumped there).
            const double nr = v[0] * v[1] / 2.0;
            const std::string km = n(v[4]), r = n(v[2]), l = n(v[3]), nrs = n(nr);
            std::string out;
            if (!unipolar) {
                // Two coils: A (p1-p2) and B (p3-p4).
                out = "R1 p1 a1 " + r + "\nL1 a1 a2 " + l + "\nVa a2 a3 0\nBea a3 p2 V=-" + km + "*V(w)*sin(" + nrs +
                      "*V(th))\n" + "R2 p3 b1 " + r + "\nL2 b1 b2 " + l + "\nVb b2 b3 0\nBeb b3 p4 V=" + km +
                      "*V(w)*cos(" + nrs + "*V(th))\n" + "Bt 0 w I=-" + km + "*I(Va)*sin(" + nrs + "*V(th))+" + km +
                      "*I(Vb)*cos(" + nrs + "*V(th))\n";
            } else {
                // Five wires: COM (p1) to the half coils A, B, C, D (p2..p5).
                // A and C are the two halves of phase 1, B and D of phase 2.
                auto half = [&](const std::string& pin, const std::string& tag, const std::string& emf) {
                    return "R" + tag + " p1 " + tag + "1 " + r + "\nL" + tag + " " + tag + "1 " + tag + "2 " + l +
                           "\nV" + tag + " " + tag + "2 " + tag + "3 0\nBe" + tag + " " + tag + "3 " + pin + " V=" +
                           emf + "\n";
                };
                const std::string s1 = km + "*V(w)*sin(" + nrs + "*V(th))", c1 = km + "*V(w)*cos(" + nrs + "*V(th))";
                out = half("p2", "a", "-" + s1) + half("p4", "c", s1) + half("p3", "b", c1) + half("p5", "d", "-" + c1) +
                      "Bt 0 w I=-" + km + "*(I(Va)-I(Vc))*sin(" + nrs + "*V(th))+" + km + "*(I(Vb)-I(Vd))*cos(" + nrs +
                      "*V(th))\n";
            }
            return out + "Cj w 0 " + n(v[5]) + "\nRfr w 0 " + n(1.0 / v[6]) + "\nBth 0 th I=V(w)\nCth th 0 1\nRth th 0 1e12\n";
        };
    };
    s.push_back({"stepper", "M", {"A+", "A-", "B+", "B-"},
                 {{"poles", "", 100.0, 2.0, 1e4}, {"gear", "", 1.0, 1.0, 1e4}, {"r", "Ω", 10.0, 1e-3, 1e5}, {"l", "H", 5e-3, 1e-9, 10.0},
                  {"km", "N·m/A", 0.1, 1e-6, 100.0}, {"j", "kg·m²", 1e-5, 1e-12, 100.0}, {"b", "N·m·s", 2e-4, 1e-12, 100.0}},
                 nullptr, stepper(false)});
    s.push_back({"stepper-uni", "M", {"COM", "A", "B", "C", "D"},
                 {{"poles", "", 16.0, 2.0, 1e4}, {"gear", "", 64.0, 1.0, 1e4}, {"r", "Ω", 50.0, 1e-3, 1e5}, {"l", "H", 20e-3, 1e-9, 10.0},
                  {"km", "N·m/A", 0.3, 1e-6, 100.0}, {"j", "kg·m²", 1e-5, 1e-12, 100.0}, {"b", "N·m·s", 1e-3, 1e-12, 100.0}},
                 nullptr, stepper(true)});

    // --- Sources ---
    // Signal generators: funcgen between two pins, vgen from a point to
    // ground (its one pin is drawn as a stem with a label).
    const auto generator = [&](GenericPart::Spec g, std::vector<GenericPart::Param> first) {
        const auto waves = first.front().choices;
        g.params = std::move(first);
        g.params.insert(g.params.end(), SignalWave::params().begin(), SignalWave::params().end());
        const auto text = [waves, params = g.params](const V& v) {
            return SignalWave::spice(waves.at(size_t(v[0])), [&](const std::string& key) {
                for (size_t i = 0; i < params.size(); ++i)
                    if (key == params[i].key) return v[i];
                return 0.0;
            });
        };
        if (g.prefix == 'V')
            g.element = [text](const std::string& name, const std::vector<std::string>& nd, const V& v) {
                return name + " " + nd[0] + " " + nd[1] + " " + text(v);
            };
        else // 1 mΩ lets several generators of the same signal sit on one net
            g.subckt = [text](const V& v) { return "V1 a 0 " + text(v) + "\nR1 a p1 1m\n"; };
        g.offParams = {"amplitude", "offset", "low", "high"};
        s.push_back(std::move(g));
    };
    // New signals go at the end of these lists: drawings keep the index.
    generator({"funcgen", "VG", {"+", "-"}, {}, nullptr, nullptr, 'V'},
              {{"wave", "", 0.0, 0.0, 12.0, {"sine", "square", "triangle", "sawtooth", "cosine", "pwm", "sawdown", "pulse",
                                             "step", "exp", "am", "fm", "noise"}}});
    s.back().params[1].def = 1.0; // 1 V, as it always was
    s.push_back({"battery", "BAT", {"+", "-"}, {{"voltage", "V", 9.0, 0.0, 1e4}, {"rint", "Ω", 0.5, 0.0, 1e6}},
                 nullptr, [](const V& v) {
                     return "V1 a p2 DC " + n(v[0]) + "\nR1 p1 a " + n(std::max(v[1], 1e-6)) + "\n";
                 }});
    s.back().offParams = {"voltage"};
    // Power terminal: a supply to ground drawn as a short flag (+5V), so the
    // circuit needs no wire back to a source. A tiny series resistance lets
    // several terminals of the same voltage sit on one net.
    s.push_back({"vterm", "VT", {"+"}, {{"voltage", "V", 5.0, -1e4, 1e4}}, nullptr, [](const V& v) {
                     return "V1 a 0 DC " + n(v[0]) + "\nR1 a p1 1m\n";
                 }});
    s.back().offParams = {"voltage"};
    generator({"vgen", "VG", {"+"}, {}, nullptr, nullptr},
              {{"wave", "", 0.0, 0.0, 13.0, {"dc", "sine", "cosine", "square", "pwm", "triangle", "sawtooth", "sawdown", "pulse",
                                             "step", "exp", "am", "fm", "noise"}},
               {"voltage", "V", 12.0, -1e4, 1e4}});
    s.back().offParams.push_back("voltage");
    auto controlled = [&](const char* kind, const char* ref, char letter, const char* unit, double gain, bool byCurrent) {
        GenericPart::Spec c{kind, ref, {"+", "-", byCurrent ? "I+" : "C+", byCurrent ? "I-" : "C-"},
                            {{"gain", unit, gain, -1e12, 1e12}}, nullptr, nullptr};
        if (byCurrent) {
            // The controlling current flows from I+ to I− through a 0 V sense source.
            c.subckt = [letter](const V& v) {
                return std::string("Vs p3 p4 0\n") + letter + "1 p1 p2 Vs " + n(v[0]) + "\n";
            };
        } else {
            c.prefix = letter;
            c.element = [](const std::string& name, const std::vector<std::string>& nd, const V& v) {
                return name + " " + nd[0] + " " + nd[1] + " " + nd[2] + " " + nd[3] + " " + n(v[0]);
            };
        }
        s.push_back(c);
    };
    controlled("vcvs", "E", 'E', "", 10.0, false);
    controlled("vccs", "G", 'G', "S", 1e-3, false);
    controlled("cccs", "F", 'F', "", 10.0, true);
    controlled("ccvs", "H", 'H', "Ω", 1e3, true);
    for (auto& display : displaySpecs()) s.push_back(std::move(display));
    for (auto& module : moduleSpecs()) s.push_back(std::move(module));
    return s;
}

} // namespace

const std::vector<GenericPart::Spec>& GenericPart::specs() {
    static const std::vector<Spec> all = buildSpecs();
    return all;
}

const GenericPart::Spec* GenericPart::spec(const std::string& kind) {
    for (const auto& s : specs())
        if (s.kind == kind) return &s;
    return nullptr;
}

GenericPart::GenericPart(const Spec& spec, std::string reference) : Component(std::move(reference)), spec_(&spec) {
    for (size_t i = 0; i < spec.pins.size(); ++i) addPin(spec.pins[i], std::to_string(i + 1));
    for (const auto& name : spec.optionalPins) setPinOptional(pinIndex(name), true);
    for (const auto& p : spec.params) values_.push_back(p.def);
}

std::unique_ptr<Component> GenericPart::clone() const {
    auto c = std::make_unique<GenericPart>(*spec_, reference());
    copyBaseInto(*c);
    c->values_ = values_;
    return c;
}

std::vector<ParamInfo> GenericPart::parameters() const {
    std::vector<ParamInfo> out;
    for (const auto& p : spec_->params) out.push_back({p.key, p.unit});
    return out;
}

std::optional<double> GenericPart::parameter(const std::string& key) const {
    for (size_t i = 0; i < spec_->params.size(); ++i)
        if (key == spec_->params[i].key) return values_[i];
    return std::nullopt;
}

bool GenericPart::setParameter(const std::string& key, double value) {
    if (!std::isfinite(value)) return false;
    // Older drawings gave steppers "steps" per turn; now it is poles x gear.
    if (key == "steps" && parameter("poles") && !parameter("steps"))
        return setParameter("poles", std::max(2.0, value / (2.0 * parameter("gear").value_or(1.0))));
    for (size_t i = 0; i < spec_->params.size(); ++i) {
        const Param& p = spec_->params[i];
        if (key != p.key) continue;
        if (value < p.min || value > p.max) return false;
        if ((!p.choices.empty() || key == "state" || key == "keys") && value != std::floor(value)) return false;
        values_[i] = value;
        return true;
    }
    return false;
}

std::string GenericPart::tiedPins(int pin) const {
    if (pin < 0 || pin >= pinCount()) return {};
    const auto it = spec_->ties.find(pins()[size_t(pin)].name);
    return it == spec_->ties.end() ? std::string() : it->second;
}

bool GenericPart::turnOffSources() {
    for (const auto& key : spec_->offParams) setParameter(key, 0.0);
    return !spec_->offParams.empty();
}

std::vector<std::string> GenericPart::choices(const std::string& key) const {
    for (const auto& p : spec_->params)
        if (key == p.key) return p.choices;
    return {};
}

bool GenericPart::usesParameter(const std::string& key) const {
    if (spec_->kind != "vgen" && spec_->kind != "funcgen") return true;
    return SignalWave::uses(option("wave"), key);
}

std::string GenericPart::option(const std::string& key) const {
    const auto all = choices(key);
    const auto i = size_t(parameter(key).value_or(0.0));
    return i < all.size() ? all[i] : std::string();
}

std::string GenericPart::subcktName() const {
    std::string r = reference();
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return "s_" + r;
}

std::string GenericPart::spiceLine(const std::vector<std::string>& nodes) const {
    if (!liveSource().empty() && spec_->kind == "spdt") {
        // Changeover switch operated by the external source: 0 = C-A, 1 = C-B.
        const std::string c = liveSource().substr(1);
        const auto side = [&](const char* suffix, const std::string& node, const std::string& closed) {
            return "\nB" + spiceName() + suffix + " " + nodes[0] + " " + node + " I=(V(" + nodes[0] + ")-V(" + node +
                   "))*(1e-9+1e3*" + closed + ")";
        };
        return liveSource() + " " + c + " 0 external" + side("a", nodes[1], "(1-V(" + c + "))") +
               side("b", nodes[2], "V(" + c + ")");
    }
    if (spec_->element) return spec_->element(spiceName(), nodes, values_);
    const bool live = !liveSource().empty();
    // The keys are switches worked from outside; nothing else is in a keypad.
    if (live && isKeypadKind(spec_->kind)) return "* " + reference() + liveModuleLines(spec_->kind, spiceName(), nodes, liveSource());
    std::string line = spiceName();
    for (const auto& node : nodes) line += " " + node;
    line += " " + subcktName();
    // An LCD that can be read drives D0..D7 through a switch: "_8" closes the
    // one of D0..D3 (only with 8 data wires), "_4" the one of D4..D7, and
    // "_d0".."_d7" are the levels (docs/displays.md).
    if (!liveSource().empty() && lcdSize(spec_->kind).first > 0) {
        const std::string v = liveSource(), n = v.substr(1);
        const auto source = [&](const std::string& what, const std::string& to) {
            line += "\n" + v + what + " " + n + what + " " + to + " external";
        };
        source("_8", "0");
        source("_4", "0");
        for (int i = 0; i < 8; ++i) {
            const std::string d = "_d" + std::to_string(i);
            source(d, nodes[0]);
            line += "\nS" + n + d + " " + nodes[size_t(6 + i)] + " " + n + d + " " + n + (i < 4 ? "_8" : "_4") + " 0 " + n + "_sw";
        }
        line += "\n.model " + n + "_sw sw(vt=0.5 vh=0.1 ron=500 roff=1e9)";
    }
    if (live && isSensorKind(spec_->kind)) line += liveModuleLines(spec_->kind, spiceName(), nodes, liveSource());
    return line;
}

std::vector<double> GenericPart::liveValues() const {
    std::vector<double> out;
    if (isKeypadKind(spec_->kind)) {
        for (int i = 0; i < 16; ++i) out.push_back(unsigned(values_[0]) >> i & 1 ? 1.0 : 0.0);
        return out;
    }
    for (const auto& key : spec_->live) out.push_back(parameter(key).value_or(0.0));
    return out;
}

std::vector<std::string> GenericPart::spiceModelLines() const {
    if (!spec_->subckt) return {};
    std::string head = ".subckt " + subcktName();
    for (size_t i = 0; i < spec_->pins.size(); ++i) head += " p" + std::to_string(i + 1);
    std::string body = spec_->subckt(values_);
    if (!body.empty() && body.back() == '\n') body.pop_back();
    return {head + "\n" + body + "\n.ends " + subcktName()};
}

} // namespace simc

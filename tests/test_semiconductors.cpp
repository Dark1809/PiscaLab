// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Phase 5: precision levels, datasheet variants, characteristic curves and
// datasheet limits (telas/Imagem 3).

#include "simc/core/Circuit.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/DeviceCurves.h"
#include "simc/core/MonteCarlo.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Sources.h"
#include "simc/instruments/Limits.h"
#include "simc/library/Library.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>

using namespace simc;
using Catch::Approx;

namespace {
std::string modelLine(const Component& c) {
    const auto lines = c.spiceModelLines();
    return lines.empty() ? std::string() : lines.front();
}

// A 1N4148-like family with two datasheet variants (example numbers, as in
// the design screen; not copied from any vendor file).
library::ComponentDef twoVariants() {
    library::ComponentDef d;
    d.id = "diodo-sinal-teste";
    d.name = "Diodo de sinal (teste)";
    d.base = "diode";
    d.levels = {"basico", "intermediario", "avancado"};
    library::Variant a;
    a.id = "do35";
    a.isDefault = true;
    a.partNumber = "TESTE-A";
    a.package = "DO-35";
    a.parameters = {{"is", 2.52e-9}, {"n", 1.752}, {"rs", 0.568}, {"cjo", 4e-12}, {"bv", 100.0}, {"ibv", 100e-6}};
    a.limits = {{"vmax", 100.0}, {"imax", 0.2}, {"pmax", 0.5}, {"tjmax", 175.0}};
    a.details["is"] = {1e-9, 5e-9, "25 °C", "pág. 2"};
    library::Variant b = a;
    b.id = "sod123";
    b.isDefault = false;
    b.partNumber = "TESTE-B";
    b.package = "SOD-123";
    b.parameters = {{"is", 4e-9}, {"n", 1.9}, {"rs", 0.9}, {"cjo", 2e-12}, {"bv", 75.0}, {"ibv", 100e-6}};
    b.limits["vmax"] = 75.0;
    b.notInformed = {"cjo"};
    return d.variants = {a, b}, d;
}
} // namespace

TEST_CASE("precision levels change the model card", "[phase5][levels]") {
    auto d = ComponentFactory::create("diode", "D1");
    REQUIRE(d->setParameter("rs", 10.0));
    REQUIRE(d->setParameter("cjo", 4e-12));
    REQUIRE(d->setParameter("temp", 85.0));
    CHECK(d->precision() == PrecisionLevel::Intermediate); // semiconductors start here

    d->setPrecision(PrecisionLevel::Basic);
    CHECK(modelLine(*d).find("rs=") == std::string::npos); // SPICE default
    CHECK(modelLine(*d).find("is=") != std::string::npos);

    d->setPrecision(PrecisionLevel::Intermediate);
    CHECK(modelLine(*d).find("rs=10") != std::string::npos);
    CHECK(modelLine(*d).find("xti=") == std::string::npos);
    CHECK(d->spiceLine({"a", "k"}).find("temp=") == std::string::npos);

    d->setPrecision(PrecisionLevel::Advanced);
    CHECK(modelLine(*d).find("xti=") != std::string::npos);
    CHECK(d->spiceLine({"a", "k"}).find("temp=85") != std::string::npos);
    CHECK(*d->parameterLevel("temp") == PrecisionLevel::Advanced);
}

TEST_CASE("a level the part does not offer falls back to the closest and warns", "[phase5][levels]") {
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
    auto& r = c.add<Resistor>("R1", 1e3);
    auto& d = c.adopt(ComponentFactory::create("diode", "D1"));
    auto& g = c.add<Ground>();
    c.connect(v.pin(0), r.pin(0));
    c.connect(r.pin(1), d.pin(0));
    c.connect(d.pin(1), g.pin(0));
    c.connect(v.pin(1), g.pin(0));
    d.setSupportedLevels({PrecisionLevel::Basic, PrecisionLevel::Intermediate});
    d.setPrecision(PrecisionLevel::Advanced);
    CHECK(d.effectivePrecision() == PrecisionLevel::Intermediate);
    Diagnostics diag;
    NetlistGenerator::generate(c, OpAnalysis{}, diag);
    REQUIRE(diag.contains(DiagCode::PrecisionNotAvailable));
    for (const auto& item : diag.items())
        if (item.code == DiagCode::PrecisionNotAvailable) CHECK(item.detail == "2>1");
}

TEST_CASE("diode curve follows the parameters and the temperature", "[phase5][curves]") {
    auto d = ComponentFactory::create("diode", "D1");
    d->setParameter("is", 2.52e-9);
    d->setParameter("n", 1.752);
    d->setParameter("rs", 0.568);
    const auto curve = deviceCurve(*d);
    REQUIRE(curve.kind == DeviceCurve::Kind::Diode);
    REQUIRE(curve.families.size() == 1);
    // Shockley + Rs at 10 mA: N·Vt·ln(I/Is + 1) + I·Rs.
    const double v10 = 1.752 * 0.025865 * std::log(10e-3 / 2.52e-9 + 1) + 10e-3 * 0.568;
    CHECK(*diodeVoltageAt(*d, 10e-3) == Approx(v10).epsilon(0.002));
    CHECK(curveValueAt(curve.families[0], v10) == Approx(10e-3).epsilon(0.02));
    // Hotter: lower forward voltage (about −2 mV/°C for silicon).
    const double hot = *diodeVoltageAt(*d, 10e-3, 77.0);
    CHECK(hot < v10);
    CHECK((hot - v10) / 50.0 == Approx(-0.0017).margin(0.0012));
}

TEST_CASE("BJT and MOSFET output curves", "[phase5][curves]") {
    auto q = ComponentFactory::create("npn", "Q1");
    q->setParameter("bf", 200.0);
    q->setParameter("vaf", 100.0);
    const auto qc = deviceCurve(*q);
    REQUIRE(qc.kind == DeviceCurve::Kind::Bjt);
    REQUIRE(qc.families.size() == 4);
    // Ic ≈ Bf·Ib·(1 + Vce/Vaf) out of saturation.
    const auto& f = qc.families[1];
    CHECK(curveValueAt(f, 5.0) == Approx(200.0 * f.step * 1.05).epsilon(0.01));

    auto m = ComponentFactory::create("nmos", "M1");
    m->setParameter("vto", 2.0);
    m->setParameter("kp", 0.5);
    const auto mc = deviceCurve(*m);
    REQUIRE(mc.kind == DeviceCurve::Kind::Mos);
    // Vgs = Vto + 2 V: saturation Id = Kp/2·2² = 1 A.
    CHECK(curveValueAt(mc.families[1], 8.0) == Approx(1.0).epsilon(0.01));
}

TEST_CASE("Phase 5 acceptance: changing the variant changes the parameters and the curve", "[phase5][acceptance]") {
    const auto def = twoVariants();
    auto a = library::instantiate(def, "do35", "D1");
    auto b = library::instantiate(def, "sod123", "D1");
    REQUIRE(a);
    REQUIRE(b);
    CHECK(*a->parameter("is") == Approx(2.52e-9));
    CHECK(*b->parameter("is") == Approx(4e-9));
    CHECK(*a->parameter("rs") != *b->parameter("rs"));
    // "Não informado": the model keeps the SPICE default.
    CHECK(*b->parameter("cjo") == Approx(*static_cast<Semiconductor&>(*b).defaultValue("cjo")));
    // Limits come with the variant.
    CHECK(a->limits().at("vmax") == Approx(100.0));
    CHECK(b->limits().at("vmax") == Approx(75.0));
    // The I×V curve moves.
    const double va = *diodeVoltageAt(*a, 10e-3), vb = *diodeVoltageAt(*b, 10e-3);
    CHECK(std::fabs(va - vb) > 0.01);
    const auto ca = deviceCurve(*a), cb = deviceCurve(*b);
    CHECK(curveValueAt(ca.families[0], 0.7) != Approx(curveValueAt(cb.families[0], 0.7)));
    // Side by side: what differs is flagged.
    const auto diff = library::compareVariants(def.variants[0], def.variants[1]);
    bool isDiffers = false, ibvSame = false, vmaxDiffers = false;
    for (const auto& r : diff) {
        if (r.key == "is") isDiffers = r.differs;
        if (r.key == "ibv") ibvSame = !r.differs;
        if (r.key == "limite:vmax") vmaxDiffers = r.differs;
    }
    CHECK(isDiffers);
    CHECK(ibvSame);
    CHECK(vmaxDiffers);
}

TEST_CASE("variant details, missing values and limits survive the file", "[phase5][library]") {
    auto def = twoVariants();
    const std::string text = library::toToml(def);
    CHECK(text.find("[variantes.limites]") != std::string::npos);
    CHECK(text.find("nao_informados = [\"cjo\"]") != std::string::npos);
    const auto dir = std::filesystem::temp_directory_path() / ("simc-p5-" + std::to_string(std::rand()));
    REQUIRE(library::writeComponent(def, dir / def.id));
    const auto back = library::readComponent(dir / def.id);
    std::filesystem::remove_all(dir);
    REQUIRE(back);
    REQUIRE(back->variants.size() == 2);
    const auto& va = back->variants[0];
    CHECK(va.limits.at("pmax") == Approx(0.5));
    REQUIRE(va.details.count("is"));
    CHECK(*va.details.at("is").min == Approx(1e-9));
    CHECK(*va.details.at("is").max == Approx(5e-9));
    CHECK(va.details.at("is").condition == "25 °C");
    CHECK(va.details.at("is").source == "pág. 2");
    CHECK_FALSE(back->variants[1].informed("cjo"));
    CHECK(back->levels.size() == 3);
}

TEST_CASE("datasheet limits: a part past its maximum is reported", "[phase5][limits]") {
    // 50 V reverse on a diode rated 30 V; 40 mA forward on one rated 20 mA.
    for (const bool reverse : {true, false}) {
        Circuit c;
        auto& v = c.add<VoltageSource>("V1", DcWave{reverse ? 50.0 : 5.0});
        auto& r = c.add<Resistor>("R1", reverse ? 1e3 : 100.0);
        auto& d = c.adopt(ComponentFactory::create("diode", "D1"));
        auto& g = c.add<Ground>();
        c.connect(v.pin(0), r.pin(0));
        if (reverse) {
            c.connect(r.pin(1), d.pin(1));
            c.connect(d.pin(0), g.pin(0));
        } else {
            c.connect(r.pin(1), d.pin(0));
            c.connect(d.pin(1), g.pin(0));
        }
        c.connect(v.pin(1), g.pin(0));
        d.setLimit("vmax", 30.0);
        d.setLimit("imax", 20e-3);
        d.setLimit("pmax", 1.0);
        Diagnostics diag;
        Netlist nl = NetlistGenerator::generate(c, OpAnalysis{}, diag);
        CHECK(nl.text().find(".options savecurrents") != std::string::npos);
        const auto res = NgspiceEngine::instance().run(nl);
        INFO(res.log);
        REQUIRE(res.ok());
        const auto parts = instruments::limitedParts(c, nl.nets);
        REQUIRE(parts.size() == 1);
        const auto bad = instruments::checkLimits(parts, res);
        REQUIRE(bad.size() == 1);
        CHECK(bad[0].reference == "D1");
        CHECK(bad[0].key == (reverse ? "vmax" : "imax"));
        CHECK(bad[0].value > bad[0].limit);
    }
}

TEST_CASE("Monte Carlo varies only the parts at the advanced level, inside their ranges", "[phase5][montecarlo]") {
    Circuit c;
    auto& r1 = c.add<Resistor>("R1", 1e3);
    auto& r2 = c.add<Resistor>("R2", 1e3);
    r1.setParameter("tolerance", 5.0);
    r1.setPrecision(PrecisionLevel::Advanced);
    r2.setParameter("tolerance", 5.0); // basic level: stays put
    // A diode from a library variant with min/max for Is.
    library::ComponentDef def = [] {
        library::ComponentDef d;
        d.base = "diode";
        d.levels = {"basico", "intermediario", "avancado"};
        library::Variant v;
        v.id = "a";
        v.isDefault = true;
        v.parameters = {{"is", 2.5e-9}, {"n", 1.75}};
        v.details["is"] = {1e-9, 5e-9, "25 °C", ""};
        v.details["n"] = {std::nullopt, 1.9, "", ""}; // only max: typical is the other end
        d.variants = {v};
        return d;
    }();
    auto& d = c.adopt(library::instantiate(def, "", "D1"));
    REQUIRE(d.spreads().count("is"));
    CHECK(d.spreads().at("n").first == Approx(1.75));
    d.setPrecision(PrecisionLevel::Advanced);

    const auto ranges = monteCarloRanges(c);
    REQUIRE(ranges.size() == 3);
    std::mt19937 rng(42);
    std::set<double> seen;
    for (int i = 0; i < 50; ++i) {
        Circuit copy;
        auto& a = copy.add<Resistor>("R1", 1e3);
        a.setParameter("tolerance", 5.0);
        a.setPrecision(PrecisionLevel::Advanced);
        auto& b = copy.add<Resistor>("R2", 1e3);
        auto& dd = copy.adopt(d.clone());
        CHECK(applyMonteCarlo(copy, rng) == 3);
        const double ra = *a.parameter("value");
        CHECK(ra >= 950.0);
        CHECK(ra <= 1050.0);
        CHECK(*b.parameter("value") == 1e3);
        CHECK(*dd.parameter("is") >= 1e-9);
        CHECK(*dd.parameter("is") <= 5e-9);
        CHECK(*dd.parameter("n") >= 1.75);
        CHECK(*dd.parameter("n") <= 1.9);
        seen.insert(ra);
    }
    CHECK(seen.size() > 40);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Phase 6: model from datasheet points (telas/Imagem 6) and import of a
// user's SPICE file with the pin check (telas/Imagem 5).

#include "simc/core/Circuit.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Sources.h"
#include "simc/importer/Importer.h"
#include "simc/library/Library.h"
#include "simc/modelgen/ModelGen.h"
#include "simc/sim/NgspiceEngine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace simc;
using Catch::Approx;

namespace {
std::string readFile(const std::string& name) {
    std::ifstream in(std::filesystem::path(SIMC_SOURCE_DIR) / "tests" / "data" / name);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// V1 (5 V) -> R1 (1 kΩ) -> part -> ground; the voltage on the part.
double forwardDrop(Component& part) {
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{5.0});
    auto& r = c.add<Resistor>("R1", 1e3);
    auto& g = c.add<Ground>();
    auto& d = c.adopt(part.clone());
    c.connect(v.pin(0), r.pin(0));
    c.connect(v.pin(1), g.pin(0));
    c.connect(r.pin(1), d.pin("A"));
    c.connect(d.pin("K"), g.pin(0));
    c.setNetLabel(r.pin(1), "an");
    Diagnostics diag;
    const Netlist nl = NetlistGenerator::generate(c, OpAnalysis{}, diag);
    UNSCOPED_INFO(nl.text());
    const auto res = NgspiceEngine::instance().run(nl);
    UNSCOPED_INFO(res.log);
    REQUIRE(res.ok());
    return res.opVoltage("an").value();
}
} // namespace

TEST_CASE("Phase 6 acceptance: diode fit from four datasheet points", "[phase6][modelgen][acceptance]") {
    const auto fit = modelgen::fitDiode({{0.1e-3, 0.480}, {1e-3, 0.584}, {10e-3, 0.694}, {100e-3, 0.850}});
    REQUIRE(fit.ok);
    CHECK(modelgen::thermalVoltage(27) == Approx(25.865e-3).epsilon(1e-4));
    CHECK(fit.n == Approx(1.746).epsilon(0.001));
    CHECK(fit.is == Approx(2.42e-9).epsilon(0.01));
    CHECK(fit.rs == Approx(0.58).epsilon(0.01));
    CHECK(fit.maxError == Approx(0.6e-3).margin(0.1e-3));
    REQUIRE(fit.error.size() == 4);
    CHECK(std::fabs(fit.error[0]) < 0.2e-3); // P1 only moves by I·Rs; P4 is on the curve by construction
    CHECK(std::fabs(fit.error[3]) < 1e-9);
    CHECK(fit.warnings.empty());
    CHECK(fit.minCurrent == Approx(0.1e-3));
    CHECK(fit.maxCurrent == Approx(0.1));
}

TEST_CASE("diode fit: any number of points (3 or more), order does not matter, bad input explained", "[phase6][modelgen]") {
    // Three points, given out of order.
    const auto three = modelgen::fitDiode({{100e-3, 0.850}, {0.1e-3, 0.480}, {1e-3, 0.584}});
    REQUIRE(three.ok);
    CHECK(three.n == Approx(1.746).epsilon(0.001));
    CHECK(three.points.front().current == Approx(0.1e-3));
    // Six points: the extra ones are checks.
    const auto six = modelgen::fitDiode(
        {{0.1e-3, 0.480}, {1e-3, 0.584}, {5e-3, 0.66}, {10e-3, 0.694}, {50e-3, 0.79}, {100e-3, 0.850}});
    REQUIRE(six.ok);
    CHECK(six.error.size() == 6);
    // Not enough, repeated current, voltage going down.
    CHECK_FALSE(modelgen::fitDiode({{1e-3, 0.5}, {10e-3, 0.6}}).ok);
    CHECK_FALSE(modelgen::fitDiode({{1e-3, 0.5}, {1e-3, 0.6}, {10e-3, 0.7}}).ok);
    const auto swapped = modelgen::fitDiode({{1e-3, 0.6}, {10e-3, 0.5}, {100e-3, 0.8}});
    CHECK_FALSE(swapped.ok);
    CHECK_FALSE(swapped.problem.empty());
    // Points of two variants: fitted, with a warning.
    const auto mixed = modelgen::fitDiode({{0.1e-3, 0.480, "A, fig. 2"}, {1e-3, 0.584, "A, fig. 2"}, {100e-3, 0.86, "B, fig. 3"}});
    REQUIRE(mixed.ok);
    CHECK(mixed.warnings.size() == 1);
    // Hotter points: Vt grows, so N comes out smaller for the same voltages.
    const auto hot = modelgen::fitDiode({{0.1e-3, 0.480}, {1e-3, 0.584}, {100e-3, 0.850}}, 75.0);
    CHECK(hot.n < three.n);
}

TEST_CASE("importer finds the models, the subckt nodes and the vendor's pin note", "[phase6][importer]") {
    const auto scan = importer::scanSpice(readFile("diodo-teste.lib"));
    REQUIRE(scan.models.size() == 3);
    CHECK(scan.models[0].kind == importer::FoundModel::Kind::Subckt);
    CHECK(scan.models[0].name == "DTESTE");
    CHECK(scan.models[0].nodes == std::vector<std::string>{"1", "2"});
    CHECK(scan.models[1].type == "D");
    CHECK(importer::suggestedBase(scan.models[1]) == "diode");
    CHECK(importer::suggestedBase(scan.models[0]).empty()); // a subckt does not say
    CHECK_FALSE(scan.encrypted);
    CHECK(scan.includes.empty());
    CHECK_FALSE(scan.pinNotes.empty());
    // The subckt text brings the .model it uses, and not the unrelated one.
    const std::string text = importer::modelText(scan, 0);
    CHECK(text.find("DMAIN D(") != std::string::npos);
    CHECK(text.find(".SUBCKT DTESTE") != std::string::npos);
    CHECK(text.find("DSOLTO") == std::string::npos);
    CHECK(text.find("+ BV=100") != std::string::npos);

    const auto other = importer::scanSpice(std::string("* x\n.include outro.lib\n") + "$" + "CDNENCSTART\nabc\n");
    CHECK(other.encrypted);
    CHECK(other.includes.size() == 1);
}

TEST_CASE("Phase 6 acceptance: imported subckt, the polarity test catches swapped pins, then it simulates right",
          "[phase6][importer][acceptance]") {
    const auto scan = importer::scanSpice(readFile("diodo-teste.lib"));
    auto part = ComponentFactory::create("diode", "D1");
    auto& d = static_cast<Semiconductor&>(*part);
    d.setExternalModel(Semiconductor::ExternalModel{"DTESTE", true, importer::modelText(scan, 0)});
    d.setPrecision(PrecisionLevel::Advanced);

    // Default wiring: symbol A on node 1, but node 1 is the cathode.
    auto wrong = importer::polarityTest(*part);
    REQUIRE(wrong.ran);
    CHECK_FALSE(wrong.ok);
    CHECK(wrong.reversed);

    // As the vendor note says: node 1 = K, node 2 = A.
    REQUIRE(part->setModelPinOrder({1, 0}));
    auto right = importer::polarityTest(*part);
    REQUIRE(right.ran);
    CHECK(right.ok);
    CHECK_FALSE(right.reversed);
    CHECK(right.forward > 1e-4);

    // In a circuit: about 0,6 V across it, forward.
    const double v = forwardDrop(*part);
    CHECK(v > 0.5);
    CHECK(v < 0.8);
    // Below the advanced level the parameters are used again (no X line).
    d.setPrecision(PrecisionLevel::Intermediate);
    CHECK(d.spiceLine({"a", "k"}).rfind("D", 0) == 0);
    CHECK(d.spiceModelLines().front().find("DTESTE") == std::string::npos);
}

TEST_CASE("importer: a plain .model runs at the advanced level; a broken file is reported", "[phase6][importer]") {
    const auto scan = importer::scanSpice(readFile("diodo-teste.lib"));
    auto part = ComponentFactory::create("diode", "D2");
    auto& d = static_cast<Semiconductor&>(*part);
    d.setExternalModel(Semiconductor::ExternalModel{"DMAIN", false, importer::modelText(scan, 1)});
    d.setPrecision(PrecisionLevel::Advanced);
    CHECK(d.spiceLine({"a", "k"}).find("DMAIN") != std::string::npos);
    const auto ok = importer::polarityTest(*part);
    REQUIRE(ok.ran);
    CHECK(ok.ok);

    d.setExternalModel(Semiconductor::ExternalModel{"DQUEBRADO", true, ".SUBCKT DQUEBRADO 1 2\nQ9 1 2 nao_existe\n.ENDS"});
    const auto bad = importer::polarityTest(*part);
    CHECK_FALSE(bad.ran);
    CHECK_FALSE(bad.error.empty());
}

TEST_CASE("an imported model is kept by the library (modelo.cir) and comes back on the part", "[phase6][library]") {
    library::ComponentDef def;
    def.name = "Diodo importado";
    def.base = "diode";
    def.levels = {"basico", "avancado"};
    def.origin.type = "fabricante";
    def.origin.license = "Termos do fabricante (não redistribuir)";
    def.modelFile = "modelo.cir";
    def.modelName = "DTESTE";
    def.modelSubckt = true;
    def.modelText = importer::modelText(importer::scanSpice(readFile("diodo-teste.lib")), 0);
    library::Variant v;
    v.id = "padrao";
    v.isDefault = true;
    v.pinMap = {{"A", "2"}, {"K", "1"}};
    def.variants = {v};
    const auto dir = std::filesystem::temp_directory_path() / ("simc-p6-" + std::to_string(std::rand()));
    REQUIRE(library::writeComponent(def, dir / "diodo-importado"));
    CHECK(std::filesystem::exists(dir / "diodo-importado" / "modelo.cir"));
    const auto back = library::readComponent(dir / "diodo-importado");
    std::filesystem::remove_all(dir);
    REQUIRE(back);
    CHECK(back->modelName == "DTESTE");
    CHECK(back->modelSubckt);
    CHECK(back->modelText.find(".SUBCKT DTESTE") != std::string::npos);
    auto part = library::instantiate(*back, "", "D1");
    REQUIRE(part);
    part->setPrecision(PrecisionLevel::Advanced);
    const auto test = importer::polarityTest(*part);
    REQUIRE(test.ran);
    CHECK(test.ok);
}

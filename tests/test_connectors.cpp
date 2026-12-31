// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Connectors: in the drawing, in the simulation and on the board.

#include "BoardPage.h"
#include "Board3DWindow.h"
#include "EditorDocument.h"
#include "Examples.h"
#include "Language.h"
#include "LibraryPicker.h"
#include "MainWindow.h"
#include "SchematicFile.h"
#include "SchematicView.h"
#include "SymbolPainter.h"

#include "simc/core/ComponentFactory.h"
#include "simc/core/Connectors.h"
#include "simc/core/Netlist.h"
#include "simc/pcb/BoardCheck.h"
#include "simc/pcb/BoardSync.h"
#include "simc/pcb/Placement.h"
#include "simc/sim/NgspiceEngine.h"
#include "simc/sim-digital/EventSimulator.h"

#include <QApplication>
#include <QPainter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <clocale>

using namespace simc;
using namespace simc::ui;
using namespace simc::pcb;
using Catch::Approx;

int main(int argc, char** argv) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    // Libraries and settings go to a throwaway folder, never to the real home.
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + "/share").toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    QApplication app(argc, argv);
    Language::apply("pt_BR");
    std::setlocale(LC_NUMERIC, "C");
    return Catch::Session().run(argc, argv);
}

namespace {

SimulationResult run(const Circuit& c, const Analysis& a = OpAnalysis{}) {
    Diagnostics d;
    return NgspiceEngine::instance().run(NetlistGenerator::generate(c, a, d));
}
Component& add(Circuit& c, const char* kind, const char* ref) { return c.adopt(ComponentFactory::create(kind, ref)); }

Part* find(Schematic& s, const std::string& ref) {
    for (const auto& p : s.parts())
        if (p.component->reference() == ref) return s.part(p.id);
    FAIL("no part " << ref);
    return nullptr;
}

} // namespace

TEST_CASE("The jack supplies the circuit while something is plugged in", "[connectors]") {
    Schematic s = Examples::supplyBoard();
    const auto on = s.buildCircuit();
    auto r = run(*on.circuit);
    INFO(r.log);
    REQUIRE(r.ok());
    CHECK(*r.opVoltage("vin") == Approx(9.0).epsilon(1e-3));
    CHECK(*r.opVoltage("vout") == Approx(5.0).epsilon(1e-2));

    REQUIRE(find(s, "J1")->component->setParameter("plug", 1));
    const auto off = s.buildCircuit();
    r = run(*off.circuit);
    REQUIRE(r.ok());
    CHECK(std::fabs(*r.opVoltage("vin")) < 1e-3);
}

TEST_CASE("The contact of the jack closes when it is empty", "[connectors]") {
    for (double plug : {0.0, 1.0}) {
        Circuit c;
        auto &j = add(c, "conn-dc", "J1"), &v = add(c, "vdc", "V1"), &r = add(c, "resistor", "R1"), &g = add(c, "ground", "GND");
        j.setParameter("plug", plug);
        c.connect(v.pin(1), g.pin(0));
        c.connect(j.pin("-"), g.pin(0));
        c.connect(v.pin(0), r.pin(0));
        c.connect(r.pin(1), j.pin("SW"));
        c.setNetLabel(j.pin("SW"), "sw");
        const auto res = run(c);
        REQUIRE(res.ok());
        CHECK(*res.opVoltage("sw") == Approx(plug == 0.0 ? 5.0 : 0.0).margin(1e-3));
    }
}

TEST_CASE("USB-C gives 5 V and tells it on the CC pins", "[connectors]") {
    Circuit c;
    auto &j = add(c, "conn-usbc", "J1"), &r = add(c, "resistor", "R1"), &g = add(c, "ground", "GND");
    r.setParameter("value", 5100);
    c.connect(j.pin("GND"), g.pin(0));
    c.connect(j.pin("CC1"), r.pin(0));
    c.connect(r.pin(1), g.pin(0));
    c.setNetLabel(j.pin("VBUS"), "vbus");
    c.setNetLabel(j.pin("CC1"), "cc1");
    const auto res = run(c);
    REQUIRE(res.ok());
    CHECK(*res.opVoltage("vbus") == Approx(5.0).epsilon(1e-3));
    CHECK(*res.opVoltage("cc1") == Approx(5.0 * 5.1 / 61.1).epsilon(1e-3)); // 0.42 V: "default" current
    CHECK(!j.setParameter("voltage", 12));
}

TEST_CASE("Other connectors change nothing in the simulation", "[connectors]") {
    // A divider, alone and with every connector on its middle point.
    Circuit c;
    auto &v = add(c, "vdc", "V1"), &r1 = add(c, "resistor", "R1"), &r2 = add(c, "resistor", "R2"), &g = add(c, "ground", "GND");
    c.connect(v.pin(1), g.pin(0));
    c.connect(v.pin(0), r1.pin(0));
    c.connect(r1.pin(1), r2.pin(0));
    c.connect(r2.pin(1), g.pin(0));
    c.setNetLabel(r2.pin(0), "mid");
    int n = 0;
    for (const auto& spec : Connector::specs()) {
        if (spec.supply) continue;
        auto& j = c.adopt(ComponentFactory::create(spec.kind, "J" + std::to_string(++n)));
        c.connect(j.pin(0), r2.pin(0));
        // A wire that goes only to a connector still has a voltage.
        if (n == 1) c.setNetLabel(j.pin(1), "loose");
    }
    Diagnostics d;
    const auto r = NgspiceEngine::instance().run(NetlistGenerator::generate(c, OpAnalysis{}, d));
    REQUIRE(r.ok());
    CHECK(*r.opVoltage("mid") == Approx(2.5).epsilon(1e-6));
    CHECK(*r.opVoltage("loose") == Approx(0.0).margin(1e-6));
    CHECK(d.items().empty()); // open pins of a connector are normal
}

TEST_CASE("A connector on logic wires keeps the circuit digital", "[connectors]") {
    Circuit c;
    auto &sw = add(c, "lswitch", "SW1"), &inv = add(c, "not", "U1"), &j = add(c, "conn-header", "J1");
    auto &open = add(c, "not", "U2");
    c.connect(sw.pin(0), inv.pin("A"));
    c.connect(inv.pin("Y"), j.pin(0));
    c.connect(open.pin("A"), j.pin(1)); // nothing drives it: unknown, not 0
    c.setNetLabel(inv.pin("Y"), "y");
    c.setNetLabel(open.pin("Y"), "z");
    const auto fast = digital::EventSimulator().run(c, 1e-6);
    CHECK(fast.diagnostics.items().empty());
    CHECK(fast.digital.at("y").back().value == Logic::Low);
    CHECK(fast.digital.at("z").back().value == Logic::Unknown);
    Diagnostics d;
    const auto exact = NgspiceEngine::instance().run(NetlistGenerator::generate(c, TranAnalysis::fromSamples(1e-6, 100), d));
    INFO(exact.log);
    REQUIRE(exact.ok());
    CHECK(d.items().empty());
    CHECK(exact.digital.at("y").back().value == Logic::Low);
    CHECK(exact.digital.at("z").back().value == Logic::Unknown);

    // With DC supplies only, the fast mode still knows what is 1.
    Circuit p;
    auto &jack = add(p, "conn-usbc", "J1"), &g = add(p, "ground", "GND"), &u = add(p, "not", "U1");
    p.connect(jack.pin("GND"), g.pin(0));
    p.connect(jack.pin("VBUS"), u.pin("A"));
    p.setNetLabel(u.pin("Y"), "y");
    const auto r = digital::EventSimulator().run(p, 1e-6);
    CHECK(r.diagnostics.items().empty());
    CHECK(r.digital.at("y").back().value == Logic::Low);
}

TEST_CASE("The number of pins changes without moving the wires", "[connectors]") {
    for (const char* kind : {"conn-header", "conn-header2", "conn-socket", "conn-socket2", "conn-screw", "conn-jst"}) {
        CAPTURE(kind);
        auto j = ComponentFactory::create(kind, "J1");
        const std::string key = j->parameters().at(0).key;
        const auto before = symbolShape(*j);
        REQUIRE(int(before.pins.size()) == j->pinCount());
        CHECK(!j->setParameter(key, 0));
        CHECK(!j->setParameter(key, 41));
        CHECK(!j->setParameter(key, 2.5));
        REQUIRE(j->setParameter(key, 12));
        const auto after = symbolShape(*j);
        REQUIRE(int(after.pins.size()) == j->pinCount());
        CHECK(j->pinCount() == (key == "pins" ? 12 : 24));
        for (std::size_t i = 0; i < before.pins.size(); ++i) CHECK(after.pins[i] == before.pins[i]);
        CHECK(j->clone()->pinCount() == j->pinCount());

        Schematic s, back;
        s.addPart(std::move(j), {{3, 4}});
        QString error;
        REQUIRE(SchematicFile::fromJson(SchematicFile::toJson(s), back, &error));
        CHECK(back.parts().at(0).component->pinCount() == (key == "pins" ? 12 : 24));
    }
}

TEST_CASE("Every connector has pads for all of its pins", "[connectors][pcb]") {
    for (const auto& spec : Connector::specs()) {
        CAPTURE(spec.kind);
        const auto c = ComponentFactory::create(spec.kind, "J1");
        const auto choices = footprintChoices(*c);
        REQUIRE(!choices.empty());
        CHECK(int(choices.front().pins.size()) == c->pinCount());
        for (const auto& choice : choices) {
            CAPTURE(choice.footprint);
            const auto f = makeFootprint(choice.footprint);
            REQUIRE(f);
            const auto numbers = f->padNumbers();
            std::set<std::string> used;
            for (const auto& [pin, pads] : choice.pins) {
                CHECK(c->pinIndex(pin) >= 0);
                std::istringstream in(pads);
                for (std::string pad; std::getline(in, pad, ',');) {
                    CHECK(std::find(numbers.begin(), numbers.end(), pad) != numbers.end());
                    CHECK(used.insert(pad).second);
                }
            }
        }
        CHECK(!choices.front().footprint.empty());
        // The first choice leaves no pad without a pin.
        std::size_t reached = 0;
        for (const auto& [pin, pads] : choices.front().pins) reached += std::size_t(std::count(pads.begin(), pads.end(), ',')) + 1;
        CHECK(reached == makeFootprint(choices.front().footprint)->padNumbers().size());
    }
    // Two rows count across.
    const auto two = makeFootprint("HEADER2-6");
    REQUIRE(two);
    CHECK(two->pads[1].pos - two->pads[0].pos == Pt{2540, 0});
    CHECK(two->pads[2].pos - two->pads[0].pos == Pt{0, 2540});
    CHECK(makeFootprint("JST-XH-3")->pads[1].pos.x - makeFootprint("JST-XH-3")->pads[0].pos.x == 2500);
    CHECK(makeFootprint("JST-PH-3")->pads[1].pos.x - makeFootprint("JST-PH-3")->pads[0].pos.x == 2000);
    for (const char* wrong : {"HEADER2-7", "JST-XH-", "JST-XH-1", "JST-ZZ-3", "JST", "SOCKET-0", "USB-A"}) CHECK(!makeFootprint(wrong));
}

TEST_CASE("Jacks and screw terminals open to the edge of the board", "[connectors][pcb]") {
    for (bool home : {false, true}) {
        CAPTURE(home);
        Board b;
        if (home) b.rules = Rules::homeMade();
        const Schematic s = Examples::supplyBoard();
        syncBoard(b, s);
        REQUIRE(b.partByReference("J1"));
        CHECK(b.partByReference("J1")->footprint == "JACK-DC");
        CHECK(b.partByReference("J2")->footprint == "HEADER-4");
        CHECK(b.partByReference("J3")->footprint == "TERMINAL-2");
        CHECK(netsWithoutConnector(b).empty()); // the jack is the connector
        REQUIRE(buildBoard(b) == 0);
        for (const char* ref : {"J1", "J3"}) {
            CAPTURE(ref);
            const BoardPart& p = *b.partByReference(ref);
            const Box body = p.toBoard(footprintOf(p).body);
            const Pt out = p.outwards();
            const Coord left = out.x > 0 ? b.outline.x1 - body.x1 : out.x < 0 ? body.x0 - b.outline.x0 : out.y > 0 ? b.outline.y1 - body.y1 : body.y0 - b.outline.y0;
            CHECK(left == 0);
        }
        // Fitting the board again does not cover them.
        const Box before = b.outline;
        b.fitOutline(mm(2));
        CHECK(b.outline.x0 >= before.x0);
        CHECK(b.outline.x1 <= before.x1);
    }
}

TEST_CASE("On the board a connector grows with its drawing", "[connectors][pcb]") {
    Schematic s;
    const int id = s.addPart(ComponentFactory::create("conn-header", "J1"), {{0, 0}});
    Board b;
    syncBoard(b, s);
    REQUIRE(b.partByReference("J1")->footprint == "HEADER-6");
    for (const auto& choice : footprintChoices(*s.part(id)->component))
        if (choice.footprint == "SOCKET-6") setFootprint(b, b.partByReference("J1")->id, choice);
    REQUIRE(b.partByReference("J1")->footprint == "SOCKET-6");
    s.part(id)->component->setParameter("pins", 8);
    syncBoard(b, s);
    CHECK(b.partByReference("J1")->footprint == "SOCKET-8"); // still a socket
    CHECK(b.partByReference("J1")->pins.size() == 8);
    s.part(id)->component->setParameter("pins", 3);
    syncBoard(b, s);
    CHECK(b.partByReference("J1")->footprint == "SOCKET-3");
    CHECK(!syncBoard(b, s).changed());
}

// Pictures for the guide: SIMC_SHOTS=folder test_connectors "[.pictures]"
TEST_CASE("Pictures of the connectors", "[.pictures]") {
    const QString folder = qEnvironmentVariable("SIMC_SHOTS");
    REQUIRE(!folder.isEmpty());
    {
        MainWindow w;
        w.resize(1366, 768);
        Schematic s;
        int x = 0, y = 0;
        for (const auto& spec : Connector::specs()) {
            auto c = ComponentFactory::create(spec.kind, "J" + std::to_string(s.parts().size() + 1));
            const auto shape = symbolShape(*c);
            s.addPart(std::move(c), {{x - shape.bodyMin.x, y + 6}});
            x += shape.bodyMax.x - shape.bodyMin.x + 9;
            if (s.parts().size() == 5) x = 0, y = 18;
        }
        QString error;
        QFile f(folder + "/conectores.simc");
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(SchematicFile::toJson(s));
        f.close();
        w.openFile(f.fileName());
        w.show();
        QTest::qWait(150);
        w.grab().save(folder + "/conectores-simbolos.png");
    }
    MainWindow w;
    w.resize(1366, 768);
    w.openExample("supply-board");
    w.show();
    QTest::qWait(150);
    w.grab().save(folder + "/conectores-esquema.png");
    w.showBoard();
    w.boardPage()->makeBoard();
    QSignalSpy done(w.boardPage(), &BoardPage::workFinished);
    if (w.boardPage()->isWorking()) REQUIRE(done.wait(60000));
    QTest::qWait(150);
    w.grab().save(folder + "/conectores-placa.png");
    auto* view = w.boardPage()->show3D();
    view->resize(1200, 800);
    QTest::qWait(300);
    view->grab().save(folder + "/conectores-3d.png");
    {
        EditorDocument doc;
        Board b;
        b.started = true;
        double x = 3;
        for (const char* id : {"HEADER-6", "SOCKET-6", "HEADER2-10", "SOCKET2-10", "TERMINAL-3", "JST-XH-3", "JST-PH-2", "JACK-DC", "USB-C", "JACK-P2"}) {
            BoardPart p;
            p.id = b.newId();
            p.reference = b.nextReference("J");
            p.footprint = id;
            p.boardOnly = true;
            if (footprintOf(p).opening.x < 0) p.rotation = 3;
            const Box c = p.toBoard(footprintOf(p).courtyard), body = p.toBoard(footprintOf(p).body);
            p.pos = {mm(x) - c.x0, mm(20) - body.y1};
            x += toMm(c.width()) + 3;
            b.parts.push_back(p);
        }
        b.outline = {0, 0, mm(x), mm(20)};
        doc.setBoard(b);
        Board3DWindow v(&doc, nullptr);
        v.resize(1600, 800);
        v.show();
        v.view()->look(-15, 42);
        QTest::qWait(300);
        v.grab().save(folder + "/conectores-3d-todos.png");
    }
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// A whole part made by the user: the drawn symbol, the pins and the pads.

#include "ComponentCreator.h"
#include "EditorDocument.h"
#include "FootprintDialog.h"
#include "Language.h"
#include "MainWindow.h"
#include "SchematicFile.h"
#include "SchematicView.h"
#include "SymbolEditor.h"

#include "simc/core/ComponentFactory.h"
#include "simc/pcb/KicadFootprint.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <clocale>

using namespace simc;
using namespace simc::ui;
using Kind = SymbolStroke::Kind;
using Tool = SymbolCanvas::Tool;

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

void move(QWidget* w, QPointF p, Qt::MouseButtons buttons = Qt::NoButton, Qt::KeyboardModifiers mods = {}) {
    QMouseEvent e(QEvent::MouseMove, p, w->mapToGlobal(p), Qt::NoButton, buttons, mods);
    QApplication::sendEvent(w, &e);
}

struct Sheet {
    SymbolEditor& e;
    SymbolCanvas& c = *e.canvas();
    QPoint at(double x, double y) { return c.toScreen({x, y}).toPoint(); }
    void click(double x, double y) {
        move(&c, at(x, y));
        QTest::mouseClick(&c, Qt::LeftButton, {}, at(x, y));
    }
    void drag(double x0, double y0, double x1, double y1, Qt::KeyboardModifiers mods = {}) {
        QTest::mousePress(&c, Qt::LeftButton, mods, at(x0, y0));
        for (int i = 1; i <= 3; ++i) move(&c, QPointF(at(x0, y0)) + QPointF(at(x1, y1) - at(x0, y0)) * i / 3.0, Qt::LeftButton, mods);
        QTest::mouseRelease(&c, Qt::LeftButton, mods, at(x1, y1));
    }
    const BoxDefinition& d() { return c.definition(); }
};

BoxDefinition motor() {
    BoxDefinition d;
    d.behavior = BoxDefinition::Behavior::Subcircuit;
    d.title = "Motor DC";
    d.modelName = "motor";
    d.modelText = ".subckt motor a b\nR1 a m 20\nL1 m b 2m\n.ends\n";
    d.pins = {{"+", "", "a", 'L', 1, false}, {"-", "", "b", 'R', 2, false}};
    return d;
}

BoxDefinition drawnMotor() {
    BoxDefinition d = motor();
    d.ownSymbol = true;
    d.drawing = {{Kind::Ellipse, {{-3, -3}, {3, 3}}}, {Kind::Text, {{0, 0}}, false, "M", 1.6}, {Kind::Arc, {{-2, 1.5}, {0, 2.5}, {2, 1.5}}}, {Kind::Line, {{-1, -2}, {1, -2}, {0, -1}, {-1, -2}}, true}};
    d.pins[0].at = GridPoint{-5, 0};
    d.pins[1].at = GridPoint{5, 0};
    d.showPinNumbers = false;
    return d;
}

bool sameSymbol(const BoxDefinition& a, const BoxDefinition& b) {
    if (a.ownSymbol != b.ownSymbol || a.showPinNames != b.showPinNames || a.showPinNumbers != b.showPinNumbers || a.drawing.size() != b.drawing.size() || a.pins.size() != b.pins.size()) return false;
    for (std::size_t i = 0; i < a.drawing.size(); ++i) {
        const auto &x = a.drawing[i], &y = b.drawing[i];
        if (x.kind != y.kind || x.points != y.points || x.filled != y.filled || x.text != y.text || (x.kind == Kind::Text && x.size != y.size)) return false;
    }
    for (std::size_t i = 0; i < a.pins.size(); ++i)
        if (a.pins[i].at != b.pins[i].at || a.pins[i].side != b.pins[i].side || a.pins[i].name != b.pins[i].name || a.pins[i].number != b.pins[i].number) return false;
    return true;
}

void shot(QWidget& w, const char* name) {
    const QString folder = qEnvironmentVariable("SIMC_SHOTS");
    if (folder.isEmpty()) return;
    w.show();
    QTest::qWait(80);
    w.grab().save(folder + '/' + name + ".png");
}

} // namespace

TEST_CASE("A symbol is drawn with the mouse", "[symbol]") {
    BoxDefinition start = motor();
    SymbolEditor e(start);
    e.show();
    QTest::qWait(30);
    Sheet s{e};
    // It begins as the box it had.
    REQUIRE(s.d().ownSymbol);
    REQUIRE(s.d().drawing.size() == 2);
    CHECK(s.d().drawing[0].kind == Kind::Rect);
    CHECK(boxShape(s.d()).pins == boxShape(start).pins);

    s.c.setTool(Tool::Ellipse);
    s.drag(-2, -2, 1, 2, Qt::ShiftModifier);
    REQUIRE(s.d().drawing.size() == 3);
    const auto circle = s.d().drawing.back();
    CHECK(circle.kind == Kind::Ellipse);
    CHECK(circle.points[1].x - circle.points[0].x == circle.points[1].y - circle.points[0].y);
    CHECK(s.c.tool() == Tool::Select); // ready to adjust it
    CHECK(s.c.stroke() == 2);

    // A line of three corners, ended with Enter.
    s.c.setTool(Tool::Line);
    s.click(-3, 0);
    s.click(0, 1.5);
    s.click(3, 0);
    QTest::keyClick(&s.c, Qt::Key_Return);
    REQUIRE(s.d().drawing.size() == 4);
    CHECK(s.d().drawing.back().points == std::vector<SymbolStroke::Point>{{-3, 0}, {0, 1.5}, {3, 0}});

    // Its middle corner is pulled; then the whole line goes away and back.
    s.drag(0, 1.5, 0, 2.5);
    CHECK(s.d().drawing.back().points[1] == SymbolStroke::Point{0, 2.5});
    QTest::keyClick(&s.c, Qt::Key_Delete);
    CHECK(s.d().drawing.size() == 3);
    s.c.undo();
    CHECK(s.d().drawing.size() == 4);
    s.c.undo();
    CHECK(s.d().drawing.back().points[1] == SymbolStroke::Point{0, 1.5});
    s.c.redo();
    CHECK(s.d().drawing.back().points[1] == SymbolStroke::Point{0, 2.5});

    // Text: a click and then the words.
    s.c.setTool(Tool::Text);
    s.click(0, -2);
    auto* name = e.findChild<QLineEdit*>("symbolName");
    name->selectAll();
    QTest::keyClicks(name, "Meu motor");
    CHECK(s.d().drawing.back().text == "Meu motor");
    s.c.undo(); // the typing is one step
    CHECK(s.d().drawing.back().text != "Meu motor");
    CHECK(s.d().drawing.size() == 5);

    // A new pin above points up, on the grid of the wires.
    s.c.setTool(Tool::Pin);
    const GridPoint top = boxShape(s.d()).bodyMin;
    s.click(1.2, top.y - 2);
    REQUIRE(s.d().pins.size() == 3);
    CHECK(s.d().pins[2].side == 'T');
    CHECK(s.d().pins[2].at == GridPoint{1, top.y - 2});
    CHECK(s.c.pin() == 2);
    // Turned, it stays on the same point of the body.
    auto* side = e.findChild<QComboBox*>("symbolSide");
    side->setCurrentIndex(side->findData(QChar('R')));
    emit side->activated(side->currentIndex());
    CHECK(s.d().pins[2].side == 'R');
    CHECK(s.d().pins[2].at == GridPoint{1 + kOwnPinLength, top.y});
    // Moved with the mouse.
    s.c.setTool(Tool::Select);
    s.drag(1 + kOwnPinLength, top.y, 5, top.y - 1);
    CHECK(s.d().pins[2].at == GridPoint{5, top.y - 1});

    // Another drawing to begin with keeps the pins.
    auto* models = e.findChild<QComboBox*>("symbolModels");
    for (int i = 1; i < models->count(); ++i) {
        emit models->activated(i);
        CHECK(s.d().pins.size() == 3);
        const auto pins = boxShape(s.d()).pins;
        CHECK(!(pins[0] == pins[1]));
        CHECK(s.d().ownSymbol);
    }
}

TEST_CASE("The drawn symbol is saved in the project and in the library", "[symbol]") {
    BoxDefinition d = drawnMotor();
    d.footprint = "TERMINAL-2";
    d.footprintPins = {{"1", "2"}, {"2", "1"}};
    Schematic sheet;
    auto part = ComponentFactory::create("subckt", "X1");
    dynamic_cast<BoxPart&>(*part).setDefinition(d);
    sheet.addPart(std::move(part), {{0, 0}});
    Schematic back;
    REQUIRE(SchematicFile::fromJson(SchematicFile::toJson(sheet), back, nullptr));
    const BoxDefinition& again = *back.parts().front().component->boxDefinition();
    CHECK(sameSymbol(d, again));
    CHECK(again.footprint == d.footprint);
    CHECK(again.footprintPins == d.footprintPins);

    // A file written by hand may be wrong: the bad pieces are left out.
    QByteArray text = SchematicFile::toJson(sheet);
    text.replace("\"arco\"", "\"nuvem\"");
    REQUIRE(SchematicFile::fromJson(text, back, nullptr));
    CHECK(back.parts().front().component->boxDefinition()->drawing.size() == d.drawing.size() - 1);

    library::LibraryManager libs(library::Paths::standard());
    libs.load();
    ComponentCreator creator(&libs, nullptr);
    creator.setDefinition(d);
    creator.nameEdit()->setText("Motor desenhado");
    creator.setFootprint("TERMINAL-2");
    CHECK(sameSymbol(d, creator.definition()));
    QString error, id;
    REQUIRE(creator.save(&error, &id));
    library::LibraryManager fresh(library::Paths::standard());
    fresh.load();
    const auto r = fresh.find(id.toStdString());
    REQUIRE(r);
    REQUIRE(r->def->box);
    CHECK(sameSymbol(d, *r->def->box));
    const auto placed = library::instantiate(*r->def, "", "M1");
    REQUIRE(placed);
    CHECK(placed->boxDefinition()->footprint == "TERMINAL-2");
    CHECK(sameSymbol(d, *placed->boxDefinition()));
}

TEST_CASE("Pins without a place and pins in the same place", "[symbol]") {
    BoxDefinition d = drawnMotor();
    d.pins.push_back({"T", "", "", 'L', 3, false});
    d.pins.push_back({"U", "", "", 'L', 4, false});
    const auto pins = boxShape(d).pins;
    CHECK(pins[0] == GridPoint{-5, 0});
    CHECK(pins[2].x == -5);
    CHECK(!(pins[2] == pins[3]));
    CHECK(!(pins[2] == pins[0]));
    d.pins[3].at = d.pins[0].at;
    const auto checks = checkBox(d);
    CHECK(std::any_of(checks.begin(), checks.end(), [](const BoxCheckItem& i) { return i.code == BoxCheck::PinsTogether && i.detail == "+|U"; }));
}

TEST_CASE("The whole part comes out of one window and reaches the board", "[symbol]") {
    MainWindow w;
    w.resize(1366, 768);
    w.openExample("blink");
    w.show();
    ComponentCreator creator(w.libraries(), &w.document()->schematic(), &w);
    creator.setDefinition(motor());
    creator.nameEdit()->setText("Motor de 5 V");
    CHECK(creator.runTest().ok);
    creator.show();

    // Drawn, with a third pin that also goes to the table.
    QTimer::singleShot(50, [] {
        auto* e = qobject_cast<SymbolEditor*>(QApplication::activeModalWidget());
        REQUIRE(e);
        Sheet s{*e};
        emit e->findChild<QComboBox*>("symbolModels")->activated(3);
        s.c.setTool(Tool::Pin);
        s.click(0, -5);
        QTest::mouseClick(e->findChild<QPushButton*>("primaryButton"), Qt::LeftButton);
    });
    QTest::mouseClick(creator.findChild<QPushButton*>("drawSymbol"), Qt::LeftButton);
    CHECK(creator.pinTable()->rowCount() == 3);
    CHECK(creator.definition().ownSymbol);
    CHECK(creator.definition().pins[2].at == GridPoint{0, -5});
    CHECK(creator.definition().pins[0].target == "a");

    // The pads, with the measures of the part.
    auto* box = creator.findChild<QComboBox*>("creatorFootprint");
    REQUIRE(box);
    QTimer::singleShot(50, [] {
        auto* d = qobject_cast<FootprintDialog*>(QApplication::activeModalWidget());
        REQUIRE(d);
        d->findChild<QLineEdit*>("footprintName")->setText("Motor pequeno");
        d->findChild<QDoubleSpinBox*>("footprintPitch")->setValue(5);
        QTest::mouseClick(d->findChild<QPushButton*>("primaryButton"), Qt::LeftButton);
    });
    emit box->activated(box->count() - 1);
    CHECK(box->currentText() == "Motor pequeno (meu)");
    const auto checks = creator.checks();
    CHECK(std::none_of(checks.begin(), checks.end(), [](const BoxCheckItem& i) { return i.code == BoxCheck::FootprintMissing; }));

    QString error, id;
    REQUIRE(creator.save(&error, &id));
    const auto r = w.libraries()->find(id.toStdString());
    REQUIRE(r);
    CHECK(QFile::exists(QString::fromStdString((r->def->folder / "footprint.kicad_mod").string())));
    // The package takes everything.
    QTemporaryDir folder;
    REQUIRE(creator.exportPackage(folder.filePath("motor.zip"), &error));

    w.document()->edit("motor", [&](Schematic& s) {
        s.addPart(library::instantiate(*r->def, "", "M1"), {{70, 60}});
        return true;
    });
    w.showBoard();
    const auto& parts = w.document()->board().parts;
    const auto m1 = std::find_if(parts.begin(), parts.end(), [](const auto& p) { return p.reference == "M1"; });
    REQUIRE(m1 != parts.end());
    CHECK(pcb::footprintOf(*m1).name == "Motor pequeno");
    CHECK(m1->pins == pcb::PinMap{{"1", "1"}, {"2", "2"}, {"3", "3"}});
}

// Pictures for the guide: SIMC_SHOTS=folder test_creator "[.pictures]"
TEST_CASE("Pictures of a part being made", "[.pictures]") {
    MainWindow w; // its colours
    BoxDefinition d = drawnMotor();
    d.drawing.resize(2);
    ComponentCreator creator(w.libraries(), nullptr, &w);
    creator.nameEdit()->setText("Motor DC 5 V");
    creator.setDefinition(motor());
    shot(creator, "criar-caixa");
    creator.setDefinition(d);
    creator.setFootprint("TERMINAL-2");
    shot(creator, "criar-tudo");
    SymbolEditor e(drawnMotor(), &w);
    e.show();
    QTest::qWait(50);
    e.canvas()->selectPin(0);
    shot(e, "simbolo-pino");
    Sheet s{e};
    s.click(0, 2.5);
    shot(e, "simbolo-arco");
    for (int i = 2; i < 5; ++i) {
        emit e.findChild<QComboBox*>("symbolModels")->activated(i);
        shot(e, qPrintable(QStringLiteral("simbolo-modelo%1").arg(i)));
    }
    w.resize(1366, 768);
    w.openExample("blink");
    w.document()->edit("motor", [&](Schematic& sheet) {
        for (int turn = 0; turn < 3; ++turn) {
            auto part = ComponentFactory::create("subckt", "M" + std::to_string(turn + 1));
            dynamic_cast<BoxPart&>(*part).setDefinition(drawnMotor());
            sheet.addPart(std::move(part), {{20 + 14 * turn, 50}, turn, turn == 2});
        }
        return true;
    });
    shot(w, "motor-no-circuito");
}

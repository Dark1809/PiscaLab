// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Phase 2 acceptance: build the RC circuit of telas/Imagem 1 and 9 using only
// mouse and keyboard events, undo and redo every step, then simulate it.

#include "AnalysisPanel.h"
#include "EditorDocument.h"
#include "LibraryPanel.h"
#include "LibraryPicker.h"
#include "QuickParts.h"
#include "LogicAnalyzerView.h"
#include "Examples.h"
#include "MainWindow.h"
#include "MultimeterPanel.h"
#include "ScopePanel.h"
#include "Knob.h"
#include "ToolBox.h"
#include "CardFilesBox.h"
#include "ExampleCatalog.h"
#include "simc/core/CardDisk.h"
#include "simc/sim/BusModule.h"
#include "SerialPanel.h"
#include "NewProjectDialog.h"
#include "Project.h"
#include "ProjectCard.h"
#include "StartPage.h"
#include "Brand.h"
#include "BugReportDialog.h"
#include "UpdateCheck.h"
#include "WaveformView.h"
#include "SchematicFile.h"
#include "SchematicView.h"
#include "SymbolPainter.h"
#include "SemiconductorEditor.h"
#include "GeneratorDialog.h"
#include "ImportDialog.h"
#include "ComponentCreator.h"
#include "DatasheetDialog.h"
#include "LibraryDialog.h"
#include "PropertiesPanel.h"
#include "CurveView.h"
#include "Language.h"
#include "Theme.h"
#include "UiText.h"
#include "WavePreview.h"

#include "simc/core/BoxPart.h"
#include "simc/mcu/QemuBackend.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/DeviceCurves.h"
#include "simc/core/Digital.h"
#include "simc/core/Semiconductors.h"
#include "simc/importer/Importer.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Sources.h"
#include "simc/sim/NgspiceEngine.h"

#include <clocale>
#include <QApplication>
#include <QAction>
#include <QDir>
#include <QImage>
#include <QPainter>
#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QTreeWidget>
#include <QInputDialog>
#include <QPushButton>
#include <QDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QComboBox>
#include <QElapsedTimer>
#include <QThread>
#include <QLabel>
#include <QTableWidget>
#include <QPlainTextEdit>
#include <QTableWidget>
#include <QToolButton>
#include <QUndoView>
#include <QWheelEvent>
#include <QScreen>
#include <QTabBar>
#include <QToolBar>
#include <QCheckBox>
#include <QProcess>
#include <QUrlQuery>
#include <QTcpServer>
#include <QTcpSocket>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <functional>
#include <optional>
#include <set>

using namespace simc;
using namespace simc::ui;
using Catch::Approx;

namespace {

struct Ui {
    MainWindow window;
    SchematicView* view;
    EditorDocument* doc;
    Ui() {
        window.resize(1400, 900);
        window.show();
        REQUIRE(QTest::qWaitForWindowExposed(&window));
        view = window.schematicView();
        doc = window.document();
        // Start from an empty drawing (File > New, nothing to save).
        doc->reset(Schematic());
        view->setFocus();
    }
    QPoint at(int x, int y) const { return view->toScreen({x, y}).toPoint(); }
    void move(int x, int y) { QTest::mouseMove(view, at(x, y)); }
    void click(int x, int y) {
        move(x, y);
        QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, at(x, y));
    }
    void key(int k, Qt::KeyboardModifiers m = Qt::NoModifier) {
        QWidget* target = QApplication::focusWidget() ? QApplication::focusWidget() : view;
        QTest::keyClick(target, static_cast<Qt::Key>(k), m);
    }
    // "A", type the name in the library search, Enter: the ghost follows the mouse.
    void pick(const char* name) {
        view->setFocus();
        key(Qt::Key_A); // opens "Escolher componente" with the search box
        LibraryPicker* picker = window.findChild<LibraryPanel*>()->picker();
        REQUIRE(picker->isVisible());
        auto* search = picker->findChild<QLineEdit*>();
        QTest::keyClicks(search, QString::fromUtf8(name));
        QTest::keyClick(search, Qt::Key_Return);
        CHECK_FALSE(picker->isVisible());
        REQUIRE(view->tool() == SchematicView::Tool::Place);
    }
    void escape() {
        view->setFocus();
        key(Qt::Key_Escape);
    }
};

// Waits for a simulation run. QSignalSpy hears the runner's signal on the
// worker thread, possibly before the window has handled the result (a
// queued call): process the pending events so the results are on screen.
bool runDone(QSignalSpy& spy, int ms = 60000) {
    if (!spy.wait(ms)) return false;
    for (int i = 0; i < 5; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    return true;
}

// Interactive runs go on until Parar: waits until the screen shows something.
bool showsWithin(int ms, const std::function<bool()>& shown) {
    QElapsedTimer t;
    t.start();
    while (!shown()) {
        if (t.elapsed() > ms) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(2);
    }
    return true;
}

// Parar, and the result of the run that ends.
void stopRun(Ui& ui) {
    QSignalSpy finished(&ui.window.runner(), &SimulationRunner::finished);
    ui.window.stopAction()->trigger();
    // The signal may come before anyone waits for it.
    REQUIRE(showsWithin(10000, [&] { return finished.count() > 0 && !ui.window.runner().isRunning(); }));
    for (int i = 0; i < 5; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
}

void setClock(Ui& ui, double frequency) {
    ui.doc->edit("clock", [&](Schematic& s) {
        for (const auto& p : s.parts())
            if (p.component->kindId() == "clock") return s.part(p.id)->component->setParameter("frequency", frequency);
        return false;
    });
}

int countSteps(EditorDocument* doc) { return doc->undoStack()->count(); }

// The counter of Imagem 4 with ideal logic parts only: it runs in both modes.
Schematic logicCounter() {
    Schematic s;
    auto clk = ComponentFactory::create("clock", "CLK1");
    clk->setParameter("frequency", 2.0);
    s.addPart(std::move(clk), {{0, 0}});                                  // out (4,0)
    auto clr = ComponentFactory::create("lswitch", "SW1");
    clr->setParameter("state", 0.0); // CLR inactive: the counter counts
    s.addPart(std::move(clr), {{0, 6}});                                  // out (3,6)
    s.addPart(ComponentFactory::create("counter4", "U1"), {{12, 2}});     // CLK (7,0) CLR (7,4) Q0..Q3 (17,-1..5)
    s.addPart(ComponentFactory::create("and2", "U2"), {{26, 4}});         // A (22,3) B (22,5) Y (30,4)
    s.addPart(ComponentFactory::create("lled", "D1"), {{35, 4}});         // in (32,4)
    s.addWire({{4, 0}, {7, 0}});
    s.addWire({{3, 6}, {5, 6}, {5, 4}, {7, 4}});
    s.addWire({{17, -1}, {20, -1}});
    s.addWire({{17, 1}, {20, 1}});
    s.addWire({{17, 3}, {22, 3}});
    s.addWire({{17, 5}, {22, 5}});
    s.addWire({{30, 4}, {32, 4}});
    s.addLabel({5, 0}, "CLK");
    s.addLabel({20, -1}, "Q0");
    s.addLabel({20, 1}, "Q1");
    s.addLabel({19, 3}, "Q2");
    s.addLabel({19, 5}, "Q3");
    s.addLabel({31, 4}, "Y");
    return s;
}

} // namespace

TEST_CASE("Phase 2 acceptance: RC built with mouse and keyboard, undo/redo, simulate", "[editor][acceptance]") {
    Ui ui;

    ui.pick("pulso");
    ui.click(0, 0);
    ui.escape();

    ui.pick("resistor");
    ui.click(10, -10);
    ui.escape();

    ui.pick("capacitor");
    ui.key(Qt::Key_R); // rotate the ghost: vertical capacitor
    ui.click(20, 0);
    ui.escape();

    ui.pick("terra");
    ui.click(10, 10);
    ui.escape();
    REQUIRE(ui.doc->schematic().parts().size() == 4);

    // Wires. W, click on a pin, corners follow the mouse, a click on
    // another pin or wire ends the wire.
    ui.view->setFocus();
    ui.key(Qt::Key_W);
    REQUIRE(ui.view->tool() == SchematicView::Tool::Wire);
    ui.click(0, -4);          // V1 +
    ui.move(7, -10);
    ui.key(Qt::Key_Space);    // corner: vertical first
    ui.click(7, -10);         // R1 pin 1: ends the wire
    ui.key(Qt::Key_Space);    // back to horizontal first
    ui.click(13, -10);        // R1 pin 2
    ui.click(20, -3);         // C1 pin 1
    ui.key(Qt::Key_Space);    // vertical first
    ui.click(20, 3);          // C1 pin 2
    ui.click(10, 10);         // ground
    ui.click(0, 4);           // V1 -
    ui.click(10, 10);         // ground again: junction
    ui.escape();
    REQUIRE(ui.doc->schematic().wires().size() == 4);

    // A voltage probe on the capacitor node.
    ui.key(Qt::Key_P);
    ui.click(20, -6);
    ui.escape();

    const Connectivity con = ui.doc->schematic().connectivity();
    CHECK(con.unconnectedPins.empty());
    REQUIRE(ui.doc->schematic().probes().size() == 1);

    const int steps = countSteps(ui.doc);
    CHECK(steps == 9);
    const QByteArray built = SchematicFile::toJson(ui.doc->schematic());

    // Undo everything with Ctrl+Z, then redo everything with Ctrl+Shift+Z.
    for (int i = 0; i < steps; ++i) ui.key(Qt::Key_Z, Qt::ControlModifier);
    CHECK(ui.doc->schematic().empty());
    for (int i = 0; i < steps; ++i) ui.key(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(SchematicFile::toJson(ui.doc->schematic()) == built);

    // Simulate what was drawn: 5 V step through 1 kOhm into 10 uF.
    auto circuit = ui.doc->schematic().buildCircuit();
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(*circuit.circuit, TranAnalysis::fromSamples(20e-3, 2000), d);
    INFO(nl.text());
    CHECK_FALSE(d.hasErrors());
    SimulationResult r = NgspiceEngine::instance().run(nl);
    REQUIRE(r.ok());
    const int probeId = ui.doc->schematic().probes().front().id;
    const std::string net = nl.nets.netOf(circuit.voltageProbePin.at(probeId));
    const SimVector* v = r.voltage(net);
    REQUIRE(v);
    CHECK(*r.valueAt(*v, 10e-3) == Catch::Approx(5.0 * (1 - std::exp(-1.0))).epsilon(0.005));
}

TEST_CASE("editing tools: rotate, mirror, move, copy/paste, delete are undoable", "[editor]") {
    Ui ui;
    ui.pick("resistor");
    ui.click(0, 0);
    ui.escape();
    ui.escape();
    // Select it with a click, then use the shortcuts.
    ui.click(0, 0);
    REQUIRE(ui.view->selection().size() == 1);
    ui.key(Qt::Key_R);
    CHECK(ui.doc->schematic().parts().front().placement.rotation == 1);
    ui.key(Qt::Key_X);
    CHECK(ui.doc->schematic().parts().front().placement.mirrored);

    // Drag it by 5 grid steps.
    QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, ui.at(0, 0));
    QTest::mouseMove(ui.view, ui.at(5, 0));
    QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, ui.at(5, 0));
    CHECK(ui.doc->schematic().parts().front().placement.pos == GridPoint{5, 0});

    ui.key(Qt::Key_C, Qt::ControlModifier);
    ui.key(Qt::Key_V, Qt::ControlModifier);
    REQUIRE(ui.doc->schematic().parts().size() == 2);
    CHECK(ui.doc->schematic().parts().back().component->reference() == "R2");

    ui.key(Qt::Key_A, Qt::ControlModifier);
    ui.view->setFocus();
    ui.key(Qt::Key_Delete);
    CHECK(ui.doc->schematic().empty());

    const int steps = countSteps(ui.doc);
    for (int i = 0; i < steps; ++i) ui.key(Qt::Key_Z, Qt::ControlModifier);
    CHECK(ui.doc->schematic().empty());
    ui.key(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(ui.doc->schematic().parts().size() == 1);
}

TEST_CASE("schematic files round-trip", "[editor]") {
    Ui ui;
    ui.pick("pulso");
    ui.click(0, 0);
    ui.escape();
    Part* p = const_cast<Schematic&>(ui.doc->schematic()).part(ui.doc->schematic().parts().front().id);
    p->component->setParameter("frequency", 1000);
    p->component->setParameter("duty", 25);
    const QByteArray json = SchematicFile::toJson(ui.doc->schematic());
    Schematic back;
    QString error;
    REQUIRE(SchematicFile::fromJson(json, back, &error));
    CHECK(SchematicFile::toJson(back) == json);
    CHECK(*back.parts().front().component->parameter("duty") == Catch::Approx(25));
    CHECK_FALSE(SchematicFile::fromJson("{}", back, &error));
    CHECK_FALSE(error.isEmpty());
}

TEST_CASE("current probe goes on a component, a pin or a wire", "[editor]") {
    Ui ui;
    ui.doc->reset(Examples::rc()); // R1 at (10,-10), wire from R1 pin 2 to C1
    QTest::keyClick(ui.view, Qt::Key_I);
    REQUIRE(ui.view->tool() == SchematicView::Tool::CurrentProbe);
    const size_t before = ui.doc->schematic().probes().size();

    ui.click(10, -10); // R1 body
    ui.click(13, -10); // R1 pin 2
    ui.click(20, -8);  // wire between R1 and C1 (vertical part)
    ui.click(0, 0);    // V1 body
    const auto& probes = ui.doc->schematic().probes();
    REQUIRE(probes.size() == before + 4);
    CHECK(probes[before].partReference == "R1");
    CHECK(probes[before + 1].partReference == "R1");
    CHECK(probes[before + 2].partReference == "R1");
    CHECK(probes[before + 3].partReference == "V1");

    // Clicking on empty space or on ground adds nothing.
    ui.click(40, 40);
    CHECK(ui.doc->schematic().probes().size() == before + 4);

    // And the current is simulated: about 5 mA right after the step.
    auto built = ui.doc->schematic().buildCircuit();
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(*built.circuit, TranAnalysis::fromSamples(10e-3, 1000), d, "t", true);
    SimulationResult r = NgspiceEngine::instance().run(nl);
    REQUIRE(r.ok());
    const SimVector* i = r.deviceCurrent("R1");
    REQUIRE(i);
    CHECK(*r.valueAt(*i, 1e-4) == Catch::Approx(5e-3).epsilon(0.05));
}

int main(int argc, char** argv) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    // Libraries and settings go to a throwaway folder, never to the real home.
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + "/share").toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    QApplication app(argc, argv);
    // Numbers for the simulator always use a decimal point (see NgspiceEngine).
    std::setlocale(LC_NUMERIC, "C");
    return Catch::Session().run(argc, argv);
}

TEST_CASE("Phase 7 acceptance from the editor: 4-bit counter and LED in both modes", "[editor][digital][acceptance]") {
    const auto mode = GENERATE(AnalysisPanel::DigitalMode::Fast, AnalysisPanel::DigitalMode::Accurate);
    Ui ui;
    ui.doc->reset(logicCounter());

    // The example is fully wired: no loose pins.
    {
        auto built = ui.doc->schematic().buildCircuit();
        Diagnostics d;
        built.circuit->resolveNets(d);
        CHECK(d.items().empty());
    }

    // The whole run at once, as the SPICE mode does it.
    setClock(ui, 300.0);
    ui.window.setSpiceMode(true);
    ui.window.analysisPanel()->setDigitalMode(mode);
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger(); // F5
    REQUIRE(runDone(finished));

    const LogicAnalyzerView* la = ui.window.logicAnalyzer();
    const LogicAnalyzerView::Row* bus = nullptr;
    const LogicAnalyzerView::Row* y = nullptr;
    for (const auto& row : la->rows()) {
        if (row.name == QLatin1String("Q[3:0]")) bus = &row;
        if (row.name == QLatin1String("Y")) y = &row;
    }
    REQUIRE(bus);
    REQUIRE(y);
    CHECK(bus->bits.size() == 4);

    // 300 Hz clock, rising edges at T/2 + kT: in the middle of period k the
    // count is k (mod 16). It counts 0..F and Y = Q2·Q3 is 1 for C..F.
    const double T = 1.0 / 300.0;
    for (int k = 0; k < 29; ++k) {
        const double t = T / 2 + k * T + T / 2; // between edges k and k+1
        const int count = (k + 1) % 16;
        INFO("k = " << k);
        CHECK(la->valueText(*bus, t).toStdString() == QString::number(count, 16).toUpper().toStdString());
        CHECK(la->valueText(*y, t).toStdString() == (count >= 12 ? "1" : "0"));
    }
    // 30 edges in 100 ms: the count ends at E, so the LED ends lit.
    const int ledPart = ui.doc->schematic().parts().back().id;
    CHECK(ui.view->litLeds().count(ledPart) == 1);
    ui.window.setSpiceMode(false);
}

TEST_CASE("the shipped counter example matches the built-in one", "[editor][digital]") {
    Schematic s;
    QString error;
    REQUIRE(SchematicFile::load(s, QStringLiteral(SIMC_SOURCE_DIR "/examples/digital/contador-4bits.simc"), &error));
    CHECK(SchematicFile::toJson(s) == SchematicFile::toJson(Examples::counter()));
}

TEST_CASE("a click on a logic switch flips it, without typing", "[editor][digital]") {
    Ui ui;
    ui.doc->reset(logicCounter());
    const Part* sw = nullptr;
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->reference() == "SW1") sw = &p;
    REQUIRE(sw);
    const int id = sw->id;
    const GridPoint at = sw->placement.pos;
    auto state = [&] { return ui.doc->schematic().part(id)->component->parameter("state").value(); };
    CHECK(state() == 0.0);
    ui.click(at.x - 1, at.y);
    CHECK(state() == 1.0);
    ui.click(at.x - 1, at.y);
    CHECK(state() == 0.0);
    // Each flip is one undoable step.
    ui.key(Qt::Key_Z, Qt::ControlModifier);
    CHECK(state() == 1.0);
}

TEST_CASE("while simulating only inputs change; Parar unlocks editing", "[editor][digital]") {
    Ui ui;
    ui.doc->reset(logicCounter());
    ui.window.analysisPanel()->setDigitalMode(AnalysisPanel::DigitalMode::Fast);
    setClock(ui, 40.0);
    ui.doc->undoStack()->setClean();
    ui.window.runAction()->trigger();
    REQUIRE(ui.window.isSimulating());
    CHECK(ui.view->simulating());
    CHECK(ui.window.stopAction()->isEnabled());
    const int ledPart = ui.doc->schematic().parts().back().id;
    auto lit = [&] { return ui.view->litLeds().count(ledPart) == 1; };
    CHECK(showsWithin(5000, lit)); // the count went past C

    // Editing is locked: Delete and clicks on other parts change nothing.
    const QByteArray before = SchematicFile::toJson(ui.doc->schematic());
    ui.view->setFocus();
    ui.key(Qt::Key_A, Qt::ControlModifier);
    ui.key(Qt::Key_Delete);
    ui.click(12, 2); // the counter
    ui.key(Qt::Key_Delete);
    CHECK(SchematicFile::toJson(ui.doc->schematic()) == before);
    CHECK(ui.view->selection().empty());

    // SW1 (CLR) to 1: the counter goes to 0 and stays there.
    ui.click(-1, 6);
    REQUIRE(showsWithin(5000, [&] { return !lit(); }));
    CHECK_FALSE(showsWithin(600, lit));
    CHECK(ui.doc->schematic().parts()[1].component->parameter("state").value() == 1.0);
    CHECK(ui.view->litLeds().count(ledPart) == 0);
    CHECK(ui.window.isSimulating());

    // Flipping inputs during the run adds nothing to the undo history.
    CHECK_FALSE(ui.doc->isModified());

    // Parar: back to editing, with every input as it was before Rodar.
    ui.window.stopAction()->trigger();
    CHECK_FALSE(ui.window.isSimulating());
    CHECK_FALSE(ui.view->simulating());
    CHECK(ui.doc->schematic().parts()[1].component->parameter("state").value() == 0.0);
    CHECK(SchematicFile::toJson(ui.doc->schematic()) == before);
    ui.click(12, 2);
    CHECK(ui.view->selection().size() == 1);
}

TEST_CASE("potentiometer divides the voltage at its wiper position", "[core][editor]") {
    Circuit c;
    auto& v = c.add<VoltageSource>("V1", DcWave{10.0});
    auto& pot = c.add<Potentiometer>("RV1", 10e3, 30.0);
    auto& g = c.add<Ground>("GND");
    c.connect(v.pin(0), pot.pin(0));
    c.connect(pot.pin(2), g.pin(0));
    c.connect(v.pin(1), g.pin(0));
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(c, OpAnalysis{}, d);
    INFO(nl.text());
    SimulationResult r = NgspiceEngine::instance().run(nl);
    REQUIRE(r.ok());
    const std::string wiper = nl.nets.netOf(pot.pin(1));
    // 30 % from pin 1 (10 V): 7 V at the wiper.
    CHECK(*r.opVoltage(wiper) == Catch::Approx(7.0).epsilon(1e-6));
}

TEST_CASE("Phase 3 from the editor: meters in the series circuit show 3 mA and 6 V", "[editor][instruments][acceptance]") {
    Ui ui;
    ui.doc->reset(Examples::meters());
    {
        auto built = ui.doc->schematic().buildCircuit();
        Diagnostics d;
        built.circuit->resolveNets(d);
        CHECK(d.items().empty());
    }
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    const auto& readings = ui.view->meterReadings();
    REQUIRE(readings.size() == 2);
    std::map<std::string, MeterReading> byRef;
    for (const auto& [id, m] : readings) byRef[m.reference] = m;
    CHECK(byRef["AM1"].status == MeterStatus::Ok);
    CHECK(byRef["VM1"].status == MeterStatus::Ok);
    CHECK(UiText::meterDisplay(byRef["AM1"]).toStdString() == "3,00 mA");
    CHECK(UiText::meterDisplay(byRef["VM1"]).toStdString() == "6,00 V");
    // The oscilloscope table has measurements when there are traces.
    ui.window.stopAction()->trigger();
}

TEST_CASE("Phase 4 from the editor: place from the library, save a copy in Minha biblioteca", "[editor][library]") {
    Ui ui;
    library::LibraryManager* libs = ui.window.libraries();
    REQUIRE(libs->find("diodo"));
    CHECK(libs->libraries()[0].components.empty());

    // The diode comes from the basic library, with its variant and pin map.
    ui.pick("diodo");
    ui.click(10, 10);
    ui.escape();
    REQUIRE(ui.doc->schematic().parts().size() == 1);
    const Part& d = ui.doc->schematic().parts().front();
    CHECK(d.component->kindId() == "diode");
    CHECK(d.component->libraryId() == "diodo");
    CHECK(d.component->variantId() == "generico");

    // Adjust it and keep a copy: it appears in the list, marked "minha".
    ui.doc->edit("n", [&](Schematic& s) { return s.part(d.id)->component->setParameter("n", 1.75); });
    REQUIRE(ui.window.saveToLibrary(d.id, QStringLiteral("Meu diodo")));
    REQUIRE(libs->find("meu-diodo"));
    CHECK(libs->find("meu-diodo")->library == 0);
    CHECK(libs->find("meu-diodo")->def->variant("")->pinMap.at("K") == "2");
    auto* tree = ui.window.findChild<LibraryPanel*>()->picker()->list();
    REQUIRE(tree);
    CHECK(!tree->findItems(QStringLiteral("Meu diodo"), Qt::MatchRecursive | Qt::MatchExactly).isEmpty());

    // Placing it gives the adjusted value.
    ui.pick("meu diodo");
    ui.click(20, 10);
    ui.escape();
    REQUIRE(ui.doc->schematic().parts().size() == 2);
    CHECK(ui.doc->schematic().parts().back().component->parameter("n").value() == 1.75);
    CHECK(ui.doc->schematic().parts().back().component->libraryId() == "meu-diodo");
}

TEST_CASE("an LED lights in the drawing when current flows", "[editor][parts]") {
    Ui ui;
    Schematic s;
    s.addPart(ComponentFactory::create("vdc", "V1"), {{0, 0}}); // + (0,-4), - (0,4)
    auto r = ComponentFactory::create("resistor", "R1");
    r->setParameter("value", 300.0);
    s.addPart(std::move(r), {{8, -10}});                                  // (5,-10) (11,-10)
    const int led = s.addPart(ComponentFactory::create("led", "LED1"), {{16, -2}, 1}); // A (16,-5), K (16,1)
    s.addPart(ComponentFactory::create("ground", "GND"), {{0, 10}});
    s.addWire({{0, -4}, {0, -10}, {5, -10}});
    s.addWire({{11, -10}, {16, -10}, {16, -5}});
    s.addWire({{16, 1}, {16, 10}, {0, 10}});
    s.addWire({{0, 4}, {0, 10}});
    ui.doc->reset(std::move(s));
    {
        auto built = ui.doc->schematic().buildCircuit();
        Diagnostics d;
        built.circuit->resolveNets(d);
        CHECK(d.items().empty());
    }
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    CHECK(ui.view->litLeds().count(led) == 1);
    ui.window.stopAction()->trigger();

    // With 1 V the LED stays dark.
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->kindId() == "vdc") {
            const int id = p.id;
            ui.doc->edit("1 V", [&](Schematic& sch) { return sch.part(id)->component->setParameter("dc", 1.0); });
        }
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    CHECK(ui.view->litLeds().count(led) == 0);
    ui.window.stopAction()->trigger();
}

TEST_CASE("a DC motor shows its speed on the drawing while simulating", "[editor][parts]") {
    Ui ui;
    Schematic s;
    s.addPart(ComponentFactory::create("vdc", "V1"), {{0, 0}});           // + (0,-4), - (0,4)
    auto m = ComponentFactory::create("motor-dc", "M1");                    // 12 V, 3000 rpm
    const int motor = s.addPart(std::move(m), {{10, 0}});                   // + (10,-4), - (10,4)
    s.addPart(ComponentFactory::create("ground", "GND"), {{0, 10}});
    s.addWire({{0, -4}, {0, -8}, {10, -8}, {10, -4}});
    s.addWire({{10, 4}, {10, 10}, {0, 10}});
    s.addWire({{0, 4}, {0, 10}});
    for (const auto& p : s.parts())
        if (p.component->kindId() == "vdc") s.part(p.id)->component->setParameter("dc", 12.0);
    ui.doc->reset(std::move(s));
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    // Give the window time to show the result, however slow the machine.
    for (int i = 0; i < 100 && !ui.view->partReadouts().count(motor); ++i) QTest::qWait(50);
    const ResultPtr r = ui.window.lastResult();
    REQUIRE(r);
    // When it fails, say why: the simulator messages and its log.
    std::string why;
    for (const auto& d : r->diagnostics.items()) why += d.subject + " " + d.detail + "\n";
    INFO("diagnostics:\n" << why << "log:\n" << r->log.substr(r->log.size() > 3000 ? r->log.size() - 3000 : 0));
    CHECK(r->ok());
    REQUIRE(ui.view->partReadouts().count(motor) == 1);
    const QString text = ui.view->partReadouts().at(motor);
    INFO(text.toStdString());
    CHECK(text.endsWith(QLatin1String("rpm")));
    ui.window.stopAction()->trigger();
}

TEST_CASE("A net label can get another name after it was placed", "[editor][label]") {
    Ui ui;
    Schematic s;
    s.addPart(ComponentFactory::create("resistor", "R1"), {{0, 0}});  // (-3,0) (3,0)
    s.addPart(ComponentFactory::create("resistor", "R2"), {{20, 0}}); // (17,0) (23,0)
    const int id = s.addLabel({3, 0}, "PD1");
    s.addLabel({17, 0}, "PD0");
    ui.doc->reset(std::move(s));
    ui.view->fitToView();
    const auto name = [&] { return ui.doc->schematic().labels().front().text; };
    const auto joined = [&] {
        auto b = ui.doc->schematic().buildCircuit();
        Diagnostics d;
        const NetMap nets = b.circuit->resolveNets(d);
        const auto& p = ui.doc->schematic().parts();
        return nets.netOf(b.circuit->find(b.partToComponent.at(p[0].id))->pin(1)) ==
               nets.netOf(b.circuit->find(b.partToComponent.at(p[1].id))->pin(0));
    };
    CHECK_FALSE(joined());

    // Answers the dialog with `text` once it is open, and says what it showed.
    QString shown;
    const auto answer = [&](const QString& text) {
        QTimer::singleShot(100, &ui.window, [&shown, text] {
            auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            shown = dialog->textValue();
            dialog->setTextValue(text);
            dialog->accept();
        });
    };
    const QPoint tag = ui.view->toScreen({3, 0}).toPoint() + QPoint(16, 4);

    // Double click on the name.
    answer("PD0");
    QTest::mouseMove(ui.view, tag);
    QTest::mouseClick(ui.view, Qt::LeftButton, Qt::NoModifier, tag);
    QTest::mouseDClick(ui.view, Qt::LeftButton, Qt::NoModifier, tag);
    CHECK(shown == QStringLiteral("PD1"));
    CHECK(name() == "PD0");
    CHECK(joined()); // the new name connects
    CHECK(ui.doc->schematic().labels().front().pos == GridPoint{3, 0}); // and it did not move
    CHECK(countSteps(ui.doc) == 1);
    ui.doc->undoStack()->undo();
    CHECK(name() == "PD1");

    // The label tool on a label corrects it instead of adding another.
    ui.view->setTool(SchematicView::Tool::Label);
    answer("Vout");
    ui.click(3, 0);
    CHECK(name() == "Vout");
    CHECK(ui.doc->schematic().labels().size() == 2);
    ui.escape();

    // Properties panel; an empty name is refused.
    ui.view->setSelection({{ItemType::Label, id}});
    QTest::qWait(20);
    auto* edit = ui.window.findChild<QLineEdit*>("labelName");
    REQUIRE(edit);
    edit->setText("Saida");
    emit edit->editingFinished();
    CHECK(name() == "Saida");
    QTest::qWait(20);
    edit = ui.window.findChild<QLineEdit*>("labelName");
    REQUIRE(edit);
    CHECK(edit->text() == QStringLiteral("Saida"));
    edit->setText("  ");
    emit edit->editingFinished();
    CHECK(name() == "Saida");
}

TEST_CASE("Phase 3: multimeter panel with DMM+ and DMM− leads, in every mode", "[editor][instruments][dmm]") {
    using instruments::DmmMode;
    Ui ui;
    Schematic s;
    auto v1 = ComponentFactory::create("vdc", "V1");
    v1->setParameter("dc", 9.0);
    s.addPart(std::move(v1), {{0, 0}});                         // + (0,-4), - (0,4)
    auto r1 = ComponentFactory::create("resistor", "R1");
    r1->setParameter("value", 1e3);
    s.addPart(std::move(r1), {{10, -10}});                      // (7,-10) (13,-10)
    auto r2 = ComponentFactory::create("resistor", "R2");
    r2->setParameter("value", 2e3);
    s.addPart(std::move(r2), {{20, 0}, 1});                     // (20,-3) (20,3)
    s.addPart(ComponentFactory::create("ground", "GND"), {{10, 10}});
    s.addWire({{0, -4}, {0, -10}, {7, -10}});
    s.addWire({{13, -10}, {20, -10}, {20, -3}});
    s.addWire({{20, 3}, {20, 10}, {0, 10}, {0, 4}});
    s.addLabel({17, -10}, "Vout");
    ui.doc->reset(std::move(s));
    MultimeterPanel* dmm = ui.window.multimeter();
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);

    // Only the red lead: the meter stays blank, like a real one.
    ui.doc->edit("DMM+", [](Schematic& sch) {
        sch.addProbe(Probe{0, ProbeKind::DmmPlus, {20, -6}, {}});
        return true;
    });
    CHECK(dmm->isVisibleTo(&ui.window)); // the panel opened by itself
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    CHECK(dmm->displayText() == QStringLiteral("----"));
    ui.window.stopAction()->trigger();

    // Placing the red lead again moves it (one of each colour).
    ui.doc->edit("DMM+", [](Schematic& sch) {
        sch.addProbe(Probe{0, ProbeKind::DmmPlus, {20, -8}, {}});
        sch.addProbe(Probe{0, ProbeKind::DmmMinus, {5, 10}, {}});
        return true;
    });
    CHECK(ui.doc->schematic().probes().size() == 2);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    CHECK(dmm->displayText() == QStringLiteral("6,00 V")); // 9 V · 2k / 3k

    dmm->modeButton(DmmMode::VoltsAc)->click();
    CHECK(dmm->displayText() == QStringLiteral("0,0 mV"));
    // Sources off, R2 // R1 = 666,7 Ω.
    dmm->modeButton(DmmMode::Ohms)->click();
    CHECK(dmm->displayText() == QStringLiteral("0,667 k\u03A9"));
    dmm->modeButton(DmmMode::Diode)->click();
    CHECK(dmm->displayText() == QStringLiteral("0,667 V"));
    // Current needs a clamp.
    dmm->modeButton(DmmMode::AmpsDc)->click();
    CHECK(dmm->displayText() == QStringLiteral("----"));
    ui.window.stopAction()->trigger();
    ui.doc->edit("I", [](Schematic& sch) {
        sch.addProbe(Probe{0, ProbeKind::Current, {10, -10}, "R1"});
        return true;
    });
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    CHECK(dmm->displayText() == QStringLiteral("3,00 mA"));
    ui.window.stopAction()->trigger();
}

TEST_CASE("Phase 3: oscilloscope scales, trigger and cursor; the meter reads the cursor instant", "[editor][instruments][scope]") {
    Ui ui;
    Schematic s = Examples::rc(); // 0–5 V pulse on R = 1 k, C = 10 µF; CH1 Vin, CH2 Vout
    s.addProbe(Probe{0, ProbeKind::DmmPlus, {20, -6}, {}});
    s.addProbe(Probe{0, ProbeKind::DmmMinus, {10, 10}, {}});
    ui.doc->reset(std::move(s));
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    WaveformView* wave = ui.window.waveform();
    REQUIRE(ui.window.scopePanel()->isVisibleTo(&ui.window));
    auto st = wave->scope();
    REQUIRE(st.enabled);
    REQUIRE(st.channels.size() == 2);
    CHECK(st.channels[0].perDiv == Approx(1.0)); // 0..5 V
    CHECK(st.triggerSource == 0);
    CHECK(st.triggerLevel == Approx(2.5));
    REQUIRE(wave->screenStart());
    // Cursor at 10 ms: Vout = 5·(1 − e^−1) = 3,16 V on the meter.
    wave->setCursors(0.010, std::nullopt);
    CHECK(ui.window.multimeter()->displayText() == QStringLiteral("3,16 V"));
    // Único with a level the signal never reaches: waits for the trigger.
    st.single = true;
    st.triggerLevel = 9.0;
    ui.window.scopePanel()->setSettings(st);
    wave->setScope(ui.window.scopePanel()->settings());
    CHECK_FALSE(wave->screenStart());
    // Ajustar brings everything back.
    ui.window.scopePanel()->autosetButton()->click();
    CHECK(wave->scope().triggerLevel == Approx(2.5));
    ui.window.stopAction()->trigger();
}

TEST_CASE("clean screen: floating tool box, library picker, side bar with used parts and history", "[editor][layout]") {
    Ui ui;
    ui.doc->reset(Examples::rc());
    ToolBox* box = ui.window.toolBox();
    REQUIRE(box);
    CHECK(box->parentWidget() == ui.view); // floats over the drawing
    // Its buttons drive the same actions as the keys.
    QToolButton* wire = box->button(ui.view->action(SchematicView::Command::Wire));
    REQUIRE(wire);
    wire->click();
    CHECK(ui.view->tool() == SchematicView::Tool::Wire);
    box->button(ui.view->action(SchematicView::Command::Select))->click();
    // Dragged by the frame, it stays inside the canvas.
    ui.view->resize(800, 600);
    box->move(5000, 5000);
    box->keepInside();
    CHECK(box->geometry().right() < ui.view->width());
    CHECK(box->geometry().bottom() < ui.view->height());
    const bool v = box->vertical();
    box->setVertical(!v);
    CHECK(box->vertical() == !v);

    // The library button opens the picker; the side bar lists the RC parts
    // by type, and a click on a type places another one like it.
    LibraryPanel* side = ui.window.findChild<LibraryPanel*>();
    box->button(ui.view->action(SchematicView::Command::AddComponent))->click();
    CHECK(side->picker()->isVisible());
    side->picker()->hide();
    QTreeWidget* tree = side->circuitTree();
    QTreeWidgetItem* resistors = nullptr;
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        if (tree->topLevelItem(i)->text(0).startsWith(QStringLiteral("Resistor"))) resistors = tree->topLevelItem(i);
    REQUIRE(resistors);
    CHECK(resistors->childCount() == 1);
    emit tree->itemClicked(resistors, 0);
    CHECK(ui.view->tool() == SchematicView::Tool::Place);
    ui.escape();
    // The undo history is in the side bar, not in the properties.
    CHECK(side->findChild<QUndoView*>());
}

TEST_CASE("SPICE mode: run once, click on a wire or a part to plot it, or tick it in the list", "[editor][spice]") {
    Ui ui;
    ui.doc->reset(Examples::rc());
    ui.doc->edit("sem pontas", [](Schematic& s) {
        std::vector<int> ids;
        for (const auto& p : s.probes()) ids.push_back(p.id);
        for (int id : ids) s.remove({ItemType::Probe, id});
        return true;
    });
    ui.window.setSpiceMode(true);
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    CHECK_FALSE(ui.window.isSimulating());        // the drawing stays editable
    CHECK(ui.window.resultsWindow()->isVisible()); // results open in their own window
    CHECK(ui.view->plotPicking());
    QListWidget* list = ui.window.signalChooser();
    REQUIRE(list->isVisibleTo(ui.window.resultsWindow()));
    // Starts with the named nodes Vin and Vout.
    REQUIRE(ui.window.waveform()->traces().size() == 2);
    // Clicking on R1 adds its current.
    int r1 = 0;
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->reference() == "R1") r1 = p.id;
    emit ui.view->plotPartRequested(r1);
    REQUIRE(ui.window.waveform()->traces().size() == 3);
    CHECK(ui.window.waveform()->traces().back().name == QStringLiteral("I(R1)"));
    CHECK(ui.window.waveform()->traces().back().unit == QStringLiteral("A"));
    // Clicking on the Vin wire removes Vin.
    emit ui.view->plotPointRequested({0, -7});
    CHECK(ui.window.waveform()->traces().size() == 2);
    // The list follows; unticking Vout leaves only I(R1).
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->text() == QStringLiteral("V(Vout)")) list->item(i)->setCheckState(Qt::Unchecked);
    REQUIRE(ui.window.waveform()->traces().size() == 1);
    CHECK(ui.window.waveform()->traces().front().name == QStringLiteral("I(R1)"));
    // An edit ends the picking (the results no longer match the drawing).
    ui.doc->edit("x", [r1](Schematic& s) { return s.part(r1)->component->setParameter("value", 2e3); });
    CHECK_FALSE(ui.view->plotPicking());
    ui.window.setSpiceMode(false);
}

TEST_CASE("double click on a probe opens the oscilloscope window", "[editor][layout]") {
    Ui ui;
    ui.doc->reset(Examples::rc()); // CH1 at (0,-7)
    ui.window.resultsWindow()->hide();
    REQUIRE_FALSE(ui.window.resultsWindow()->isVisible());
    const auto& pr = ui.doc->schematic().probes().front();
    emit ui.view->instrumentActivated({ItemType::Probe, pr.id});
    CHECK(ui.window.resultsWindow()->isVisible());
}

TEST_CASE("a wire segment is dragged straight with the mouse, nothing else moves", "[editor]") {
    Ui ui;
    Schematic s;
    s.addPart(ComponentFactory::create("resistor", "R1"), {{0, 0}}); // pins (-3,0) (3,0)
    s.addWire({{3, 0}, {12, 0}, {12, 6}, {0, 6}});
    ui.doc->reset(std::move(s));
    const int steps = countSteps(ui.doc);
    // Grab the vertical segment at (12,3) and pull it to x = 7.
    ui.move(12, 3);
    QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, ui.at(12, 3));
    ui.move(9, 3);
    ui.move(7, 3);
    QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, ui.at(7, 3));
    const auto& w = ui.doc->schematic().wires().front();
    CHECK(w.points == std::vector<GridPoint>{{3, 0}, {7, 0}, {7, 6}, {0, 6}});
    CHECK(ui.doc->schematic().parts().front().placement.pos == GridPoint{0, 0});
    CHECK(countSteps(ui.doc) == steps + 1);
    // Ctrl+Z puts it back.
    ui.view->action(SchematicView::Command::Undo)->trigger();
    CHECK(ui.doc->schematic().wires().front().points.at(1) == GridPoint{12, 0});
}

TEST_CASE("probes can be placed while simulating, and stay after Parar", "[editor][probes]") {
    Ui ui;
    ui.doc->reset(Examples::rc()); // CH1 Vin at (0,-7), CH2 Vout
    const size_t before = ui.doc->schematic().probes().size();
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    REQUIRE(ui.window.isSimulating());
    REQUIRE(ui.window.waveform()->traces().size() == 2);
    // The probe tools still work; the rest of the drawing stays locked.
    CHECK(ui.view->action(SchematicView::Command::CurrentProbe)->isEnabled());
    CHECK(ui.view->action(SchematicView::Command::VoltageProbe)->isEnabled());
    CHECK_FALSE(ui.view->action(SchematicView::Command::Wire)->isEnabled());
    QTest::keyClick(ui.view, Qt::Key_I);
    REQUIRE(ui.view->tool() == SchematicView::Tool::CurrentProbe);
    int r1 = 0;
    GridPoint at;
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->reference() == "R1") {
            r1 = p.id;
            at = p.placement.pos;
        }
    REQUIRE(r1);
    finished.clear();
    ui.click(at.x, at.y);
    CHECK(ui.doc->schematic().probes().size() == before + 1);
    CHECK(ui.window.isSimulating());
    // The run goes on with the new probe: a third channel, the current of R1.
    REQUIRE(runDone(finished));
    REQUIRE(ui.window.waveform()->traces().size() == 3);
    CHECK(ui.window.waveform()->traces().back().unit == QStringLiteral("A"));
    QTest::keyClick(ui.view, Qt::Key_Escape);
    CHECK(ui.view->tool() == SchematicView::Tool::Select);
    ui.window.stopAction()->trigger();
    CHECK(ui.doc->schematic().probes().size() == before + 1);
}

TEST_CASE("oscilloscope knobs turn the scales; time and level lines measure", "[editor][instruments][scope]") {
    Ui ui;
    ui.doc->reset(Examples::rc());
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    ScopePanel* panel = ui.window.scopePanel();
    WaveformView* wave = ui.window.waveform();
    REQUIRE(wave->scope().enabled);
    // V/div knob of CH1: one click on the right half = next scale (1 -> 2 V).
    Knob* volts = panel->perDivKnob(0);
    REQUIRE(volts);
    CHECK(volts->valueText() == QStringLiteral("1 V"));
    QTest::mouseClick(volts, Qt::LeftButton, Qt::NoModifier, QPoint(volts->width() - 5, volts->height() / 2));
    CHECK(wave->scope().channels[0].perDiv == Approx(2.0));
    CHECK(volts->valueText() == QStringLiteral("2 V"));
    // The wheel on the time knob changes the time base.
    const double t0 = wave->scope().timePerDiv;
    panel->timeKnob()->turn(1);
    CHECK(wave->scope().timePerDiv > t0);
    // Position knob: two steps down = -0,2 div.
    const double pos = wave->scope().channels[1].position;
    panel->positionKnob(1)->turn(-2);
    CHECK(wave->scope().channels[1].position == Approx(pos - 0.2));
    // Trigger level knob: one step = 1/10 of a division of the trigger channel.
    const double lvl = wave->scope().triggerLevel;
    panel->levelKnob()->turn(1);
    CHECK(wave->scope().triggerLevel == Approx(lvl + 0.2).margin(0.11)); // CH1 now 2 V/div

    // Time lines: two vertical cursors, Δt between them.
    panel->timeCursorsButton()->click();
    REQUIRE(wave->cursorA());
    REQUIRE(wave->cursorB());
    CHECK(*wave->cursorB() > *wave->cursorA());
    // Level lines on CH2: two horizontal lines with ΔY.
    panel->levelCursorsButton()->click();
    REQUIRE(wave->levelCursors().on);
    wave->setLevelValues(1.0, 3.5);
    CHECK(wave->levelCursors().y2 - wave->levelCursors().y1 == Approx(2.5));
    // A double click clears the time lines and the button follows.
    QTest::mouseDClick(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 2, wave->height() / 2));
    CHECK_FALSE(wave->cursorA());
    CHECK_FALSE(panel->timeCursorsButton()->isChecked());
    ui.window.stopAction()->trigger();
}

TEST_CASE("SPICE mode: plain plot with LTspice cursors on a trace", "[editor][spice]") {
    Ui ui;
    ui.doc->reset(Examples::rc());
    ui.window.setSpiceMode(true);
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    WaveformView* wave = ui.window.waveform();
    CHECK_FALSE(wave->scope().enabled); // no oscilloscope knobs in SPICE mode
    wave->window()->resize(1000, 460); // the positions below are for this size; the test screen is smaller
    REQUIRE(wave->traces().size() >= 2);
    int vout = -1;
    for (int i = 0; i < wave->traces().size(); ++i)
        if (wave->traces()[i].name.contains(QStringLiteral("vout"), Qt::CaseInsensitive)) vout = i;
    std::string names;
    for (const auto& t : wave->traces()) names += t.name.toStdString() + "; ";
    INFO(names);
    REQUIRE(vout >= 0);
    wave->setCursors(0.010, 0.020);
    wave->setCursorTraces(vout, vout);
    // Vout at 10 ms = 5·(1 − e^−1).
    REQUIRE(wave->cursorValue(0));
    CHECK(*wave->cursorValue(0) == Approx(5.0 * (1.0 - std::exp(-1.0))).epsilon(0.01));
    CHECK(*wave->cursorValue(1) > *wave->cursorValue(0));
    // A click on the plot moves cursor 1 and puts it on the nearest trace.
    QTest::mouseClick(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 3, wave->height() / 2));
    REQUIRE(wave->cursorA());
    CHECK(*wave->cursorA() != Approx(0.010));
    // A probe placed in SPICE mode runs the analysis again and shows up.
    const auto n = wave->traces().size();
    finished.clear();
    int r1 = 0;
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->reference() == "R1") r1 = p.id;
    ui.doc->edit("ponta", [&](Schematic& s) {
        s.addProbe(Probe{0, ProbeKind::Current, s.part(r1)->placement.pos, "R1"});
        return true;
    });
    REQUIRE(runDone(finished));
    CHECK(wave->traces().size() == n + 1);

    // Like LTspice: the current goes on a second y axis (A on the right).
    REQUIRE(wave->axes().size() == 2);
    CHECK(wave->axes()[0].unit == QStringLiteral("V"));
    CHECK(wave->axes()[1].unit == QStringLiteral("A"));
    CHECK(wave->axisOf(int(wave->traces().size()) - 1) == 1);

    // The horizontal line of a cursor is free from its vertical line.
    wave->setCursors(0.010, 0.020);
    wave->setCursorTraces(vout, vout);
    wave->setCursorLevel(1, 1.5);
    CHECK(wave->cursorTraceB() == -1);
    CHECK(*wave->cursorValue(1) == Approx(1.5));
    CHECK(*wave->cursorB() == Approx(0.020)); // x did not move
    // Dragging the horizontal line of cursor 1 frees it too.
    {
        const QRectF r = QRectF(wave->rect()).adjusted(64, 24, -64, -26);
        const auto& ax = wave->axes()[0];
        const double y = *wave->cursorValue(0);
        const int py = int(r.bottom() - (y - ax.min) / (ax.max - ax.min) * r.height());
        const int px = int(r.left() + 0.9 * r.width()); // away from the vertical line
        QTest::mousePress(wave, Qt::LeftButton, Qt::NoModifier, QPoint(px, py));
        QTest::mouseMove(wave, QPoint(px, py - 40));
        QTest::mouseRelease(wave, Qt::LeftButton, Qt::NoModifier, QPoint(px, py - 40));
        CHECK(wave->cursorTraceA() == -1);
        CHECK(*wave->cursorValue(0) > y);
        CHECK(*wave->cursorA() == Approx(0.010));
    }

    // Zoom: into 10..20 ms, back, and everything again.
    const double full0 = wave->viewXMin(), full1 = wave->viewXMax();
    wave->zoomTo(0.010, 0.020);
    CHECK(wave->viewXMin() == Approx(0.010));
    CHECK(wave->viewXMax() == Approx(0.020));
    wave->zoomTo(0.012, 0.014);
    CHECK(wave->zoomBack());
    CHECK(wave->viewXMax() == Approx(0.020));
    wave->zoomFull();
    CHECK(wave->viewXMin() == Approx(full0));
    CHECK(wave->viewXMax() == Approx(full1));
    // A box dragged with the mouse zooms in.
    QTest::mousePress(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 2 - 60, 80));
    QTest::mouseMove(wave, QPoint(wave->width() / 2, 120));
    QTest::mouseRelease(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 2, 120));
    CHECK(wave->viewXMax() - wave->viewXMin() < (full1 - full0) / 2);
    ui.window.setSpiceMode(false);
}

TEST_CASE("oscilloscope screen: drag to move, wheel to zoom, knobs follow", "[editor][instruments][scope]") {
    Ui ui;
    ui.doc->reset(Examples::rc());
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    WaveformView* wave = ui.window.waveform();
    ScopePanel* panel = ui.window.scopePanel();
    REQUIRE(wave->scope().enabled);
    REQUIRE(wave->screenStart());
    const double start = wave->viewXMin();
    const double tpd = wave->scope().timePerDiv;
    const double pos0 = wave->scope().channels[0].position + wave->scope().channels[1].position;
    // Drag the picture left by about one division and up: later times on
    // the screen, the channel under the mouse goes up.
    const QPoint a(wave->width() / 2, wave->height() / 2);
    const int div = int((wave->width() - 66) / 10.0);
    QTest::mousePress(wave, Qt::LeftButton, Qt::NoModifier, a);
    QTest::mouseMove(wave, a + QPoint(-div / 2, -10));
    QTest::mouseMove(wave, a + QPoint(-div, -20));
    QTest::mouseRelease(wave, Qt::LeftButton, Qt::NoModifier, a + QPoint(-div, -20));
    CHECK(wave->scope().delay > 0.5 * tpd);
    CHECK(wave->viewXMin() > start);
    CHECK(wave->scope().channels[0].position + wave->scope().channels[1].position > pos0);
    CHECK_FALSE(wave->cursorA()); // a drag is not a click
    // The horizontal position knob shows the same shift.
    CHECK(panel->delayKnob()->valueText().startsWith(QLatin1Char('+')));
    CHECK(panel->settings().delay == Approx(wave->scope().delay));
    // The wheel zooms in: smaller time/div, and the panel follows.
    QWheelEvent wheel(QPointF(a), QPointF(wave->mapToGlobal(a)), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                      Qt::NoScrollPhase, false);
    QApplication::sendEvent(wave, &wheel);
    CHECK(wave->scope().timePerDiv < tpd);
    CHECK(panel->settings().timePerDiv == Approx(wave->scope().timePerDiv));
    // Home goes back to the trigger point.
    wave->setFocus();
    QTest::keyClick(wave, Qt::Key_Home);
    CHECK(wave->scope().delay == Approx(0.0));
    // A plain click still puts cursor A.
    QTest::mouseClick(wave, Qt::LeftButton, Qt::NoModifier, a);
    CHECK(wave->cursorA());
    ui.window.stopAction()->trigger();
}

TEST_CASE("Phase 5 from the editor: model editor, new variant, compare, switch variant on the part", "[editor][phase5][acceptance]") {
    Ui ui;
    library::LibraryManager* libs = ui.window.libraries();
    ui.pick("diodo");
    ui.click(10, 10);
    ui.escape();
    REQUIRE(ui.doc->schematic().parts().size() == 1);
    const int id = ui.doc->schematic().parts().front().id;

    // The editor opens on the part, with the library semiconductors below it.
    SemiconductorEditor editor(libs, ui.doc->schematic().part(id)->component.get(), &ui.window);
    REQUIRE(editor.hasPart());
    CHECK(editor.list()->count() > 5);
    CHECK(editor.list()->item(0)->text().contains(QStringLiteral("no circuito")));
    CHECK(editor.parameterTable()->rowCount() >= 5);
    REQUIRE(editor.variantBox()->count() == 1);
    const double before = curveValueAt(editor.curveView()->curve().families.at(0), 0.6);

    // A second datasheet: new variant with other numbers. The curve moves.
    editor.addVariant(QStringLiteral("TESTE-B"));
    REQUIRE(editor.variantBox()->count() == 2);
    CHECK(editor.variantBox()->currentIndex() == 1);
    editor.setValue("is", 4e-9);
    editor.setValue("n", 1.9);
    editor.setValue("cjo", std::nullopt); // "não informado"
    const double after = curveValueAt(editor.curveView()->curve().families.at(0), 0.6);
    CHECK(std::fabs(after - before) > 0.2 * before);
    CHECK(editor.modelText()->toPlainText().contains(QStringLiteral("is=4e-09"), Qt::CaseInsensitive));
    bool flagged = false;
    for (int r = 0; r < editor.parameterTable()->rowCount(); ++r)
        if (editor.parameterTable()->item(r, 1)->text() == QStringLiteral("Cjo"))
            flagged = editor.parameterTable()->item(r, 2)->text().startsWith(QStringLiteral("não informado"));
    CHECK(flagged);
    bool isDiffers = false;
    for (const auto& d : editor.comparison(0, 1))
        if (d.key == "is") isDiffers = d.differs;
    CHECK(isDiffers);
    // Back to the first variant: its own numbers and curve.
    editor.selectVariant(0);
    CHECK(curveValueAt(editor.curveView()->curve().families.at(0), 0.6) == Approx(before));

    // Keep both variants as my component, then place it.
    library::ComponentDef mine = editor.current();
    mine.id.clear();
    mine.name = "Meu diodo duplo";
    mine.origin.type = "usuario";
    REQUIRE(libs->saveToUserLibrary(mine));
    ui.window.findChild<LibraryPanel*>()->reloadLibrary();
    ui.pick("meu diodo duplo");
    ui.click(20, 10);
    ui.escape();
    const Part& placed = ui.doc->schematic().parts().back();
    const int pid = placed.id;
    const double isA = placed.component->parameter("is").value();

    // Acceptance: switching the variant on the part changes its parameters (and curve); Ctrl+Z goes back.
    ui.view->setSelection({ItemRef{ItemType::Part, pid}});
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    QComboBox* variantCombo = nullptr;
    for (auto* cb : ui.window.findChildren<QComboBox*>())
        if (cb->toolTip().contains(QStringLiteral("Datasheet usado")) && cb->isVisible()) variantCombo = cb;
    REQUIRE(variantCombo);
    REQUIRE(variantCombo->count() == 2);
    REQUIRE(ui.window.setVariant(pid, variantCombo->itemData(1).toString().toStdString()));
    const Component& now = *ui.doc->schematic().part(pid)->component;
    CHECK(now.parameter("is").value() == Approx(4e-9));
    CHECK(now.variantId() == variantCombo->itemData(1).toString().toStdString());
    CHECK(*diodeVoltageAt(now, 10e-3) < 0.75);
    ui.doc->undoStack()->undo();
    CHECK(ui.doc->schematic().part(pid)->component->parameter("is").value() == Approx(isA));
}

TEST_CASE("Phase 5: a part past its datasheet limit turns red with a warning", "[editor][phase5][limits]") {
    Ui ui;
    Schematic s;
    s.addPart(ComponentFactory::create("vdc", "V1"), {{0, 0}});
    auto r = ComponentFactory::create("resistor", "R1");
    r->setParameter("value", 300.0);
    s.addPart(std::move(r), {{8, -10}});
    auto ledPart = ComponentFactory::create("led", "LED1");
    ledPart->setLimit("imax", 5e-3); // ~10 mA will flow
    const int led = s.addPart(std::move(ledPart), {{16, -2}, 1});
    s.addPart(ComponentFactory::create("ground", "GND"), {{0, 10}});
    s.addWire({{0, -4}, {0, -10}, {5, -10}});
    s.addWire({{11, -10}, {16, -10}, {16, -5}});
    s.addWire({{16, 1}, {16, 10}, {0, 10}});
    s.addWire({{0, 4}, {0, 10}});
    ui.doc->reset(std::move(s));
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    REQUIRE(ui.view->burntParts().count(led) == 1);
    CHECK(ui.view->burntParts().at(led).contains(QStringLiteral("LED1")));
    ui.window.stopAction()->trigger();

    // A bigger resistor: inside the limit, no longer red.
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->kindId() == "resistor") {
            const int rid = p.id;
            ui.doc->edit("2k", [&](Schematic& sch) { return sch.part(rid)->component->setParameter("value", 2000.0); });
        }
    CHECK(ui.view->burntParts().empty());
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    CHECK(ui.view->burntParts().empty());
    ui.window.stopAction()->trigger();
}

TEST_CASE("Phase 5: Monte Carlo in SPICE mode draws every run behind the nominal curve", "[editor][phase5][montecarlo]") {
    Ui ui;
    ui.doc->reset(Examples::rc());
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->kindId() == "resistor") {
            const int id = p.id;
            ui.doc->edit("avançado", [&](Schematic& s) {
                s.part(id)->component->setPrecision(PrecisionLevel::Advanced);
                return s.part(id)->component->setParameter("tolerance", 20.0);
            });
        }
    ui.window.setSpiceMode(true);
    ui.window.setMonteCarloRuns(6);
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    auto* wave = ui.window.waveform();
    REQUIRE(!wave->traces().isEmpty());
    const auto& extras = wave->extraTraces();
    REQUIRE(extras.size() == 5 * wave->traces().size());
    // V(vout) at 5 ms differs between runs (R changed), and stays near the nominal.
    int vout = 0;
    for (int i = 0; i < wave->traces().size(); ++i)
        if (wave->traces()[i].name.contains(QStringLiteral("vout"), Qt::CaseInsensitive)) vout = i;
    std::set<double> mid;
    for (const auto& e : extras)
        if (e.parent == vout) mid.insert(e.y[e.y.size() / 4]);
    CHECK(mid.size() == 5);
    ui.window.setMonteCarloRuns(1);
}

TEST_CASE("Phase 5: Monte Carlo also in interactive mode, on the oscilloscope", "[editor][phase5][montecarlo]") {
    Ui ui;
    ui.doc->reset(Examples::rc());
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->kindId() == "resistor") {
            const int id = p.id;
            ui.doc->edit("avançado", [&](Schematic& s) {
                s.part(id)->component->setPrecision(PrecisionLevel::Advanced);
                return s.part(id)->component->setParameter("tolerance", 20.0);
            });
        }
    ui.window.setSpiceMode(false);
    ui.window.setMonteCarloRuns(4);
    QSignalSpy finished(const_cast<SimulationRunner*>(&ui.window.runner()), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(finished));
    auto* wave = ui.window.waveform();
    REQUIRE(!wave->traces().isEmpty());
    CHECK(wave->extraTraces().size() == 3 * wave->traces().size());
    ui.window.stopAction()->trigger();
    ui.window.setMonteCarloRuns(1);
}

TEST_CASE("Phase 6 from the editor: generate the diode model from datasheet points", "[editor][phase6]") {
    Ui ui;
    GeneratorDialog dlg(ui.window.libraries(), QStringLiteral("teste"), true, &ui.window);
    dlg.setPoints({{0.1e-3, 0.480}, {1e-3, 0.584}, {10e-3, 0.694}, {100e-3, 0.850}});
    dlg.setOptional(4e-12, 20e-9, 100.0);
    REQUIRE(dlg.fit().ok);
    CHECK(dlg.fit().n == Approx(1.746).epsilon(0.001));
    CHECK(dlg.resultTable()->rowCount() == 6);
    CHECK(dlg.errorTable()->rowCount() == 4);
    CHECK(dlg.modelText().contains(QStringLiteral("Bv=100")));
    library::Variant v;
    dlg.applyTo(v);
    CHECK(v.parameter("is").value() == Approx(2.42e-9).epsilon(0.01));
    CHECK(v.limits.at("vmax") == 100.0);
    CHECK(v.details.at("n").condition == "27 °C");
    // Saved as a generic model, it can be placed and simulates with those numbers.
    REQUIRE(ui.window.libraries()->saveToUserLibrary(dlg.makeComponent(QStringLiteral("Diodo gerado"))));
    const auto r = ui.window.libraries()->find("diodo-gerado");
    REQUIRE(r);
    CHECK(r->def->origin.type == "generico");
    CHECK(r->def->license == "CC0-1.0");
    auto part = library::instantiate(*r->def, "", "D1");
    CHECK(part->parameter("rs").value() == Approx(0.58).epsilon(0.01));
}

TEST_CASE("Phase 6 from the editor: import a .subckt, fix the pins with the polarity test, place it", "[editor][phase6][acceptance]") {
    Ui ui;
    ImportDialog dlg(ui.window.libraries(), &ui.window);
    REQUIRE(dlg.openFile(QStringLiteral(SIMC_SOURCE_DIR "/tests/data/diodo-teste.lib")));
    CHECK(dlg.scan().models.size() == 3);
    dlg.selectModel(0); // the .subckt
    dlg.setBase("diode");
    // Default wiring A -> node 1: the test says the pins are swapped.
    REQUIRE(dlg.testResult().ran);
    CHECK(dlg.testResult().reversed);
    dlg.setNode(0, 1); // A -> node 2
    dlg.setNode(1, 0); // K -> node 1
    REQUIRE(dlg.testResult().ran);
    CHECK(dlg.testResult().ok);
    dlg.nameEdit()->setText(QStringLiteral("Diodo importado teste"));
    QString err;
    REQUIRE(dlg.importNow(&err));
    ui.window.findChild<LibraryPanel*>()->reloadLibrary();
    const auto r = ui.window.libraries()->find("diodo-importado-teste");
    REQUIRE(r);
    CHECK(r->def->origin.type == "fabricante");
    CHECK(r->def->variant("")->pinMap.at("A") == "2");

    // Placed from the library: advanced level, an X line, and it conducts the right way.
    ui.pick("diodo importado teste");
    ui.click(10, 10);
    ui.escape();
    const Component& c = *ui.doc->schematic().parts().back().component;
    CHECK(c.precision() == PrecisionLevel::Advanced);
    CHECK(importer::polarityTest(c).ok);
    // It survives saving the drawing.
    const QString file = QDir::temp().filePath(QStringLiteral("simc-p6-%1.simc").arg(QCoreApplication::applicationPid()));
    QString ferr;
    REQUIRE(SchematicFile::save(ui.doc->schematic(), file, &ferr));
    Schematic back;
    REQUIRE(SchematicFile::load(back, file, &ferr));
    QFile::remove(file);
    const auto* sc = dynamic_cast<const Semiconductor*>(back.parts().back().component.get());
    REQUIRE(sc);
    REQUIRE(sc->externalModel());
    CHECK(sc->externalModel()->name == "DTESTE");
}

namespace {
// Lit state of a part over `ms` milliseconds of a live run: how many times it changed.
int countBlinks(Ui& ui, int partId, int ms, bool* everOn = nullptr) {
    bool last = ui.view->litLeds().count(partId) > 0;
    int changes = 0;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QTest::qWait(20);
        const bool now = ui.view->litLeds().count(partId) > 0;
        if (now != last) ++changes;
        if (now && everOn) *everOn = true;
        last = now;
    }
    return changes;
}
} // namespace

TEST_CASE("Phase 8 acceptance: blink.hex blinks an LED in a circuit built in the editor", "[editor][phase8][acceptance]") {
    Ui ui;
    ui.window.setSpiceMode(false);
    ui.pick("ATmega328P");
    ui.click(0, 0);
    ui.escape();
    ui.pick("Fonte de tens");
    ui.click(-20, 3);
    ui.escape();
    ui.pick("Resistor");
    ui.click(15, 5);
    ui.escape();
    ui.pick("LED vermelho");
    ui.click(23, 5);
    ui.escape();
    ui.pick("Terra");
    ui.click(-20, 19);
    ui.escape();
    REQUIRE(ui.doc->schematic().parts().size() == 5);
    const auto* chip = dynamic_cast<const BoxPart*>(ui.doc->schematic().parts().front().component.get());
    REQUIRE(chip);
    CHECK(chip->definition().chip == "atmega328p");

    // The chip is drawn like the PDIP-28 package: VCC is pin 7, GND pin 8,
    // PB5 pin 19.
    ui.view->setFocus();
    ui.key(Qt::Key_W);
    ui.click(-20, -1); // V1 +
    ui.click(-9, -1);  // VCC (pin 7)
    ui.click(-20, 7);  // V1 -
    ui.click(-20, 19); // ground
    ui.click(-9, 1);   // GND (pin 8)
    ui.click(-13, 1);
    ui.click(-13, 19);
    ui.click(-20, 19);
    ui.click(9, 5);    // PB5 (pin 19)
    ui.click(12, 5);   // R1
    ui.click(18, 5);
    ui.click(20, 5);   // LED anode
    ui.click(26, 5);   // LED cathode
    ui.click(29, 5);
    ui.click(29, 19);
    ui.click(-13, 19); // on the ground wire: junction
    ui.escape();
    const Connectivity con = ui.doc->schematic().connectivity();
    CHECK(con.unconnectedPins.empty()); // free I/O pins of the chip give no warning

    // The program, as "Programa…" in the properties panel sets it.
    const int chipId = ui.doc->schematic().parts().front().id;
    const std::string hex = (ui.window.libraries()->paths().basicLibrary / "atmega328p" / "exemplos" / "pisca-led.hex").string();
    ui.doc->edit("programa", [&](Schematic& s) {
        dynamic_cast<BoxPart*>(s.part(chipId)->component.get())->setProgram(hex);
        return true;
    });
    int ledId = 0;
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->kindId() == "led") ledId = p.id;
    REQUIRE(ledId);

    // Interactive mode: the LED blinks live, in real time.
    ui.window.runAction()->trigger();
    bool everOn = false;
    const int changes = countBlinks(ui, ledId, 2300, &everOn);
    ui.window.stopAction()->trigger();
    QTest::qWait(200);
    CHECK(everOn);
    CHECK(changes >= 3); // on at ~0,03 s, off at ~0,55 s, on at ~1,06 s...
    CHECK(changes <= 6);
}

TEST_CASE("Phase 8: a button pressed while the chip runs, without restarting it", "[editor][phase8]") {
    Ui ui;
    ui.window.setSpiceMode(false);
    const std::string hex = (ui.window.libraries()->paths().basicLibrary / "atmega328p" / "exemplos" / "botao-led.hex").string();
    ui.doc->reset(Examples::button(hex));
    CHECK(ui.doc->schematic().connectivity().unconnectedPins.empty());
    int ledId = 0, buttonId = 0;
    for (const auto& p : ui.doc->schematic().parts()) {
        if (p.component->kindId() == "led") ledId = p.id;
        if (p.component->kindId() == "button") buttonId = p.id;
    }
    ui.window.runAction()->trigger();
    QTest::qWait(400);
    REQUIRE(ui.window.runner().isRunning());
    CHECK_FALSE(ui.view->litLeds().count(ledId));
    QSignalSpy finished(&ui.window.runner(), &SimulationRunner::finished);
    ui.view->operateInput(buttonId, 0); // press (the button stays closed until released)
    bool lit = false;
    for (int i = 0; i < 40 && !lit; ++i) {
        QTest::qWait(25);
        lit = ui.view->litLeds().count(ledId) > 0;
    }
    CHECK(lit);
    CHECK(finished.isEmpty()); // same run: the program was not restarted
    ui.view->operateInput(buttonId, 0); // release
    bool off = false;
    for (int i = 0; i < 40 && !off; ++i) {
        QTest::qWait(25);
        off = ui.view->litLeds().count(ledId) == 0;
    }
    CHECK(off);
    ui.window.stopAction()->trigger();
    QTest::qWait(200);
}

TEST_CASE("Phase 8: SPICE mode simulates the microcontroller once and plots the pin", "[editor][phase8]") {
    Ui ui;
    const std::string hex = (ui.window.libraries()->paths().basicLibrary / "atmega328p" / "exemplos" / "pisca-led.hex").string();
    ui.doc->reset(Examples::blink(hex));
    ui.window.setSpiceMode(true);
    ui.window.analysisPanel()->setTransient(1.2, 1200);
    QSignalSpy done(&ui.window.runner(), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(done));
    REQUIRE(ui.window.lastResult());
    const auto& r = *ui.window.lastResult();
    REQUIRE(r.ok());
    const SimVector* d13 = r.voltage("d13");
    REQUIRE(d13);
    int edges = 0;
    bool high = d13->real.front() > 2.5;
    for (double v : d13->real) {
        if ((v > 2.5) != high) ++edges;
        high = v > 2.5;
    }
    CHECK(edges >= 2);
    CHECK(r.serial.at("U1").find("Ola do ATmega328P") != std::string::npos);

    // A drawing without the program says what to do, and still simulates.
    ui.doc->edit("sem programa", [&](Schematic& s) {
        dynamic_cast<BoxPart*>(s.parts().front().component.get())->setProgram("");
        return true;
    });
    QSignalSpy again(&ui.window.runner(), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(again));
    CHECK(ui.window.lastResult()->ok());
}

TEST_CASE("Phase 8: Criar componente builds a board, tests D13, saves and exports it", "[editor][phase8]") {
    Ui ui;
    ComponentCreator dlg(ui.window.libraries(), &ui.doc->schematic(), &ui.window);
    dlg.nameEdit()->setText(QStringLiteral("Placa Arduino de teste"));
    CHECK(dlg.trademarkWarning()->isVisibleTo(&dlg)); // "Arduino" is a trademark
    dlg.setBehavior(ComponentCreator::Microcontroller);
    dlg.fillPins(ComponentCreator::Preset::BoardPins);
    CHECK(dlg.pinTable()->rowCount() == 26);
    const auto checks = dlg.checks();
    auto has = [&](BoxCheck c) {
        return std::any_of(checks.begin(), checks.end(), [&](const BoxCheckItem& i) { return i.code == c; });
    };
    CHECK(has(BoxCheck::PinsNamed));
    CHECK(has(BoxCheck::TargetsUnique));
    CHECK(has(BoxCheck::ChipKnown));
    CHECK(has(BoxCheck::PowerOk));
    CHECK(has(BoxCheck::FootprintMissing));
    CHECK(dlg.testButton()->text() == QStringLiteral("Rodar o teste do D13"));

    const auto test = dlg.runTest();
    INFO(test.message.toStdString());
    CHECK(test.ok);
    CHECK(test.toggles >= 2);

    // A warning never blocks: two pins on PB5 is still saved.
    dlg.addPin(QStringLiteral("EXTRA"), QString(), QStringLiteral("PB5"), 'B');
    const auto warned = dlg.checks();
    CHECK(std::any_of(warned.begin(), warned.end(), [](const BoxCheckItem& i) { return i.code == BoxCheck::TargetRepeated; }));
    QString err, id;
    REQUIRE(dlg.save(&err, &id));
    const auto r = ui.window.libraries()->find(id.toStdString());
    REQUIRE(r);
    REQUIRE(r->def->box);
    CHECK(r->def->box->boardLed == "PB5");
    CHECK(r->def->box->regulator);
    CHECK(r->def->category == "Microcontroladores");

    const QString zip = QDir::temp().filePath(QStringLiteral("simc-p8-%1.zip").arg(QCoreApplication::applicationPid()));
    REQUIRE(dlg.exportPackage(zip, &err));
    CHECK(QFileInfo(zip).size() > 100);
    QFile::remove(zip);

    // Placed from the library, it is a microcontroller with the board LED,
    // and the drawing keeps it when saved and opened again.
    ui.window.findChild<LibraryPanel*>()->reloadLibrary();
    ui.pick("Placa Arduino de teste");
    ui.click(0, 0);
    ui.escape();
    const auto* box = dynamic_cast<const BoxPart*>(ui.doc->schematic().parts().back().component.get());
    REQUIRE(box);
    CHECK(box->pinCount() == 27);
    CHECK(box->pinIndex("D13") >= 0);
    Schematic back;
    QString ferr;
    REQUIRE(SchematicFile::fromJson(SchematicFile::toJson(ui.doc->schematic()), back, &ferr));
    const auto* again = dynamic_cast<const BoxPart*>(back.parts().back().component.get());
    REQUIRE(again);
    CHECK(again->definition().boardLed == "PB5");
    CHECK(again->definition().pins.size() == 27);
}

TEST_CASE("Phase 8: a part made from the circuit in the editor", "[editor][phase8]") {
    Ui ui;
    ui.doc->reset(Examples::rc()); // labels Vin and Vout become the pins
    ComponentCreator dlg(ui.window.libraries(), &ui.doc->schematic(), &ui.window);
    dlg.nameEdit()->setText(QStringLiteral("Filtro RC"));
    REQUIRE(dlg.useDrawing());
    CHECK(dlg.behavior() == ComponentCreator::FromCircuit);
    CHECK(dlg.pinTable()->rowCount() == 2);
    const auto checks = dlg.checks();
    CHECK(std::any_of(checks.begin(), checks.end(), [](const BoxCheckItem& i) { return i.code == BoxCheck::ModelOk; }));
    CHECK(dlg.runTest().ok);
    QString err, id;
    REQUIRE(dlg.save(&err, &id));
    const auto r = ui.window.libraries()->find(id.toStdString());
    REQUIRE(r);
    CHECK(r->def->base == "subckt");
    CHECK(r->def->modelText.find(".subckt filtro_rc vin vout") != std::string::npos);
}

TEST_CASE("Phase 8: the properties panel of the chip offers the program", "[editor][phase8]") {
    Ui ui;
    ui.doc->reset(Examples::blink(""));
    ui.view->setSelection({{ItemType::Part, ui.doc->schematic().parts().front().id}});
    QTest::qWait(50);
    QCoreApplication::processEvents();
    auto* panel = ui.window.findChild<PropertiesPanel*>();
    REQUIRE(panel);
    bool program = false, edit = false;
    for (auto* b : panel->findChildren<QPushButton*>()) {
        program |= b->text() == QStringLiteral("Programa…");
        edit |= b->text() == QStringLiteral("Editar componente…");
    }
    CHECK(program);
    CHECK(edit);
}

TEST_CASE("Batch of AVR chips: an ATtiny85 powered by a +5V terminal blinks its LED", "[editor][phase8][chips]") {
    Ui ui;
    ui.window.setSpiceMode(false);
    const std::string hex = (ui.window.libraries()->paths().basicLibrary / "attiny85" / "exemplos" / "pisca-led.hex").string();
    ui.doc->reset(Examples::tiny85(hex));
    CHECK(ui.doc->schematic().connectivity().unconnectedPins.empty());
    int ledId = 0;
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->kindId() == "led") ledId = p.id;
    REQUIRE(ledId);
    ui.window.runAction()->trigger();
    bool everOn = false;
    const int changes = countBlinks(ui, ledId, 1700, &everOn);
    ui.window.stopAction()->trigger();
    QTest::qWait(200);
    CHECK(everOn);
    CHECK(changes >= 2);
    CHECK(changes <= 5);
}

namespace {
// SIMC_SHOTS=<folder> saves the screens, to look at them.
void shot(QWidget& w, const char* name) {
    const QString dir = qEnvironmentVariable("SIMC_SHOTS");
    if (dir.isEmpty()) return;
    QApplication::processEvents();
    w.grab().save(dir + QLatin1Char('/') + QString::fromLatin1(name));
}
} // namespace

TEST_CASE("Displays show the program while it runs, and keep the last picture until an edit", "[editor][displays]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    const auto hex = ui.window.libraries()->paths().basicLibrary / "atmega328p" / "exemplos" / "lcd-paralelo.hex";
    ui.doc->reset(Examples::lcdParallel(hex.string()));
    ui.view->fitToView();
    const auto part = [&](const char* ref) { return ui.doc->schematic().partByReference(ref); };
    const int id = part("LCD1")->id;
    QSignalSpy finished(&ui.window.runner(), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    const auto text = [&] {
        const auto it = ui.view->displays().find(id);
        return it == ui.view->displays().end() || it->second.text.empty() ? std::string() : it->second.text[0];
    };
    CHECK(QTest::qWaitFor([&] { return text() == "Oi, PiscaLab!   "; }, 8000));
    // Turning the contrast away: the app says what to do, until it is back.
    ui.view->operateInput(part("RV1")->id, -85.0);
    CHECK(QTest::qWaitFor([&] { return ui.view->noticeIsProblem(); }, 8000));
    CHECK(ui.view->notice().contains(QStringLiteral("V0")));
    ui.view->operateInput(part("RV1")->id, 85.0);
    CHECK(QTest::qWaitFor([&] { return !ui.view->noticeIsProblem(); }, 8000));
    ui.window.stopAction()->trigger();
    CHECK(QTest::qWaitFor([&] { return finished.count() > 0; }, 8000));
    CHECK(text() == "Oi, PiscaLab!   ");
    ui.doc->edit(QStringLiteral("R"), [&](Schematic& s) { return s.part(id)->component->setParameter("screen", 1.0); });
    CHECK(ui.view->displays().empty());
}

TEST_CASE("A 7-segment digit on a supply lights without any chip", "[editor][displays]") {
    Ui ui;
    Schematic s;
    s.addPart(ComponentFactory::create("seg7", "DS1"), {{0, 0}}); // d (-2,9), COM1 (0,9)
    s.addPart(ComponentFactory::create("ground", "GND"), {{0, 12}});
    s.addWire({{0, 9}, {0, 12}});
    auto r1 = ComponentFactory::create("resistor", "R1");
    r1->setParameter("value", 330.0);
    s.addPart(std::move(r1), {{-6, 12}}); // (-9,12) (-3,12)
    s.addWire({{-3, 12}, {-2, 12}, {-2, 9}});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-9, 12}});
    ui.doc->reset(s);
    const int id = ui.doc->schematic().partByReference("DS1")->id;
    ui.window.runAction()->trigger();
    REQUIRE(QTest::qWaitFor([&] { return ui.view->displays().count(id) > 0; }, 8000));
    const auto& levels = ui.view->displays().at(id).segments;
    REQUIRE(levels.size() == 8);
    CHECK(levels[3] > 0.9);
    CHECK(levels[0] < 0.01);
}

TEST_CASE("The names of a 7-segment display are written inside its body", "[editor][displays]") {
    Ui ui;
    ui.window.resize(1366, 768);
    Schematic s;
    int turn = 0;
    for (const char* kind : {"seg7", "seg7x4"})
        for (int rotation : {0, 1}) {
            auto part = ComponentFactory::create(kind, "DS" + std::to_string(++turn));
            if (rotation) part->setParameter("common", 1.0);
            s.addPart(std::move(part), {{kind == std::string("seg7") ? 0 : 70, rotation ? 34 : 0}, rotation});
        }
    ui.doc->reset(s);
    ui.view->fitToView();
    const auto picture = [&](const char* name) {
        const QImage image = ui.view->grab().toImage();
        if (const QString to = qEnvironmentVariable("SIMC_SHOTS"); !to.isEmpty()) image.save(to + '/' + QLatin1String(name) + ".png");
        return image;
    };
    const QImage before = picture("seg7-nomes");
    // Renaming changes pixels inside the bodies and none at their right,
    // where the names used to be. (The warnings go below.)
    ui.doc->edit(QStringLiteral("nomes"), [](Schematic& sch) {
        for (const auto& part : std::vector<int>{0, 1, 2, 3}) sch.parts()[size_t(part)].component->setReference("X" + std::to_string(part));
        return true;
    });
    const QImage after = picture("seg7-nomes-2");
    REQUIRE(before.size() == after.size());
    std::vector<QRect> bodies;
    for (const auto& part : ui.doc->schematic().parts()) {
        const SymbolShape shape = symbolShape(part.component->kindId());
        bodies.push_back(QRectF(ui.view->toScreen(part.placement.toWorld(shape.bodyMin)), ui.view->toScreen(part.placement.toWorld(shape.bodyMax)))
                             .normalized().toAlignedRect());
    }
    std::vector<int> changed(bodies.size(), 0);
    int outside = 0;
    for (int y = 0; y < before.height(); ++y)
        for (int x = 0; x < before.width(); ++x) {
            if (before.pixel(x, y) == after.pixel(x, y)) continue;
            for (size_t i = 0; i < bodies.size(); ++i) {
                if (bodies[i].contains(x, y)) ++changed[i];
                if (bodies[i].translated(bodies[i].width() + 2, 0).contains(x, y)) ++outside;
            }
        }
    CHECK(outside == 0);
    for (int count : changed) CHECK(count > 0);
}

TEST_CASE("Each segment of a 7-segment display shows its letter, lit or not", "[editor][displays]") {
    Ui ui;
    ui.window.resize(1366, 768);
    Schematic s;
    s.addPart(ComponentFactory::create("seg7", "DS1"), {{0, 0}});
    ui.doc->reset(s);
    ui.view->fitToView();
    const int id = ui.doc->schematic().partByReference("DS1")->id;
    const auto grays = [&](double level) { // darkest and lightest at the middle of segment g
        DisplayFrame frame;
        frame.on = true;
        frame.segments.assign(8, level);
        ui.view->setDisplays({{id, frame}});
        const QImage image = ui.view->grab().toImage();
        const QPoint c = ui.view->toScreen({0, 0}).toPoint();
        std::pair<int, int> found{255, 0};
        for (int y = -5; y <= 5; ++y)
            for (int x = -4; x <= 4; ++x) {
                const int gray = qGray(image.pixel(c + QPoint(x, y)));
                found = {std::min(found.first, gray), std::max(found.second, gray)};
            }
        return found;
    };
    const auto off = grays(0.0), lit = grays(1.0);
    CHECK(off.second > off.first + 100); // light letter on the dark segment
    CHECK(lit.second > lit.first + 70);  // dark letter on the lit one
    CHECK(lit.first < 50);
}

TEST_CASE("Joystick example: dragging the stick turns the servos while the chip runs", "[editor][phase8][joystick]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    const auto hex = ui.window.libraries()->paths().basicLibrary / "atmega328p" / "exemplos" / "joystick-servos.hex";
    ui.doc->reset(Examples::joystickServos(hex.string()));
    CHECK(ui.doc->schematic().connectivity().unconnectedPins.empty());
    ui.view->fitToView();
    const auto part = [&](const char* ref) { return ui.doc->schematic().partByReference(ref); };
    const int jsId = part("JS1")->id, xId = part("M1")->id, yId = part("M2")->id;
    const auto stick = [&](const char* key) { return part("JS1")->component->parameter(key).value(); };
    // Point of the joystick symbol (at (28,-13), not turned) on the screen.
    const auto spot = [&](double x, double y) {
        const QPointF o = ui.view->toScreen({28, -13}), step = ui.view->toScreen({29, -12}) - o;
        return QPointF(o.x() + x * step.x(), o.y() + y * step.y()).toPoint();
    };
    using J = JoystickShape;
    ui.window.runAction()->trigger();
    QSignalSpy finished(&ui.window.runner(), &SimulationRunner::finished);
    const auto settle = [&](int id, double degrees) {
        double last = -1;
        for (int i = 0; i < 200; ++i) {
            QTest::qWait(50);
            const auto& texts = ui.view->partReadouts();
            if (const auto it = texts.find(id); it != texts.end()) last = QString(it->second).remove(QChar(0xB0)).toDouble();
            if (std::abs(last - degrees) <= 3.0) return last;
        }
        return last;
    };
    CHECK(settle(xId, 90) == Approx(90).margin(3));
    // Right and up: X = 100 %, Y = 100 %. It stays there when released.
    QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, spot(J::stickX, J::stickY));
    QTest::mouseMove(ui.view, spot(J::stickX + 4, J::stickY - 4));
    CHECK(stick("x") == 100.0);
    CHECK(stick("y") == 100.0);
    QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, spot(J::stickX + 4, J::stickY - 4));
    CHECK(stick("x") == 100.0);
    CHECK(settle(xId, 180) == Approx(180).margin(3));
    CHECK(settle(yId, 180) == Approx(180).margin(3));
    // Left, a little below the middle.
    QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, spot(J::stickX - J::travel / 2, J::stickY + J::travel / 2));
    QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, spot(J::stickX - J::travel / 2, J::stickY + J::travel / 2));
    CHECK(stick("x") == Approx(25).margin(3));
    CHECK(settle(xId, 1.8 * stick("x")) == Approx(1.8 * stick("x")).margin(3));
    CHECK(settle(yId, 1.8 * stick("y")) == Approx(1.8 * stick("y")).margin(3));
    shot(ui.window, "joystick-servos.png");
    // The button takes both servos to 90 degrees while held.
    QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, spot(J::buttonX, J::buttonY));
    CHECK(stick("state") == 1.0);
    CHECK(settle(xId, 90) == Approx(90).margin(3));
    QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, spot(J::buttonX, J::buttonY));
    CHECK(stick("state") == 0.0);
    CHECK(finished.isEmpty()); // all in the same run
    ui.window.stopAction()->trigger();
    QTest::qWait(200);
    CHECK(stick("x") == 50.0); // Parar puts the stick back
    CHECK(ui.view->selection().empty());
    (void)jsId;
}

TEST_CASE("Modules: the values follow the mouse while the chip runs", "[editor][modules]") {
    struct Try { const char* name; Schematic (*make)(const std::string&); const char* program; const char* ref; GridPoint at; };
    const auto basic = [](Ui& ui) { return ui.window.libraries()->paths().basicLibrary; };
    const Try tries[] = {{"distancia", &Examples::distance, "atmega328p/exemplos/distancia.hex", "US1", {30, 14}},
                         {"dht11-lcd", &Examples::climate, "atmega328p/exemplos/dht11-lcd.hex", "DHT1", {30, 14}},
                         {"teclado", &Examples::keypad, "atmega328p/exemplos/teclado-senha.hex", "KP1", {34, -2}},
                         {"esp32-sensores", &Examples::esp32Sensors, "placa-esp32/exemplos/sensores.bin", "US1", {34, -20}}};
    for (const Try& one : tries) {
        DYNAMIC_SECTION(one.name) {
            const std::string name = one.name;
            if (name == "esp32-sensores" && mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
            Ui ui;
            ui.window.resize(1366, 768);
            ui.window.setSpiceMode(false);
            ui.doc->reset(one.make((basic(ui) / one.program).string()));
            CHECK(ui.doc->schematic().connectivity().unconnectedPins.empty());
            ui.view->fitToView();
            const auto value = [&](const char* key) { return ui.doc->schematic().partByReference(one.ref)->component->parameter(key).value(); };
            const auto spot = [&](double x, double y) {
                const QPointF o = ui.view->toScreen(one.at), step = ui.view->toScreen({one.at.x + 1, one.at.y + 1}) - o;
                return QPointF(o.x() + x * step.x(), o.y() + y * step.y()).toPoint();
            };
            const auto light = [&] { return ui.view->litLeds().count(ui.doc->schematic().partByReference("D1")->id) > 0; };
            QString serial;
            const auto wait = [&](const std::function<bool()>& done, int ms) {
                QElapsedTimer t;
                t.start();
                // A busy computer runs the chip slower than real time: what counts
                // here is that it happens, so the limit is far away.
                while (t.elapsed() < 5 * ms && !done()) QTest::qWait(20);
                return done();
            };
            ui.window.runAction()->trigger();
            QTest::qWait(300);
            if (name == "distancia" || name == "esp32-sensores") {
                const auto slider = symbolSliders("hcsr04").front();
                QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, spot(slider.x0, slider.y));
                CHECK(value("distance") == Approx(2).margin(8));
                CHECK(wait(light, 8000));
                QTest::mouseMove(ui.view, spot(0, slider.y));
                CHECK(value("distance") == Approx(206).margin(8));
                CHECK(wait([&] { return !light(); }, 4000));
                QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, spot(0, slider.y));
                QTest::mouseMove(ui.view, spot(4, slider.y));
                CHECK(value("distance") == Approx(206).margin(8)); // let go
            } else if (name == "dht11-lcd") {
                const auto sliders = symbolSliders("dht11");
                QTest::mouseClick(ui.view, Qt::LeftButton, Qt::NoModifier, spot(sliders[0].x1, sliders[0].y));
                CHECK(value("celsius") == 50.0);
                QTest::mouseClick(ui.view, Qt::LeftButton, Qt::NoModifier, spot(sliders[1].x0, sliders[1].y));
                CHECK(value("humidity") == 20.0);
                const auto text = [&] {
                    const auto it = ui.view->displays().find(ui.doc->schematic().partByReference("LCD1")->id);
                    return it == ui.view->displays().end() || it->second.text.size() < 2 ? std::string() : it->second.text[0] + it->second.text[1];
                };
                CHECK(wait([&] { return text().find("50") != std::string::npos && text().find("20 %") != std::string::npos; }, 8000));
                INFO(text());
            } else {
                for (const int key : {0, 1, 2, 4, 14}) { // 1 2 3 4 #
                    const QPoint at = spot(KeypadShape::x + KeypadShape::stepX * (key % 4), KeypadShape::y + KeypadShape::stepY * (key / 4));
                    QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, at);
                    CHECK(value("keys") == double(1 << key));
                    QTest::qWait(150);
                    if (key == 4) shot(ui.window, "modulo-tecla.png");
                    QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, at);
                    CHECK(value("keys") == 0.0);
                    QTest::qWait(150);
                }
                CHECK(wait(light, 3000));
            }
            shot(ui.window, ("modulo-" + name + ".png").c_str());
            ui.window.stopAction()->trigger();
        }
    }
}

TEST_CASE("SPI examples: the LED matrix and the colour screens draw while the chip runs", "[editor][spi]") {
    struct Try { const char* name; Schematic (*make)(const std::string&); const char* program; const char* ref; };
    const Try tries[] = {{"matriz", &Examples::ledMatrix, "atmega328p/exemplos/matriz-texto.hex", "MT1"},
                         {"tft-atmega", &Examples::colourScreen, "atmega328p/exemplos/tft-bola.hex", "TFT1"},
                         {"tft-esp32", &Examples::esp32Screen, "placa-esp32/exemplos/tft-medidor.bin", "TFT1"}};
    for (const Try& one : tries) {
        DYNAMIC_SECTION(one.name) {
            const std::string name = one.name;
            if (name == "tft-esp32" && mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
            Ui ui;
            ui.window.resize(1366, 768);
            ui.window.setSpiceMode(false);
            ui.window.document()->reset(one.make((ui.window.libraries()->paths().basicLibrary / one.program).string()));
            CHECK(ui.window.document()->schematic().connectivity().unconnectedPins.empty());
            ui.view->fitToView();
            const int id = ui.window.document()->schematic().partByReference(one.ref)->id;
            const auto drawn = [&] { // different values on the screen
                std::set<std::uint32_t> values;
                const auto it = ui.view->displays().find(id);
                if (it == ui.view->displays().end()) return size_t(0);
                if (it->second.colours) values.insert(it->second.colours->begin(), it->second.colours->end());
                else values.insert(it->second.dots.begin(), it->second.dots.end());
                return values.size();
            };
            ui.window.runAction()->trigger();
            QElapsedTimer t;
            t.start();
            // Until it is set up: all white, or the noise of its memory.
            const auto good = [&] { return name == "matriz" ? drawn() == 2 && t.elapsed() > 2500 : drawn() > 3 && drawn() < 300 && t.elapsed() > 2000; };
            while (t.elapsed() < 12000 && !good()) QTest::qWait(20);
            CHECK(good());
            shot(ui.window, ("spi-" + name + ".png").c_str());
            ui.window.stopAction()->trigger();
        }
    }
}

TEST_CASE("Joystick: springs back by default, follows the screen when turned or mirrored", "[editor][joystick]") {
    Ui ui;
    ui.window.setSpiceMode(false);
    const int rotation = GENERATE(0, 1, 2, 3);
    const bool mirrored = GENERATE(false, true);
    CAPTURE(rotation, mirrored);
    Schematic s;
    s.addPart(ComponentFactory::create("joystick", "JS1"), {{0, 0}, rotation, mirrored});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {{-20, 0}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{-20, 5}});
    ui.window.document()->reset(s);
    ui.view->fitToView();
    const auto stick = [&](const char* key) { return ui.window.document()->schematic().partByReference("JS1")->component->parameter(key).value(); };
    using J = JoystickShape;
    QTransform t;
    t.rotate(90.0 * rotation);
    if (mirrored) t.scale(-1, 1);
    const QPointF centre = t.map(QPointF(J::stickX, J::stickY));
    const auto spot = [&](double dx, double dy) {
        const QPointF o = ui.view->toScreen({0, 0}), step = ui.view->toScreen({1, 1}) - o;
        return QPointF(o.x() + (centre.x() + dx) * step.x(), o.y() + (centre.y() + dy) * step.y()).toPoint();
    };
    ui.view->setSimulating(true);
    QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, spot(0, 0));
    QTest::mouseMove(ui.view, spot(J::travel, J::travel)); // right and down on the screen
    CHECK(stick("x") >= 98.0);
    CHECK(stick("y") <= 2.0);
    QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, spot(J::travel, J::travel));
    CHECK(stick("x") == 50.0);
    CHECK(stick("y") == 50.0);
    ui.view->setSimulating(false);
}

// The conversation of the two monitor examples: the pot is in the middle.
static void talk(Ui& ui, const char* example, int first, const char* name) {
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    SerialPanel* serial = ui.window.serialMonitor();
    int led = 0;
    ui.window.openExample(example);
    ui.view->fitToView();
    for (const auto& p : ui.window.document()->schematic().parts())
        if (p.component->kindId() == "led") led = p.id;
    CHECK_FALSE(serial->input()->isEnabled());
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(8000, [&] { return serial->text().contains(QStringLiteral("limite:%1\n").arg(first)); }));
    CHECK_FALSE(serial->isVisible()); // it waits to be asked for
    // Two clicks on the chip open it (Ctrl+6 too).
    for (const auto& p : ui.window.document()->schematic().parts())
        if (p.component->reference() == "U1")
            QTest::mouseDClick(ui.view, Qt::LeftButton, Qt::NoModifier, ui.view->toScreen(p.placement.pos).toPoint());
    CHECK(ui.window.serialAction()->isChecked());
    serial->graphButton()->setChecked(true);
    REQUIRE(serial->isVisible());
    REQUIRE(serial->input()->isEnabled());
    CHECK(ui.view->litLeds().count(led));
    // Letters that are shortcuts of the drawing are only text here.
    serial->input()->setFocus();
    QTest::keyClicks(serial->input(), "w4000");
    CHECK(serial->input()->text() == "w4000");
    CHECK(ui.view->tool() == SchematicView::Tool::Select);
    serial->input()->setText("4000");
    QTest::keyClick(serial->input(), Qt::Key_Return);
    CHECK(serial->input()->text().isEmpty());
    const bool avr = first == 500;
    CHECK(showsWithin(4000, [&] { return serial->text().contains(avr ? "limite:1023\n" : "limite:4000\n"); }));
    CHECK(showsWithin(2000, [&] { return !ui.view->litLeds().count(led); }));
    QTest::keyClick(serial->input(), Qt::Key_Up);
    CHECK(serial->input()->text() == "4000");
    serial->input()->setText("200");
    QTest::keyClick(serial->input(), Qt::Key_Return);
    CHECK(showsWithin(4000, [&] { return serial->text().contains("limite:200\n") && ui.view->litLeds().count(led); }));
    QTest::qWait(1200);
    REQUIRE(serial->graph()->traces().size() == 2);
    CHECK(serial->graph()->traces()[1].name == "limite");
    CHECK(serial->graph()->traces()[1].y.last() == 200);
    shot(ui.window, name);
    stopRun(ui);
    CHECK(serial->text().contains("limite:200")); // still there to read
    CHECK_FALSE(serial->input()->isEnabled());
    serial->clearButton()->click();
    CHECK(serial->text().isEmpty());
}

// The LED of the circuit in front, and a run of `ms`.
static bool lit(Ui& ui) {
    for (const auto& p : ui.window.document()->schematic().parts())
        if (p.component->kindId() == "led" && ui.view->litLeds().count(p.id)) return true;
    return false;
}

static int partNamed(Ui& ui, const char* reference) {
    for (const auto& p : ui.window.document()->schematic().parts())
        if (p.component->reference() == reference) return p.id;
    return 0;
}

static void stopAndWait(Ui& ui) {
    ui.window.stopAction()->trigger();
    REQUIRE(showsWithin(5000, [&] { return !ui.window.runner().isRunning(); }));
}

TEST_CASE("EEPROM: kept between runs, saved in the file and erased by the user", "[editor][memory]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    ui.window.openExample("eeprom");
    ui.view->fitToView();
    EditorDocument* doc = ui.window.document();
    const int chip = partNamed(ui, "U1"), button = partNamed(ui, "S1");
    const auto click = [&] {
        ui.view->operateInput(button, 0);
        QTest::qWait(150);
        ui.view->operateInput(button, 0);
        QTest::qWait(150);
    };
    ui.window.runAction()->trigger();
    QTest::qWait(400);
    CHECK_FALSE(lit(ui));
    stopAndWait(ui);
    CHECK_FALSE(doc->memory(chip));
    ui.window.runAction()->trigger();
    QTest::qWait(400);
    click();
    CHECK(showsWithin(3000, [&] { return lit(ui); }));
    stopAndWait(ui);
    REQUIRE(doc->memory(chip));
    CHECK_FALSE(doc->isModified()); // an example was only run
    ui.window.runAction()->trigger();
    CHECK(showsWithin(5000, [&] { return lit(ui); }));
    stopAndWait(ui);

    // Undoing the drawing does not touch it. A copy is a new chip.
    const ChipMemory kept = *doc->memory(chip);
    Schematic copy;
    SchematicFile::Memories none, some;
    REQUIRE(SchematicFile::fromJson(SchematicFile::toJson(doc->schematic()), copy, nullptr, nullptr, &none));
    CHECK(none.empty());
    QTemporaryDir folder;
    const QString file = folder.filePath("lembra.simc");
    REQUIRE(SchematicFile::save(doc->schematic(), file, nullptr, nullptr, &doc->memories()));
    REQUIRE(ui.window.openFile(file));
    doc = ui.window.document();
    const int again = partNamed(ui, "U1");
    REQUIRE(doc->memory(again));
    CHECK(*doc->memory(again) == kept);
    CHECK_FALSE(doc->isModified());
    ui.window.runAction()->trigger();
    CHECK(showsWithin(5000, [&] { return lit(ui); }));

    // Erased by the user: the next run finds a new chip.
    ui.view->setSelection({{ItemType::Part, again}});
    stopAndWait(ui);
    QTest::qWait(100);
    auto* erase = ui.window.findChild<QPushButton*>("eraseMemory");
    REQUIRE(erase);
    REQUIRE(erase->isVisible());
    shot(ui.window, "memoria-eeprom.png");
    erase->click();
    CHECK_FALSE(doc->memory(again));
    CHECK(doc->isModified()); // the file still has the old data
    CHECK(showsWithin(2000, [&] { return !ui.window.findChild<QPushButton*>("eraseMemory"); }));
    ui.window.runAction()->trigger();
    QTest::qWait(500);
    CHECK_FALSE(lit(ui));
    stopAndWait(ui);

    // The memory of a chip that ran is part of the project: closing asks.
    doc->markSaved();
    ui.window.runAction()->trigger();
    QTest::qWait(300);
    for (int i = 0; i < 2; ++i) {
        ui.view->operateInput(partNamed(ui, "S1"), 0);
        QTest::qWait(150);
    }
    QString asked;
    QTimer answer;
    QObject::connect(&answer, &QTimer::timeout, [&] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            asked = box->text();
            box->button(QMessageBox::Save)->click();
        }
    });
    answer.start(50);
    ui.window.close();
    CHECK(asked.contains("lembra"));
    Schematic last;
    REQUIRE(SchematicFile::load(last, file, nullptr, nullptr, &some));
    REQUIRE(some.size() == 1);
    CHECK(some.begin()->second.blocks.at(0)[0] == 1);
}

TEST_CASE("Parar right after Rodar is not lost", "[editor][memory]") {
    Ui ui;
    ui.window.setSpiceMode(false);
    ui.window.openExample("eeprom");
    for (int ms = 0; ms < 12; ++ms) {
        INFO(ms);
        ui.window.runAction()->trigger();
        QTest::qWait(ms);
        stopAndWait(ui);
    }
}

TEST_CASE("A program compiled again starts by itself in the run", "[editor][memory]") {
    Ui ui;
    ui.window.setSpiceMode(false);
    const auto examples = QString::fromStdString((ui.window.libraries()->paths().basicLibrary / "atmega328p" / "exemplos").string());
    QTemporaryDir folder;
    const QString program = folder.filePath("meu.hex");
    REQUIRE(QFile::copy(examples + "/botao-led.hex", program));
    ui.window.document()->reset(Examples::button(program.toStdString()));
    ui.window.runAction()->trigger();
    QTest::qWait(1200);
    REQUIRE(ui.window.runner().isRunning());
    CHECK_FALSE(lit(ui)); // the button is not pressed
    QSignalSpy finished(&ui.window.runner(), &SimulationRunner::finished);

    // As a compiler does: the file goes away, and comes back in pieces.
    QFile::remove(program);
    QTest::qWait(900);
    CHECK(finished.isEmpty());
    QFile from(examples + "/pisca-led.hex"), to(program);
    REQUIRE(from.open(QIODevice::ReadOnly));
    REQUIRE(to.open(QIODevice::WriteOnly));
    const QByteArray text = from.readAll();
    to.write(text.left(100));
    to.flush();
    QTest::qWait(100);
    to.write(text.mid(100));
    to.close();
    CHECK(showsWithin(6000, [&] { return lit(ui); }));
    CHECK(finished.count() == 1);
    CHECK(ui.window.findChild<QLabel*>("statusText")->text().contains("compilado de novo"));
    shot(ui.window, "programa-recompilado.png");

    // Stopped: nothing runs by itself.
    stopAndWait(ui);
    QFile::remove(program);
    REQUIRE(QFile::copy(examples + "/botao-led.hex", program));
    QTest::qWait(1500);
    CHECK_FALSE(ui.window.runner().isRunning());
}

TEST_CASE("ESP32: Preferences lasts between runs", "[editor][esp32][memory]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    ui.window.openExample("esp32-memory");
    ui.view->fitToView();
    ui.window.serialAction()->setChecked(true);
    for (int i = 1; i <= 3; ++i) {
        ui.window.runAction()->trigger();
        CHECK(showsWithin(10000, [&] { return ui.window.serialMonitor()->text().contains(QStringLiteral("ligou: %1\n").arg(i)); }));
        if (i == 3) {
            CHECK(showsWithin(3000, [&] { return lit(ui); }));
            shot(ui.window, "memoria-esp32.png");
        }
        stopAndWait(ui);
    }
    // Closed while the program runs: what it wrote is still asked about.
    CHECK(ui.window.document()->memory(partNamed(ui, "U1")));
}

TEST_CASE("Serial monitor: read, type and plot while the ATmega328P runs", "[editor][serial]") {
    Ui ui;
    talk(ui, "serial", 500, "monitor-serial.png");
}

TEST_CASE("Serial monitor: read, type and plot while the ESP32 runs", "[editor][esp32][serial]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
    Ui ui;
    talk(ui, "esp32-serial", 1500, "monitor-serial-esp32.png");
}

TEST_CASE("Two chips on TX and RX: the potentiometer of one dims the LED of the other", "[editor][serial]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    ui.window.openExample("serial-chips");
    ui.view->fitToView();
    SerialPanel* serial = ui.window.serialMonitor();
    const int answered = partNamed(ui, "D1"), dimmed = partNamed(ui, "D2");
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(8000, [&] { return ui.view->litLeds().count(answered) && ui.view->litLeds().count(dimmed); }));
    ui.window.serialAction()->setChecked(true);
    CHECK(serial->text().contains("pot:51"));
    serial->showChip("U2");
    CHECK(showsWithin(2000, [&] { return serial->text().contains("brilho:50%\n") || serial->text().contains("brilho:49%\n"); }));
    QTest::qWait(300);
    shot(ui.window, "conversa-serial.png");
    stopAndWait(ui);
    // Without the wire that brings the answer, D1 stays off.
    const Schematic& s = ui.window.document()->schematic();
    std::set<ItemRef> wire;
    for (const auto& w : s.wires())
        if (w.points.front() == GridPoint{9, -11}) wire.insert({ItemType::Wire, w.id});
    REQUIRE(wire.size() == 1);
    ui.view->setSelection(wire);
    ui.view->deleteSelection();
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(8000, [&] { return ui.view->litLeds().count(dimmed) > 0; }));
    CHECK_FALSE(showsWithin(800, [&] { return ui.view->litLeds().count(answered) > 0; }));
    stopAndWait(ui);
}

TEST_CASE("I2C examples: a chip calls another, a clock with a barometer, and a bubble level", "[editor][i2c]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    const auto lights = [&](const char* led) { return ui.view->litLeds().count(partNamed(ui, led)) > 0; };
    ui.window.openExample("i2c-chips");
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(8000, [&] { return lights("D2"); }));
    CHECK_FALSE(lights("D1"));
    ui.view->operateInput(partNamed(ui, "S1"), 0);
    CHECK(showsWithin(3000, [&] { return lights("D1"); }));
    shot(ui.window, "i2c-dois-chips.png");
    ui.view->operateInput(partNamed(ui, "S1"), 0);
    CHECK(showsWithin(3000, [&] { return !lights("D1"); }));
    ui.view->operateInput(partNamed(ui, "RV1"), -100.0);
    CHECK(showsWithin(3000, [&] { return !lights("D2"); }));
    stopAndWait(ui);

    const auto wall = BusModule::wallClock;
    BusModule::wallClock = [] { return 1861919998LL; }; // 2028-12-31 23:59:58
    ui.window.openExample("weather");
    ui.view->fitToView();
    const auto line = [&](size_t i) {
        const auto it = ui.view->displays().find(partNamed(ui, "LCD1"));
        return it == ui.view->displays().end() || it->second.text.size() < 2 ? std::string() : it->second.text[i];
    };
    ui.window.runAction()->trigger();
    CHECK(showsWithin(9000, [&] { return line(0).rfind("00:00:0", 0) == 0 && line(0).find("01/01") != std::string::npos; }));
    CHECK(showsWithin(2000, [&] { return line(1).find("25.0") == 0 && line(1).find("1013hPa") != std::string::npos; }));
    ui.view->setInputValue(partNamed(ui, "BMP1"), "ambient", -7.0);
    ui.view->setInputValue(partNamed(ui, "BMP1"), "pressure", 890.0);
    CHECK(showsWithin(3000, [&] { return line(1).find("-7.0") == 0 && line(1).find("890hPa") != std::string::npos; }));
    shot(ui.window, "i2c-estacao.png");
    stopAndWait(ui);
    BusModule::wallClock = wall;

    ui.window.openExample("level");
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    SerialPanel* serial = ui.window.serialMonitor();
    REQUIRE(showsWithin(8000, [&] { return serial->text().contains("x:0,y:0\n"); }));
    ui.view->setInputValue(partNamed(ui, "MPU1"), "roll", 30.0);
    ui.view->setInputValue(partNamed(ui, "MPU1"), "pitch", -20.0);
    CHECK(showsWithin(4000, [&] { return serial->text().contains("x:30,y:-20\n"); }));
    QTest::qWait(300);
    shot(ui.window, "i2c-nivel.png");
    stopAndWait(ui);
}

TEST_CASE("SPI examples: two chips, and a file written to the SD card", "[editor][spi]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    const auto lights = [&](const char* led) { return ui.view->litLeds().count(partNamed(ui, led)) > 0; };
    ui.window.openExample("spi-chips");
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(8000, [&] { return lights("D2"); }));
    CHECK_FALSE(lights("D1"));
    ui.view->operateInput(partNamed(ui, "S1"), 0);
    CHECK(showsWithin(3000, [&] { return lights("D1"); }));
    shot(ui.window, "spi-dois-chips.png");
    ui.view->operateInput(partNamed(ui, "RV1"), -100.0);
    CHECK(showsWithin(3000, [&] { return !lights("D2"); }));
    stopAndWait(ui);

    ui.window.openExample("logger");
    ui.view->fitToView();
    const int card = partNamed(ui, "SD1");
    ui.window.show();
    ui.view->setSelection({{ItemType::Part, card}});
    CHECK(showsWithin(2000, [&] { return ui.window.findChild<CardFilesBox*>() != nullptr; }));
    CHECK_FALSE(ui.window.findChild<QPushButton*>("cardView")->isEnabled());
    shot(ui.window, "sd-vazio.png");
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(8000, [&] { return lights("D1"); }));
    QTest::qWait(1500);
    stopAndWait(ui);
    REQUIRE(showsWithin(3000, [&] { return ui.window.document()->memory(card) != nullptr; }));
    ui.view->setSelection({});
    ui.view->setSelection({{ItemType::Part, card}});
    const auto files = [&] { return ui.window.findChild<QTreeWidget*>("cardFiles"); };
    REQUIRE(showsWithin(2000, [&] { return files() && files()->topLevelItemCount() == 1; }));
    CHECK(files()->topLevelItem(0)->text(0) == "DADOS.CSV");
    shot(ui.window, "sd-arquivos.png");
    // To the computer, and another file back.
    QTemporaryDir folder;
    QString error;
    auto* box = ui.window.findChild<CardFilesBox*>();
    const QString path = folder.filePath("dados.csv");
    REQUIRE(box->save("DADOS.CSV", path, &error));
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    CHECK(f.readAll().startsWith("segundos;volts\n0,0;2,5"));
    f.close();
    QFile other(folder.filePath("Configuração do robô.txt"));
    REQUIRE(other.open(QIODevice::WriteOnly));
    other.write("oi");
    other.close();
    REQUIRE(box->put(other.fileName(), &error));
    REQUIRE(showsWithin(2000, [&] { return files() && files()->topLevelItemCount() == 2; }));
    CHECK(files()->topLevelItem(1)->text(0) == "CONFIGUR.TXT");
    ui.window.findChild<CardFilesBox*>()->view("DADOS.CSV");
    auto* text = ui.window.findChild<QDialog*>("cardText");
    REQUIRE(text);
    CHECK(text->findChild<QPlainTextEdit*>()->toPlainText().startsWith("segundos;volts"));
    text->close();
    ui.window.findChild<CardFilesBox*>()->remove("DADOS.CSV");
    REQUIRE(showsWithin(2000, [&] { return files() && files()->topLevelItemCount() == 1; }));
    // With the project, and gone when the card is formatted.
    const auto kept = *ui.window.document()->memory(card);
    CHECK(CardDisk(kept).files().at(0).path == "CONFIGUR.TXT");
    ui.window.findChild<QPushButton*>("cardFormat")->click();
    CHECK_FALSE(ui.window.document()->memory(card));
}

TEST_CASE("ESP32 examples on the wires: two boards by serial, and a sensor with a card", "[editor][esp32][qemu]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    const auto lights = [&](const char* led) { return ui.view->litLeds().count(partNamed(ui, led)) > 0; };
    ui.window.openExample("esp32-chips");
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(15000, [&] { return ui.window.serialMonitor()->text().contains("chegou botao:0"); }));
    CHECK_FALSE(lights("D1"));
    CHECK_FALSE(lights("D2"));
    ui.view->operateInput(partNamed(ui, "S1"), 0);
    CHECK(showsWithin(8000, [&] { return lights("D2"); }));
    CHECK_FALSE(lights("D1"));
    shot(ui.window, "esp32-dois-chips.png");
    ui.view->operateInput(partNamed(ui, "S1"), 0);
    CHECK(showsWithin(8000, [&] { return !lights("D2"); }));
    ui.view->operateInput(partNamed(ui, "S2"), 0);
    CHECK(showsWithin(8000, [&] { return lights("D1"); }));
    stopAndWait(ui);

    ui.window.openExample("esp32-logger");
    ui.view->fitToView();
    ui.view->setInputValue(partNamed(ui, "BMP1"), "ambient", 31.0);
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(20000, [&] { return ui.window.serialMonitor()->text().count("temperatura:31.0") >= 2; }));
    CHECK(ui.window.serialMonitor()->text().contains("Cartão pronto"));
    shot(ui.window, "esp32-registrador.png");
    QTest::qWait(500);
    stopAndWait(ui);
    const int card = partNamed(ui, "SD1");
    REQUIRE(showsWithin(3000, [&] { return ui.window.document()->memory(card) != nullptr; }));
    const CardDisk disk(*ui.window.document()->memory(card));
    REQUIRE(disk.files().size() == 1);
    const auto data = disk.content("DADOS.CSV");
    REQUIRE(data);
    CHECK(std::string(data->begin(), data->end()).find(";31.0") != std::string::npos);
}

TEST_CASE("I2C memory: kept with the project and erased in the properties", "[editor][i2c][memory]") {
    Ui ui;
    ui.window.resize(1366, 768);
    Schematic s;
    const int id = s.addPart(ComponentFactory::create("eeprom24c32", "EE1"), {{0, 0}});
    ui.doc->reset(std::move(s));
    ui.window.show();
    ui.view->setSelection({{ItemType::Part, id}});
    QTest::qWait(100);
    CHECK_FALSE(ui.window.findChild<QPushButton*>("eraseMemory"));
    ui.doc->setMemory(id, {"24c32", {{0, std::vector<std::uint8_t>(4096, 7)}}});
    CHECK(showsWithin(2000, [&] { return ui.window.findChild<QPushButton*>("eraseMemory") != nullptr; }));
    ui.window.findChild<QPushButton*>("eraseMemory")->click();
    CHECK_FALSE(ui.doc->memory(id));
}

TEST_CASE("Serial monitor: two chips, long text and a circuit that closes", "[editor][serial]") {
    SerialPanel p;
    p.resize(900, 260);
    p.show();
    p.begin({"U1", "U2"}, true);
    p.receive("U1", 0.1, "um\r\n");
    p.receive("U2", 0.1, "\x1b[0;32mdois");
    p.receive("U9", 0.1, "ninguem");
    CHECK(p.text() == "um\n");
    p.showChip("U2");
    CHECK(p.text() == "dois");
    QSignalSpy typed(&p, &SerialPanel::typed);
    p.input()->setText("oi");
    p.lineEnding()->setCurrentIndex(2);
    QTest::keyClick(p.input(), Qt::Key_Return);
    REQUIRE(typed.count() == 1);
    CHECK(typed[0][0].toString() == "U2");
    CHECK(typed[0][1].toByteArray() == "oi\r\n");
    // A program without a pause: the panel keeps up and keeps the end.
    QElapsedTimer t;
    t.start();
    std::string block;
    for (int i = 0; i < 100; ++i) block += "1023\n";
    for (int i = 0; i < 1500; ++i) p.receive("U2", 0.2 + i * 0.04, block);
    p.receive("U2", 61.0, "7\nfim");
    CHECK(p.text().endsWith("7\nfim"));
    p.graphButton()->setChecked(true);
    CHECK(p.graph()->traces().size() == 1);
    CHECK(t.elapsed() < 6000);
    // Without line ends too.
    for (int i = 0; i < 1500; ++i) p.receive("U1", 0.2 + i * 0.04, std::string(400, '.'));
    CHECK(t.elapsed() < 12000);
    p.reset();
    CHECK_FALSE(p.hasText());
    CHECK(p.text().isEmpty());
    p.graphButton()->setChecked(false);
}

TEST_CASE("ESP32 examples: the LED blinks and the potentiometer dims it while running", "[editor][esp32]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    const auto library = ui.window.libraries()->paths().basicLibrary;
    auto idOf = [&](const char* kind) {
        for (const auto& p : ui.doc->schematic().parts())
            if (p.component->kindId() == kind) return p.id;
        return 0;
    };
    ui.doc->reset(Examples::esp32((library / "esp32-wroom-32" / "exemplos" / "pisca-led.bin").string()));
    CHECK(ui.doc->schematic().connectivity().unconnectedPins.empty());
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    bool everOn = false;
    const int changes = countBlinks(ui, idOf("led"), 2500, &everOn);
    CHECK(everOn);
    CHECK(changes >= 3); // twice a second each way, less the start of the chip
    for (int i = 0; i < 100 && !ui.view->litLeds().count(idOf("led")); ++i) QTest::qWait(10); // caught lit
    shot(ui.window, "esp32-pisca-led.png");
    ui.window.stopAction()->trigger();
    QTest::qWait(200);

    ui.doc->reset(Examples::esp32Pot((library / "placa-esp32" / "exemplos" / "pot-pwm.bin").string()));
    CHECK(ui.doc->schematic().connectivity().unconnectedPins.empty());
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    QTest::qWait(1500);
    shot(ui.window, "esp32-placa-potenciometro.png");
    CHECK(ui.window.stopAction()->isEnabled()); // still running
    ui.window.stopAction()->trigger();
    QTest::qWait(200);
}

TEST_CASE("ESP32 board without 5 V: the drawing says which pin needs power", "[editor][esp32]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    Schematic s;
    auto board = std::make_unique<BoxPart>("U1", esp32BoardDefinition());
    board->setProgram(std::string(SIMC_SOURCE_DIR) + "/tests/data/esp-idf-blink/blink.bin");
    const auto& pins = board->definition().pins;
    const auto at = [&](const char* name) {
        const auto it = std::find_if(pins.begin(), pins.end(), [&](const BoxPinDef& p) { return p.name == name; });
        return int(it - pins.begin());
    };
    const int out = at("17"), supply = at("5V"), ground = at("GND");
    const int id = s.addPart(std::move(board), {{0, 0}});
    const auto spots = s.pinPositions(*s.part(id));
    const GridPoint o = spots[size_t(out)], g = spots[size_t(ground)], v = spots[size_t(supply)];
    auto r = ComponentFactory::create("resistor", "R1");
    r->setParameter("value", 220.0);
    s.addPart(std::move(r), {{o.x + 5, o.y}});
    const int led = s.addPart(ComponentFactory::create("led", "LED1"), {{o.x + 13, o.y}});
    s.addWire({o, {o.x + 2, o.y}});
    s.addWire({{o.x + 8, o.y}, {o.x + 10, o.y}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{o.x + 18, o.y + 4}});
    s.addWire({{o.x + 16, o.y}, {o.x + 18, o.y}, {o.x + 18, o.y + 4}});
    const int side = g.x < 0 ? -4 : 4;
    s.addPart(ComponentFactory::create("ground", "GND"), {{g.x + side, g.y + 4}});
    s.addWire({g, {g.x + side, g.y}, {g.x + side, g.y + 4}});
    ui.doc->reset(s);
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    for (int i = 0; i < 100 && !ui.view->noticeIsProblem(); ++i) QTest::qWait(50);
    CHECK(ui.view->noticeIsProblem());
    CHECK(ui.view->litLeds().empty());
    shot(ui.window, "esp32-sem-alimentacao.png");
    ui.window.stopAction()->trigger();
    QTest::qWait(200);

    s.addPart(ComponentFactory::create("vterm", "VT1"), {{v.x - 6, v.y - 3}});
    s.addWire({v, {v.x - 6, v.y}, {v.x - 6, v.y - 3}});
    ui.doc->reset(s);
    CHECK(ui.doc->schematic().connectivity().unconnectedPins.empty());
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    bool everOn = false;
    CHECK(countBlinks(ui, led, 3500, &everOn) >= 2);
    CHECK(everOn);
    CHECK_FALSE(ui.view->noticeIsProblem());
    for (int i = 0; i < 150 && !ui.view->litLeds().count(led); ++i) QTest::qWait(10);
    shot(ui.window, "esp32-idf-gpio17.png");
    ui.window.stopAction()->trigger();
    QTest::qWait(200);
}

TEST_CASE("ESP32-C3 and ESP32-S3 examples: the LED of the board shows its colour", "[editor][esp32]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    const auto library = ui.window.libraries()->paths().basicLibrary;
    auto board = [&] {
        for (const auto& p : ui.doc->schematic().parts())
            if (p.component->boxDefinition()) return p.id;
        return 0;
    };
    auto start = [&](Schematic s) {
        ui.doc->reset(std::move(s));
        CHECK(ui.doc->schematic().connectivity().unconnectedPins.empty());
        ui.view->fitToView();
        ui.window.runAction()->trigger();
    };
    auto stop = [&] {
        ui.window.stopAction()->trigger();
        QTest::qWait(200);
    };
    auto colour = [&] {
        const auto& all = ui.view->ledColours();
        const auto it = all.find(board());
        return it == all.end() ? QColor() : it->second;
    };
    start(Examples::esp32c3Mini((library / "placa-esp32-c3-mini" / "exemplos" / "pisca-led.bin").string()));
    CHECK(countBlinks(ui, board(), 2500) >= 3);
    for (int i = 0; i < 100 && !ui.view->litLeds().count(board()); ++i) QTest::qWait(10);
    shot(ui.window, "esp32-c3-mini.png");
    stop();

    start(Examples::esp32c3Button((library / "placa-esp32-c3" / "exemplos" / "botao-rgb.bin").string()));
    for (int i = 0; i < 300 && !colour().isValid(); ++i) QTest::qWait(10);
    CHECK(colour() == QColor(60, 0, 0));
    shot(ui.window, "esp32-c3-rgb.png");
    stop();

    start(Examples::esp32s3Pot((library / "placa-esp32-s3" / "exemplos" / "pot-rgb.bin").string()));
    for (int i = 0; i < 300 && !colour().isValid(); ++i) QTest::qWait(10);
    CHECK(colour().green() > 100); // the potentiometer starts half way: green to blue
    CHECK(colour().red() == 0);
    shot(ui.window, "esp32-s3-rgb.png");
    stop();
}

TEST_CASE("STM32 examples: the board blinks, the potentiometer dims and the OLED draws", "[editor][stm32]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.show();
    ui.window.setSpiceMode(false);
    const auto program = [&](const char* file) {
        return (ui.window.libraries()->paths().basicLibrary / "placa-blue-pill" / "exemplos" / file).string();
    };
    const auto start = [&](Schematic s) {
        ui.doc->reset(std::move(s));
        CHECK(ui.doc->schematic().connectivity().unconnectedPins.empty());
        ui.view->fitToView();
        ui.window.runAction()->trigger();
    };
    const auto stop = [&] {
        CHECK_FALSE(ui.view->noticeIsProblem());
        ui.window.stopAction()->trigger();
        QTest::qWait(200);
    };
    start(Examples::bluePill(program("pisca-led.bin")));
    const int board = ui.doc->schematic().partByReference("U1")->id;
    CHECK(countBlinks(ui, board, 2500) >= 3);
    for (int i = 0; i < 100 && !ui.view->litLeds().count(board); ++i) QTest::qWait(10);
    shot(ui.window, "stm32-pisca-led.png");
    stop();

    start(Examples::bluePillPot(program("pot-led.bin")));
    const int led = ui.doc->schematic().partByReference("D1")->id;
    CHECK(showsWithin(3000, [&] { return ui.view->litLeds().count(led) > 0; }));
    shot(ui.window, "stm32-potenciometro.png");
    stop();

    start(Examples::bluePillOled(program("oled-i2c.bin")));
    QTest::qWait(1500);
    shot(ui.window, "stm32-oled.png");
    stop();
}

TEST_CASE("Criar componente: the ESP32 boards are tested with their own programs", "[editor][esp32]") {
    if (mcu::QemuBackend::installFolder().empty()) SKIP("simulador do ESP32 não compilado: rode make esp32");
    Ui ui;
    ComponentCreator dlg(ui.window.libraries(), &ui.doc->schematic(), &ui.window);
    dlg.nameEdit()->setText(QStringLiteral("Minha placa ESP32"));
    for (const char* id : {"placa-esp32-c3-mini", "placa-esp32-s3"}) {
        const BoxDefinition board = boardDefinition(id);
        dlg.setDefinition(board);
        CHECK(dlg.definition().boardLedKind == board.boardLedKind);
        CHECK(dlg.definition().boardLed == board.boardLed);
        const auto test = dlg.runTest();
        INFO(id << ": " << test.message.toStdString());
        CHECK(test.ok);
    }
    dlg.setDefinition(esp32BoardDefinition());
    CHECK(dlg.definition().chip == "esp32");
    CHECK(dlg.definition().boardLedKind == BoxDefinition::LedKind::ToGnd);
    for (const auto& c : dlg.checks()) CHECK((c.ok || c.code == BoxCheck::FootprintMissing));
    const auto test = dlg.runTest();
    INFO(test.message.toStdString());
    CHECK(test.ok);
    dlg.resize(1366, 740);
    dlg.show();
    QTest::qWait(100);
    shot(dlg, "esp32-criar-componente.png");
}

TEST_CASE("start screen: comes first, creates a project in its folder and lists it", "[editor][start]") {
    QTemporaryDir folder;
    Project::setDefaultFolder(folder.path());
    MainWindow w;
    w.resize(1366, 768);
    w.showStartPage();
    w.show();
    REQUIRE(QTest::qWaitForWindowExposed(&w));
    StartPage* start = w.startPage();
    REQUIRE(w.onStartPage());
    CHECK(start->isVisible());
    CHECK_FALSE(w.schematicView()->isVisible());
    CHECK_FALSE(w.runAction()->isEnabled()); // F5 has nothing to run here
    CHECK(start->exampleCards()->cards().size() == exampleCatalog({}).size());
    for (auto* card : start->exampleCards()->cards()) CHECK(card->hasPicture());

    // "Novo projeto": the name, starting from the second choice (circuit RC).
    bool seen = false;
    QTimer::singleShot(0, [&] {
        auto* dialog = qobject_cast<NewProjectDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog);
        auto* name = dialog->findChild<QLineEdit*>("projectName");
        auto* create = dialog->findChild<QPushButton*>("primaryButton");
        CHECK(name->text() == "Projeto 1");
        name->setText("a/b");
        CHECK_FALSE(create->isEnabled());
        name->setText(QString::fromUtf8("Fonte ajustável"));
        CHECK(create->isEnabled());
        dialog->findChild<QListWidget*>("projectStart")->setCurrentRow(1);
        seen = true;
        QTest::mouseClick(create, Qt::LeftButton);
    });
    QTest::mouseClick(start->findChild<QPushButton*>("startNew"), Qt::LeftButton);
    REQUIRE(seen);
    const QString path = folder.filePath(QString::fromUtf8("Fonte ajustável/Fonte ajustável.simc"));
    CHECK(QFile::exists(path));
    CHECK_FALSE(w.onStartPage());
    CHECK(w.schematicView()->isVisible());
    CHECK(w.runAction()->isEnabled());
    CHECK(w.document()->filePath() == path);
    CHECK_FALSE(w.document()->isModified());
    CHECK(w.document()->schematic().parts().size() == 4);

    // Back to the start screen: the project is the first recent one.
    w.circuitTabs()->setCurrentIndex(0);
    REQUIRE(w.onStartPage());
    REQUIRE_FALSE(start->recentCards()->cards().isEmpty());
    ProjectCard* card = start->recentCards()->cards().front();
    CHECK(card->text() == QString::fromUtf8("Fonte ajustável"));
    CHECK(card->hasPicture());
    QTest::mouseClick(card, Qt::LeftButton, {}, QPoint(20, 40));
    CHECK_FALSE(w.onStartPage());
    CHECK(w.document()->filePath() == path);
}

TEST_CASE("a new project never overwrites what is already there", "[editor][start]") {
    QTemporaryDir folder;
    QDir(folder.path()).mkdir("Projeto 1");
    CHECK(Project::suggestedName(folder.path()) == "Projeto 2");
    QString path, error;
    CHECK_FALSE(Project::create(folder.path(), "Projeto 1", Schematic(), &path, &error));
    CHECK_FALSE(error.isEmpty());
    CHECK(QDir(folder.filePath("Projeto 1")).isEmpty());
    CHECK_FALSE(Project::problem(folder.path(), "").isEmpty());
    CHECK_FALSE(Project::problem(folder.path(), ".oculto").isEmpty());
    CHECK_FALSE(Project::problem("relativa", "x").isEmpty());
    REQUIRE(Project::create(folder.path(), "Projeto 2", Schematic(), &path, &error));
    CHECK(QFile::exists(path));
}

TEST_CASE("recent projects: moved files are shown as missing; the x only takes them off the list", "[editor][start]") {
    QTemporaryDir folder;
    for (const auto& e : RecentProjects::list()) RecentProjects::remove(e.path);
    QString kept, moved, error;
    REQUIRE(Project::create(folder.path(), "fica", Schematic(), &kept, &error));
    REQUIRE(Project::create(folder.path(), "some", Schematic(), &moved, &error));
    RecentProjects::add(kept);
    RecentProjects::add(moved);
    RecentProjects::add(kept); // opened again: goes first, without repeating
    REQUIRE(RecentProjects::list().size() == 2);
    CHECK(RecentProjects::list().front().path == kept);
    QFile::remove(moved);

    StartPage page(exampleCatalog({}));
    page.resize(1100, 700);
    page.show();
    REQUIRE(QTest::qWaitForWindowExposed(&page));
    REQUIRE(page.recentCards()->cards().size() == 2);
    CHECK_FALSE(page.recentCards()->cards()[1]->hasPicture());
    ProjectCard* first = page.recentCards()->cards()[0];
    QSignalSpy chosen(&page, &StartPage::projectChosen);
    QTest::mouseClick(first, Qt::LeftButton, {}, first->removeArea().center());
    CHECK(chosen.isEmpty());
    CHECK(page.recentCards()->cards().size() == 1);
    CHECK(QFile::exists(kept));
}

TEST_CASE("leaving for the start screen while simulating drops the run", "[editor][start]") {
    Ui ui;
    ui.window.setSpiceMode(true);
    ui.window.openExample("rc");
    CHECK(ui.doc->schematic().parts().size() == 4);
    QSignalSpy done(&ui.window.runner(), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    ui.window.showStartPage();
    REQUIRE((done.count() > 0 || runDone(done)));
    for (int i = 0; i < 5; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK_FALSE(ui.window.lastResult());
    CHECK_FALSE(ui.window.resultsWindow()->isVisible());
    // A microcontroller example leaves SPICE mode, to be seen live.
    ui.window.openExample("blink");
    CHECK_FALSE(ui.window.spiceMode());
    ui.window.setSpiceMode(true);
    // The next circuit runs normally.
    ui.window.openExample("rc");
    CHECK(ui.window.runAction()->isEnabled());
    done.clear();
    ui.window.runAction()->trigger();
    REQUIRE(runDone(done));
    CHECK(ui.window.lastResult());
    ui.window.setSpiceMode(false);
}

TEST_CASE("A chip in SPICE mode says that the drawing stands still; its examples open live", "[editor][phase8]") {
    Ui ui;
    ui.window.setSpiceMode(true);
    const auto library = ui.window.libraries()->paths().basicLibrary;
    ui.doc->reset(Examples::blink((library / "atmega328p" / "exemplos" / "pisca-led.hex").string()));
    QSignalSpy done(&ui.window.runner(), &SimulationRunner::finished);
    ui.window.runAction()->trigger();
    REQUIRE(runDone(done));
    QCoreApplication::processEvents();
    CHECK(ui.view->notice().contains(QStringLiteral("Modo interativo")));
    shot(ui.window, "aviso-modo-spice.png");
    // An edit makes the old result, and its notice, go away.
    ui.doc->edit("editar", [](Schematic& s) { s.addLabel({40, 40}, "X"); return true; });
    CHECK(ui.view->notice().isEmpty());

    ui.doc->reset(Schematic());
    QAction* example = nullptr;
    for (auto* a : ui.window.findChildren<QAction*>())
        if (a->text() == QStringLiteral("ESP32 piscando um LED")) example = a;
    REQUIRE(example);
    example->trigger();
    CHECK_FALSE(ui.window.spiceMode());
    CHECK(ui.doc->schematic().parts().size() > 3);
}

TEST_CASE("A chip that cannot run says so on the drawing, not \"rodando\"", "[editor][phase8]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    ui.doc->reset(Examples::esp32("/nao/existe.bin"));
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    QTest::qWait(300);
    CHECK(ui.view->noticeIsProblem());
    CHECK(ui.view->notice().contains(QStringLiteral("não vai rodar")));
    for (auto* l : ui.window.findChildren<QLabel*>()) CHECK_FALSE(l->text().contains(QStringLiteral("rodando em tempo real")));
    ui.window.stopAction()->trigger();
    QTest::qWait(300);
    ui.doc->reset(Examples::esp32((ui.window.libraries()->paths().basicLibrary / "esp32-wroom-32" / "exemplos" / "pisca-led.bin").string()));
    ui.view->fitToView();
    ui.window.runAction()->trigger();
    QTest::qWait(300);
    shot(ui.window, "esp32-sem-simulador.png"); // with make esp32 done, the usual screen
    CHECK(ui.view->noticeIsProblem() == mcu::QemuBackend::installFolder().empty());
    ui.window.stopAction()->trigger();
    QTest::qWait(300);
}

TEST_CASE("theme: the text of a pressed button can be read in every theme", "[editor][theme]") {
    using simc::ui::Theme;
    for (const auto& theme : Theme::all())
        for (const QRgb pressed : {0x1e3a66u, 0x2b4a80u, 0x1e2a40u}) {
            const QColor back = Theme::colorIn(theme.id, pressed), text = Theme::colorIn(theme.id, 0xe6eaf2);
            INFO(theme.id.toStdString() << " " << back.name().toStdString());
            CHECK(std::abs(back.lightnessF() - text.lightnessF()) > 0.4f);
        }
}

TEST_CASE("theme: the update button can be read in every theme", "[editor][theme]") {
    using simc::ui::Theme;
    const QString before = Theme::current();
    for (const auto& theme : Theme::all()) {
        const QColor back = Theme::colorIn(theme.id, 0x6ea8ff), text = Theme::colorIn(theme.id, 0x08130c);
        INFO(theme.id.toStdString() << " " << back.name().toStdString() << " " << text.name().toStdString());
        CHECK(std::abs(back.lightnessF() - text.lightnessF()) > 0.4f);
        Theme::setCurrent(theme.id);
        MainWindow w;
        w.resize(1100, 700);
        w.showUpdate("9.8.7");
        w.show();
        shot(w, ("canto-" + theme.id + ".png").toUtf8().constData());
    }
    Theme::setCurrent(before);
}

TEST_CASE("brand: logo and name fit their box and every theme has its own colours", "[editor][brand]") {
    using simc::ui::Brand;
    QSet<QRgb> glass;
    for (const char* id : {"escuro", "claro", "papel", "violeta", "contraste"}) glass.insert(Brand::colors(QString::fromLatin1(id)).glassBottom.rgb());
    CHECK(glass.size() == 5);
    CHECK(Brand::colors(QStringLiteral("inexistente")).letters == Brand::colors(QStringLiteral("escuro")).letters);

    for (const auto style : {Brand::Style::Chip, Brand::Style::Traces}) {
        // Painted in the middle of a larger image: nothing may leave the box.
        const QRect box(20, 20, qRound(80 * Brand::nameRatio(style)), 80);
        QImage image(box.width() + 40, 120, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        Brand::paintName(p, box, style);
        p.end();
        QRect used;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (qAlpha(image.pixel(x, y)) > 8) used |= QRect(x, y, 1, 1);
        CHECK(box.adjusted(-1, -1, 1, 1).contains(used));
        CHECK(used.width() > box.width() * 0.95);
    }
    CHECK_FALSE(Brand::icon().pixmap(16, 16).isNull());
}

namespace {
int partByReference(const Ui& ui, const std::string& reference) {
    for (const auto& p : ui.doc->schematic().parts())
        if (p.component->reference() == reference) return p.id;
    FAIL("no part " << reference);
    return 0;
}

// The digit on a display, from the segments that are lit; -1 when it is none.
int digitShown(const Ui& ui, const std::string& reference) {
    const auto it = ui.view->displays().find(partByReference(ui, reference));
    if (it == ui.view->displays().end()) return -1;
    unsigned on = 0;
    for (size_t s = 0; s < 7; ++s) on |= unsigned(it->second.segments.at(s) > 0.3) << s;
    for (int n = 0; n < 16; ++n)
        if (sevenSegmentPattern(n) == on) return n;
    return -1;
}

// A digital example, which runs live: `shown` is what has to appear.
void runLive(Ui& ui, const char* id, const std::function<bool()>& shown) {
    ui.window.openExample(QString::fromLatin1(id));
    ui.doc = ui.window.document(); // each example has its own tab
    Diagnostics d;
    ui.doc->schematic().buildCircuit().circuit->resolveNets(d);
    CHECK(d.items().empty());
    ui.window.runAction()->trigger();
    INFO(id);
    CHECK(showsWithin(10000, shown));
}

// The dot on a terminal, by the name of the pin.
std::optional<Logic> dot(const Ui& ui, const std::string& reference, const std::string& pin) {
    const Part* p = ui.doc->schematic().partByReference(reference);
    REQUIRE(p);
    for (int i = 0; i < p->component->pinCount(); ++i)
        if (p->component->pins()[i].name == pin) {
            const auto it = ui.view->pinLevels().find({p->id, i});
            if (it == ui.view->pinLevels().end()) return std::nullopt;
            return it->second;
        }
    return std::nullopt;
}
} // namespace

TEST_CASE("Digital examples: adder, decoder, BCD display and 0 to 99", "[editor][digital][examples]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.show();

    runLive(ui, "adder", [&] { return digitShown(ui, "DS1") == 8; }); // 5 + 3
    CHECK_FALSE(ui.view->litLeds().count(partByReference(ui, "LED1")));
    shot(ui.window, "somador.png");
    // A click on the switch of B3 adds 8 more: 5 + 11 = 16.
    const auto* sw = ui.doc->schematic().part(partByReference(ui, "SW8"));
    REQUIRE(sw);
    ui.click(sw->placement.pos.x, sw->placement.pos.y);
    CHECK(showsWithin(5000, [&] { return digitShown(ui, "DS1") == 0; }));
    CHECK(ui.view->litLeds().count(partByReference(ui, "LED1")) == 1);
    stopRun(ui);

    runLive(ui, "decoder", [&] { return !ui.view->litLeds().empty(); }); // number 5
    for (int i = 0; i < 8; ++i) CHECK(ui.view->litLeds().count(partByReference(ui, "LED" + std::to_string(i))) == size_t(i == 5));
    shot(ui.window, "decodificador-3-8.png");

    // The dots: 1 on the chosen output, 0 on another, on both ends of the wire.
    CHECK(dot(ui, "U1", "Y5") == Logic::High);
    CHECK(dot(ui, "LED5", "A") == Logic::High);
    CHECK(dot(ui, "U1", "Y4") == Logic::Low);
    CHECK(dot(ui, "LED4", "A") == Logic::Low);
    stopRun(ui);
    CHECK(ui.view->pinLevels().empty());

    // A real display needs the accurate mode, and the example picks it.
    runLive(ui, "bcd-display", [&] { return digitShown(ui, "DS1") == 7; });
    CHECK(ui.window.analysisPanel()->digitalMode() == AnalysisPanel::DigitalMode::Accurate);
    CHECK(dot(ui, "U1", "a") == Logic::High);
    CHECK(dot(ui, "U1", "g") == Logic::Low);
    shot(ui.window, "bcd-7-segmentos.png");
    // The switch of bit 0 while it runs: 7 becomes 6.
    const auto* bit = ui.doc->schematic().part(partByReference(ui, "SW1"));
    ui.click(bit->placement.pos.x, bit->placement.pos.y);
    CHECK(showsWithin(5000, [&] { return digitShown(ui, "DS1") == 6; }));
    stopRun(ui);

    runLive(ui, "counter99", [&] { return digitShown(ui, "DS1") == 3; });
    CHECK(ui.window.analysisPanel()->digitalMode() == AnalysisPanel::DigitalMode::Accurate); // it has a real button
    CHECK(digitShown(ui, "DS2") == 0);
    CHECK(showsWithin(8000, [&] { return digitShown(ui, "DS2") == 1 && digitShown(ui, "DS1") == 2; }));
    shot(ui.window, "contador-0-99.png");
    stopRun(ui);
}

TEST_CASE("Every example is fully wired: no input waits for a wire", "[editor][examples]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.show();
    for (const auto& e : exampleCatalog(SIMC_SOURCE_DIR "/data/biblioteca-basica")) {
        INFO(e.id.toStdString());
        ui.doc->reset(e.build());
        ui.view->fitToView();
        const Schematic& s = ui.doc->schematic();
        for (const auto& [part, pin] : s.connectivity().unconnectedPins) {
            const Component& c = *s.part(part)->component;
            UNSCOPED_INFO(c.reference() + "." + c.pins()[pin].name);
            CHECK_FALSE(c.isDigital());
            CHECK_FALSE(dynamic_cast<const BoxPart*>(&c));
        }
        shot(ui.window, ("exemplo-" + e.id + ".png").toLatin1().constData());
    }
}

TEST_CASE("Reset button of the counters: +5 V while pressed, ground through the resistor", "[editor][digital][examples]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.show();
    runLive(ui, "counter", [&] { return ui.view->pinLevels().size() > 5 && dot(ui, "U1", "Q1") == Logic::High; });
    CHECK(dot(ui, "U1", "CLR") == Logic::Low);
    shot(ui.window, "contador-reset.png");
    const Part* button = ui.doc->schematic().partByReference("RESET");
    REQUIRE(button);
    const QPoint at = ui.view->toScreen(button->placement.pos).toPoint();
    QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, at);
    CHECK(showsWithin(3000, [&] { return dot(ui, "U1", "CLR") == Logic::High && dot(ui, "U1", "Q1") == Logic::Low; }));
    shot(ui.window, "contador-reset-apertado.png");
    CHECK_FALSE(showsWithin(1200, [&] { return dot(ui, "U1", "Q0") == Logic::High; })); // held at zero
    QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, at);
    CHECK(showsWithin(3000, [&] { return dot(ui, "U1", "CLR") == Logic::Low; }));
    CHECK(showsWithin(3000, [&] { return dot(ui, "U1", "Q0") == Logic::High; })); // and it counts again
    stopRun(ui);
}

TEST_CASE("Live logic keeps few points: the run does not fill the memory and end by itself", "[editor][digital]") {
    // It kept 100 thousand points a second and stopped alone after some 15 s.
    for (const bool probe : {false, true}) {
        INFO("probe " << probe);
        Ui ui;
        ui.window.resize(1366, 768);
        ui.window.show();
        runLive(ui, "counter99", [&] { return digitShown(ui, "DS1") == 1; });
        if (probe) {
            stopRun(ui);
            const Part* r = ui.doc->schematic().partByReference("R1");
            const GridPoint at = ui.doc->schematic().pinPositions(*r)[0];
            ui.doc->edit("p", [&](Schematic& s) { s.addProbe(Probe{0, ProbeKind::Voltage, at, {}}); return true; });
            ui.window.runAction()->trigger();
            REQUIRE(showsWithin(3000, [&] { return digitShown(ui, "DS1") == 1; }));
        }
        const Part* button = ui.doc->schematic().partByReference("RESET");
        const QPoint at = ui.view->toScreen(button->placement.pos).toPoint();
        for (int i = 0; i < 3; ++i) {
            QTest::mousePress(ui.view, Qt::LeftButton, Qt::NoModifier, at);
            CHECK(showsWithin(1000, [&] { return dot(ui, "U1", "CLR") == Logic::High && digitShown(ui, "DS1") == 0; }));
            QTest::mouseRelease(ui.view, Qt::LeftButton, Qt::NoModifier, at);
            CHECK(showsWithin(1500, [&] { return digitShown(ui, "DS1") == 2; }));
        }
        stopRun(ui);
        const ResultPtr result = ui.window.lastResult();
        REQUIRE(result);
        const auto* t = result->find("time");
        REQUIRE(t);
        const double values = double(t->real.size()) * double(result->vectors.size());
        CHECK(values / t->real.back() * 60.0 < 30e6); // a minute fits, at the least
        if (!probe) CHECK(values / t->real.back() * 900.0 < 30e6);  // and many without probes
    }
}

TEST_CASE("A missing wire is said on the drawing, only where a wire is needed", "[editor][digital]") {
    Ui ui;
    Schematic s;
    auto clk = ComponentFactory::create("clock", "CLK1");
    clk->setParameter("frequency", 10.0);
    s.addPart(std::move(clk), {{0, 0}});                              // out (4,0)
    s.addPart(ComponentFactory::create("counter4", "U1"), {{12, 2}}); // CLK (7,0) CLR (7,4)
    s.addWire({{4, 0}, {7, 0}});
    ui.doc->reset(std::move(s));
    ui.window.analysisPanel()->setDigitalMode(AnalysisPanel::DigitalMode::Fast);
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(3000, [&] { return !ui.view->pinLevels().empty(); }));
    CHECK(ui.view->noticeIsProblem());
    CHECK(ui.view->notice().contains(QStringLiteral("U1.CLR")));
    CHECK_FALSE(ui.view->notice().contains(QStringLiteral("Q0"))); // unused outputs are normal
    shot(ui.window, "falta-fio.png");
    CHECK_FALSE(showsWithin(500, [&] { return dot(ui, "U1", "Q0") == Logic::High; }));
    CHECK(dot(ui, "U1", "CLR") == Logic::HighZ);
    CHECK(dot(ui, "U1", "Q0") == Logic::Unknown);
    stopRun(ui);

    // CLR to ground: it counts.
    ui.doc->edit("gnd", [](Schematic& sch) {
        sch.addPart(ComponentFactory::create("ground", "GND"), {{7, 8}});
        sch.addWire({{7, 4}, {7, 8}});
        return true;
    });
    ui.window.runAction()->trigger();
    CHECK(showsWithin(3000, [&] { return dot(ui, "U1", "Q0") == Logic::High; }));
    CHECK_FALSE(ui.view->noticeIsProblem());
    CHECK(ui.window.analysisPanel()->digitalMode() == AnalysisPanel::DigitalMode::Fast);
    stopRun(ui);
}

TEST_CASE("Pins that may stay loose: chips and the parts of the user", "[editor][parts]") {
    // A chip asks for its supply only.
    const BoxPart chip("U1", atmega328pDefinition());
    std::set<std::string> needed;
    for (const auto& p : chip.pins())
        if (!p.optional) needed.insert(p.name);
    CHECK(needed == std::set<std::string>{"VCC", "GND"});

    // An optocoupler of the user: pin 3 goes nowhere, and the base may stay open.
    BoxDefinition d;
    d.behavior = BoxDefinition::Behavior::Subcircuit;
    d.title = "OPTO";
    d.modelName = "opto";
    d.modelText = ".subckt opto a k e c b\nR1 a k 1k\nR2 c e 1k\nR3 b e 1k\n.ends";
    d.pins = {{"A", "", "a", 'L', 1}, {"K", "", "k", 'L', 2}, {"NC", "", "", 'L', 3},
              {"E", "", "e", 'R', 4}, {"C", "", "c", 'R', 5}, {"B", "", "b", 'R', 6, true}};
    Schematic s;
    s.addPart(std::make_unique<BoxPart>("U1", d), {{0, 0}});
    Schematic back;
    REQUIRE(SchematicFile::fromJson(SchematicFile::toJson(s), back, nullptr));
    std::vector<std::string> open;
    for (const auto& [part, pin] : back.connectivity().unconnectedPins) open.push_back(back.part(part)->component->pins()[pin].name);
    std::sort(open.begin(), open.end());
    CHECK(open == std::vector<std::string>{"A", "C", "E", "K"});

    // The mark is kept by Criar componente and by the file on the disk.
    Ui ui;
    ComponentCreator dlg(ui.window.libraries(), nullptr, &ui.window);
    dlg.setDefinition(d);
    dlg.resize(1200, 740);
    dlg.show();
    shot(dlg, "criar-4n25.png");
    library::ComponentDef def;
    def.id = def.name = "opto";
    def.base = "box";
    def.box = dlg.definition();
    QTemporaryDir dir;
    REQUIRE(library::writeComponent(def, dir.path().toStdString() + "/opto"));
    const auto read = library::readComponent(dir.path().toStdString() + "/opto");
    REQUIRE(read);
    REQUIRE(read->box);
    REQUIRE(read->box->pins.size() == 6);
    for (const auto& p : read->box->pins) CHECK(p.mayFloat == (p.name == "B"));
}

TEST_CASE("Logic with real parts runs live: a changeover switch does not restart the count", "[editor][digital]") {
    Ui ui;
    Schematic s;
    auto clk = ComponentFactory::create("clock", "CLK1");
    clk->setParameter("frequency", 10.0);
    s.addPart(std::move(clk), {{0, 0}});                              // out (4,0)
    s.addPart(ComponentFactory::create("counter4", "U1"), {{12, 2}}); // CLK (7,0), Q0..Q3 (17,-1..5)
    const int sw = s.addPart(ComponentFactory::create("spdt", "S1"), {{0, 30}});
    s.addPart(ComponentFactory::create("vdc", "V1"), {{20, 30}});     // + (20,26), - (20,34)
    s.addPart(ComponentFactory::create("not", "U2"), {{-20, 30}});
    s.addPart(ComponentFactory::create("ground", "GND"), {{20, 40}});
    s.addWire({{4, 0}, {7, 0}});
    s.addWire({{20, 34}, {20, 40}});
    // The wires go by name: A of the switch to ground, B to 5 V, C to the inverter.
    const auto name = [&](const std::string& reference, const std::string& pin, const char* label) {
        const Part* p = s.partByReference(reference);
        for (int i = 0; i < p->component->pinCount(); ++i)
            if (p->component->pins()[i].name == pin) s.addLabel(s.pinPositions(*p)[i], label);
    };
    name("S1", "A", "gnd");
    name("S1", "B", "vcc");
    name("S1", "C", "in");
    name("U2", "A", "in");
    name("U1", "CLR", "gnd");
    s.addLabel({20, 26}, "vcc");
    ui.doc->reset(std::move(s));
    ui.window.analysisPanel()->setDigitalMode(AnalysisPanel::DigitalMode::Accurate);
    ui.window.runAction()->trigger();
    auto count = [&] {
        int n = 0;
        for (int b = 0; b < 4; ++b)
            if (dot(ui, "U1", "Q" + std::to_string(b)) == Logic::High) n |= 1 << b;
        return n;
    };
    REQUIRE(showsWithin(8000, [&] { return count() == 5; }));
    CHECK(dot(ui, "S1", "C") == Logic::Low);
    CHECK(dot(ui, "U2", "Y") == Logic::High);
    ui.view->operateInput(sw, 0);
    CHECK(showsWithin(3000, [&] { return dot(ui, "U2", "Y") == Logic::Low; }));
    CHECK(dot(ui, "S1", "C") == Logic::High);
    CHECK(count() >= 5);
    CHECK(count() < 12);
    stopRun(ui);
    CHECK(ui.view->pinLevels().empty());
}

TEST_CASE("Every part of the basic library has a symbol that matches its pins", "[editor][library]") {
    Ui ui;
    for (const auto& r : ui.window.libraries()->components()) {
        INFO(r.def->id);
        const auto part = library::instantiate(*r.def, "", "X1");
        REQUIRE(part);
        const SymbolShape shape = symbolShape(*part);
        CHECK(int(shape.pins.size()) == part->pinCount());
        for (size_t i = 0; i < shape.pins.size(); ++i)
            for (size_t j = i + 1; j < shape.pins.size(); ++j) CHECK_FALSE(shape.pins[i] == shape.pins[j]);
        CHECK(UiText::kindName(r.def->base) != QString::fromStdString(r.def->base));
    }
    // A sheet with the digital symbols, to look at.
    if (!qEnvironmentVariableIsSet("SIMC_SHOTS")) return;
    QImage sheet(1800, 2300, QImage::Format_RGB32);
    sheet.fill(QColor(0x0b, 0x0f, 0x17));
    QPainter p(&sheet);
    p.setRenderHint(QPainter::Antialiasing);
    double x = 90, y = 0, rowHeight = 0;
    const double u = 8;
    for (const auto& k : ComponentFactory::kinds()) {
        const auto part = ComponentFactory::create(k.id, "X1");
        if (!part->isDigital()) continue;
        const SymbolShape s = symbolShape(k.id);
        const double height = (s.bodyMax.y - s.bodyMin.y + 8) * u;
        if (x > 1720) { x = 90; y += rowHeight; rowHeight = 0; }
        p.save();
        p.translate(x, y - s.bodyMin.y * u + 24);
        p.setPen(QPen(QColor(0x7f, 0xa8, 0xf5), 1.4));
        SymbolPainter::draw(p, k.id, u, part.get(), false);
        p.restore();
        p.setPen(Qt::white);
        p.drawText(QRectF(x - 80, y, 160, 16), Qt::AlignCenter, QString::fromStdString(k.id));
        rowHeight = std::max(rowHeight, height);
        x += 150;
    }
    p.end();
    sheet.save(qEnvironmentVariable("SIMC_SHOTS") + "/simbolos.png");
}

TEST_CASE("The inductor is connected where its symbol ends", "[editor][parts]") {
    CHECK(symbolShape("inductor").pins == symbolShape("resistor").pins);
}

TEST_CASE("Component search ignores accents and word order", "[editor][library]") {
    Ui ui;
    LibraryPicker picker(ui.window.libraries(), ui.view);
    auto* search = picker.findChild<QLineEdit*>();
    auto* list = picker.findChild<QTreeWidget*>();
    REQUIRE(search);
    REQUIRE(list);
    const auto found = [&](const QString& text) {
        search->setText(text);
        QStringList names;
        for (int i = 0; i < list->topLevelItemCount(); ++i)
            if (!list->topLevelItem(i)->isHidden()) names << list->topLevelItem(i)->text(0);
        return names;
    };
    CHECK(found("memoria ram").contains(QStringLiteral("Memória RAM 16x4")));
    CHECK(found("segmentos decodificador").size() >= 2);
    CHECK(found("DECODIFICADOR").contains(QStringLiteral("Decodificador 2:4")));
    CHECK(found("codificadores").contains(QStringLiteral("Codificador 4:2"))); // by category
    CHECK(found("nada disso existe").isEmpty());
    found("decodificador");
    picker.show();
    shot(picker, "busca-decodificador.png");
}

TEST_CASE("Values can be typed short, and are shown short", "[editor][values]") {
    Ui ui;
    ui.pick("resistor");
    ui.click(10, 10);
    ui.escape();
    ui.view->setSelection({{ItemType::Part, ui.doc->schematic().parts().front().id}});
    QTest::qWait(20);
    auto* props = ui.window.findChild<PropertiesPanel*>();
    REQUIRE(props);
    const int id = ui.doc->schematic().parts().front().id;
    const auto resistance = [&] { return ui.doc->schematic().part(id)->component->parameter("value").value(); };
    // Rebuilt after every change: always look for the field again.
    const auto field = [&] {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto* e = props->findChild<ValueEdit*>();
        REQUIRE(e);
        return e;
    };
    const auto type = [&](const QString& text) {
        auto* e = field();
        e->setFocus();
        e->selectAll();
        QTest::keyClicks(e, text);
        QTest::keyClick(e, Qt::Key_Return);
        QTest::qWait(20);
        return field()->text();
    };
    const QChar dot = Language::decimalPoint();
    CHECK(type("47000") == QStringLiteral("47 kΩ"));
    CHECK(resistance() == 47e3);
    CHECK(type("2.2M") == QStringLiteral("2.2 MΩ").replace(QLatin1Char('.'), dot));
    CHECK(resistance() == 2.2e6);
    CHECK(type("100m") == QStringLiteral("100 mΩ"));
    CHECK(type("1E3") == QStringLiteral("1 kΩ"));
    CHECK(type("4k7") == QStringLiteral("4.7 kΩ").replace(QLatin1Char('.'), dot));
    const auto steps = ui.doc->undoStack()->count();
    CHECK(type("4700") == QStringLiteral("4.7 kΩ").replace(QLatin1Char('.'), dot)); // same value: nothing to undo
    CHECK(ui.doc->undoStack()->count() == steps);
    type("4k7k");
    CHECK(resistance() == 4700.0);
    shot(ui.window, "valores-curtos.png");
}

TEST_CASE("Counts and times of the analysis take short values", "[editor][values]") {
    CountEdit count;
    count.setRange(10, 10'000'000);
    const auto type = [&](const QString& text) {
        count.setFocus();
        count.selectAll();
        QTest::keyClicks(&count, text);
        QTest::keyClick(&count, Qt::Key_Return);
        return count.value();
    };
    count.show();
    CHECK(type("10k") == 10'000);
    CHECK(count.text() == QStringLiteral("10 k"));
    CHECK(type("1M") == 1'000'000);
    CHECK(type("2E5") == 200'000);
    CHECK(type("20.000") == 20'000); // thousands, not twenty
    CHECK(type("501") == 501);
    CHECK(type("abc") == 501);
    CHECK(type("1G") == 501); // over the limit

    ValueEdit time(1.0 / 3.0, "s");
    CHECK(time.value() == 1.0 / 3.0); // exact while nobody edits it
    time.setText("0,0005");
    QTest::keyClick(&time, Qt::Key_Return);
    CHECK(time.text() == QStringLiteral("500 µs"));
}

TEST_CASE("The generator takes the current with its own prefix", "[editor][values]") {
    Ui ui;
    GeneratorDialog dlg(ui.window.libraries(), QStringLiteral("D1"), false);
    dlg.setPoints({{0.1e-3, 0.480}, {1e-3, 0.584}, {10e-3, 0.694}, {100e-3, 0.850}});
    auto* points = dlg.findChildren<QTableWidget*>().front();
    const double n = dlg.fit().n;
    REQUIRE(dlg.fit().ok);
    const char* same[] = {"100u", "1 mA", "10m", "0,1 A"};
    for (int r = 0; r < 4; ++r) points->item(r, 1)->setText(same[r]);
    points->item(1, 2)->setText("584m");
    CHECK(dlg.fit().ok);
    CHECK(dlg.fit().n == Approx(n));

}

TEST_CASE("any screen: nothing important is left out of a small window", "[editor][screen]") {
    Ui ui;
    ui.doc->reset(logicCounter()); // digital parts: the longest top bar
    const QSize size = GENERATE(QSize(1024, 560), QSize(1280, 680), QSize(1366, 700), QSize(1920, 1040), QSize(3440, 1400));
    CAPTURE(size.width(), size.height());
    // The window can really get this small.
    CHECK(ui.window.minimumSizeHint().height() <= size.height());
    CHECK(ui.window.minimumSizeHint().width() <= size.width());
    ui.window.resize(size);
    QTest::qWait(50);
    CHECK(ui.window.size() == size);
    // Rodar, Parar and the analysis settings are in sight.
    auto* bar = ui.window.findChild<QToolBar*>("topBar");
    for (QAction* a : {ui.window.runAction(), ui.window.stopAction()}) {
        QWidget* b = bar->widgetForAction(a);
        CHECK(b->isVisible());
        CHECK(b->geometry().right() < bar->width());
    }
    CHECK(ui.window.findChild<AnalysisPanel*>()->isVisible());
    CHECK(ui.window.findChild<QToolBar*>("analysisRow")->isVisible() == (size.width() < 1200));
    // Every tool of the floating box, standing or lying.
    ToolBox* box = ui.window.toolBox();
    for (bool vertical : {false, true}) {
        box->setVertical(vertical);
        CHECK(ui.view->rect().contains(box->geometry()));
        for (auto* b : box->findChildren<QToolButton*>()) CHECK(box->rect().contains(b->geometry()));
    }
    // The start screen too.
    ui.window.showStartPage();
    QTest::qWait(50);
    CHECK(ui.window.size() == size);
    CHECK(ui.window.minimumSizeHint().height() <= size.height());
    CHECK_FALSE(ui.window.findChild<QToolBar*>("analysisRow")->isVisible());
}

TEST_CASE("any screen: the drawing follows the window until the user zooms", "[editor][screen]") {
    Ui ui;
    ui.doc->reset(Examples::rc());
    ui.view->fitToView();
    const double before = ui.view->toScreen({10, 0}).x() - ui.view->toScreen({0, 0}).x();
    ui.window.resize(2400, 1300);
    QTest::qWait(50);
    CHECK(ui.view->toScreen({10, 0}).x() - ui.view->toScreen({0, 0}).x() > before);
    QWheelEvent wheel(QPointF(300, 300), ui.view->mapToGlobal(QPointF(300, 300)), {}, {0, 120}, Qt::NoButton, Qt::NoModifier,
                      Qt::NoScrollPhase, false);
    QApplication::sendEvent(ui.view, &wheel);
    CHECK_FALSE(ui.view->isFitted());
    const QPointF origin = ui.view->toScreen({0, 0});
    ui.window.resize(1400, 900);
    QTest::qWait(50);
    CHECK(ui.view->toScreen({0, 0}) == origin);
}

TEST_CASE("any screen: every window fits a small one", "[editor][screen]") {
    Ui ui;
    library::LibraryManager* libs = ui.window.libraries();
    ImportDialog import(libs);
    GeneratorDialog generator(libs, QStringLiteral("D1"), false);
    SemiconductorEditor editor(libs, nullptr);
    DatasheetDialog datasheet(DatasheetDialog::Purpose::NewComponent, "diode", libs);
    ComponentCreator creator(libs, nullptr);
    LibraryDialog library(libs);
    NewProjectDialog project(exampleCatalog({}));
    for (QWidget* w : std::initializer_list<QWidget*>{&import, &generator, &editor, &datasheet, &creator, &library, &project,
                                                      ui.window.findChild<LibraryPanel*>()->picker()}) {
        w->show();
        QTest::qWait(20);
        const QSize space = w->screen()->availableGeometry().size(); // 800×800 in the tests
        INFO(w->metaObject()->className() << " has " << w->width() << "x" << w->height());
        CHECK(w->width() <= space.width());
        CHECK(w->height() <= space.height());
        w->hide();
    }
}

TEST_CASE("Basic parts box: a circuit drawn without opening the library", "[editor][quick]") {
    Ui ui;
    QuickParts* quick = ui.window.quickParts();
    REQUIRE(quick);
    for (const char* kind : {"vdc", "vgen", "ground", "resistor", "capacitor", "inductor"}) {
        CAPTURE(kind);
        QToolButton* b = quick->button(QLatin1String(kind));
        REQUIRE(b);
        CHECK(b->fontMetrics().horizontalAdvance(b->text()) <= b->width());
        QTest::mouseClick(b, Qt::LeftButton);
        CHECK(ui.view->tool() == SchematicView::Tool::Place);
        CHECK(b->isChecked());
        // Only one is pressed at a time.
        int pressed = 0;
        for (auto* other : quick->findChildren<QToolButton*>()) pressed += other->isChecked();
        CHECK(pressed == 1);
    }
    // Esc and a second click both end the placing.
    ui.escape();
    CHECK_FALSE(quick->button("inductor")->isChecked());
    QTest::mouseClick(quick->button("resistor"), Qt::LeftButton);
    QTest::mouseClick(quick->button("resistor"), Qt::LeftButton);
    CHECK(ui.view->tool() == SchematicView::Tool::Select);
    CHECK_FALSE(quick->button("resistor")->isChecked());
    CHECK(ui.doc->schematic().parts().empty());

    // The capacitor is turned to stand; the ground picked next is not.
    QTest::mouseClick(quick->button("capacitor"), Qt::LeftButton);
    ui.key(Qt::Key_R);
    QTest::mouseClick(quick->button("ground"), Qt::LeftButton);
    ui.click(0, 0);
    ui.escape();
    CHECK(ui.doc->schematic().parts().front().placement.rotation == 0);
    ui.key(Qt::Key_Z, Qt::ControlModifier);

    // Two resistors in line: 12 V dropped on the middle of a wire, 6 V between them.
    QTest::mouseClick(quick->button("resistor"), Qt::LeftButton);
    ui.click(0, 0);
    ui.click(6, 0); // its pin touches the first one
    QTest::mouseClick(quick->button("ground"), Qt::LeftButton);
    ui.click(9, 0);
    ui.escape();
    ui.key(Qt::Key_W);
    ui.click(-3, 0);
    ui.click(-11, 0);
    ui.key(Qt::Key_Return);
    ui.escape();
    QTest::mouseClick(quick->button("vgen"), Qt::LeftButton);
    ui.click(-7, 0);
    ui.escape();
    REQUIRE(ui.doc->schematic().parts().size() == 4);
    CHECK_FALSE(ui.doc->schematic().parts()[0].component->libraryId().empty());
    CHECK(UiText::valueText(*ui.doc->schematic().parts()[3].component) == "12V");
    const auto built = ui.doc->schematic().buildCircuit();
    Diagnostics d;
    Netlist nl = NetlistGenerator::generate(*built.circuit, OpAnalysis{}, d);
    INFO(nl.text());
    SimulationResult r = NgspiceEngine::instance().run(nl);
    REQUIRE(r.ok());
    const Component* first = built.circuit->find(built.partToComponent.at(ui.doc->schematic().parts()[0].id));
    REQUIRE(first);
    CHECK(*r.opVoltage(nl.nets.netOf(first->pin(0))) == Approx(12.0).epsilon(0.001));
    CHECK(*r.opVoltage(nl.nets.netOf(first->pin(1))) == Approx(6.0).epsilon(0.001));

    // While simulating nothing is placed: the box leaves the drawing free.
    CHECK(quick->isVisible());
    ui.window.runAction()->trigger();
    CHECK_FALSE(quick->isVisible());
    stopRun(ui);
    CHECK(quick->isVisible());
}

TEST_CASE("Basic parts box: beside the tools, dragged anywhere on the drawing", "[editor][quick]") {
    for (const char* key : {"quickparts/pos", "quickparts/vertical", "toolbox/pos", "toolbox/vertical"}) QSettings().remove(key);
    {
        Ui ui;
        QTest::qWait(50);
        QuickParts* quick = ui.window.quickParts();
        CHECK(quick->parentWidget() == ui.view); // floats over the drawing
        CHECK_FALSE(quick->geometry().intersects(ui.window.toolBox()->geometry()));
        // Dragged by the grip.
        const QPoint from = quick->pos(), grab(8, quick->height() / 2);
        QTest::mousePress(quick, Qt::LeftButton, Qt::NoModifier, grab);
        QTest::mouseMove(quick, grab + QPoint(150, 200));
        QTest::mouseRelease(quick, Qt::LeftButton, Qt::NoModifier, grab);
        CHECK(quick->pos() == from + QPoint(150, 200));
        // Standing or lying, everything stays inside a small drawing.
        for (const QSize size : {QSize(420, 320), QSize(1000, 700)})
            for (bool vertical : {true, false}) {
                ui.view->resize(size);
                quick->setVertical(vertical);
                CHECK(ui.view->rect().contains(quick->geometry()));
                for (auto* b : quick->findChildren<QToolButton*>()) CHECK(quick->rect().contains(b->geometry()));
            }
        quick->move(300, 250);
        QTest::mousePress(quick, Qt::LeftButton, Qt::NoModifier, grab);
        QTest::mouseRelease(quick, Qt::LeftButton, Qt::NoModifier, grab);
    }
    // It comes back where it was left.
    Ui again;
    CHECK(again.window.quickParts()->pos() == QPoint(300, 250));
    for (const char* key : {"quickparts/pos", "quickparts/vertical"}) QSettings().remove(key);
}

TEST_CASE("DC generator: the label stays upright, away from its pin, and grows with the text", "[editor][parts]") {
    const auto part = ComponentFactory::create("vgen", "VG1");
    const QRectF up = SymbolPainter::supplyLabel(part.get(), {0, -1});
    const QRectF down = SymbolPainter::supplyLabel(part.get(), {0, 1});
    const QRectF right = SymbolPainter::supplyLabel(part.get(), {1, 0});
    CHECK(up.width() > up.height());
    CHECK(right.size() == up.size()); // not turned
    CHECK(up.bottom() < 0);
    CHECK(down.top() > 0);
    CHECK(right.left() > 0);
    part->setParameter("voltage", -12.55);
    CHECK(SymbolPainter::supplyLabel(part.get(), {0, -1}).width() > up.width());
}

TEST_CASE("Generator: the signal is picked from a list and only its fields show", "[editor][signals]") {
    Ui ui;
    QTest::mouseClick(ui.window.quickParts()->button("vgen"), Qt::LeftButton);
    ui.click(0, 0);
    ui.escape();
    const int id = ui.doc->schematic().parts().front().id;
    const auto part = [&]() -> const Component& { return *ui.doc->schematic().part(id)->component; };
    // Drawings from before the signals say only "voltage": they stay DC.
    CHECK(part().parameter("wave") == 0.0);
    CHECK(UiText::valueText(part()) == "12V");
    ui.click(0, -2); // on the label
    QTest::qWait(50);
    auto* panel = ui.window.findChild<PropertiesPanel*>();
    const auto labels = [&] {
        QTest::qWait(50);
        QStringList all;
        for (auto* l : panel->findChildren<QLabel*>()) all << l->text();
        return all;
    };
    CHECK(labels().contains(UiText::parameterName("voltage")));
    CHECK_FALSE(labels().contains(UiText::parameterName("frequency")));
    const auto waves = part().choices("wave");
    for (size_t i = 1; i < waves.size(); ++i) {
        INFO(waves[i]);
        QComboBox* list = nullptr;
        for (auto* c : panel->findChildren<QComboBox*>())
            if (c->count() == int(waves.size())) list = c;
        REQUIRE(list);
        if (waves[i] != "pwm") CHECK(list->itemText(int(i)).toLower() != QString::fromStdString(waves[i])); // has a name
        CHECK_FALSE(list->itemIcon(int(i)).isNull());
        list->setCurrentIndex(int(i));
        emit list->activated(int(i));
        CHECK(part().parameter("wave") == double(i));
        const QStringList shown = labels();
        for (const auto& info : part().parameters())
            CHECK(shown.contains(UiText::parameterName(info.key)) == part().usesParameter(info.key));
        CHECK_FALSE(shown.contains(UiText::parameterName("voltage")));
        CHECK(panel->findChild<WavePreview*>());
    }
    // Saved and opened again with its signal; one undo step for each choice.
    const QByteArray json = SchematicFile::toJson(ui.doc->schematic());
    CHECK(json.contains("\"wave\""));
    ui.key(Qt::Key_Z, Qt::ControlModifier);
    CHECK(part().parameter("wave") == double(waves.size() - 2));
}

TEST_CASE("Neighbour pins each get their own label, and labels turn", "[editor][label]") {
    Ui ui;
    Schematic s;
    s.addPart(ComponentFactory::create("lcd1602", "LCD1"), {{0, 0}});
    const auto pins = s.pinPositions(s.parts().front());
    ui.doc->reset(std::move(s));
    ui.view->fitToView();
    const auto& labels = [&]() -> const std::vector<NetLabel>& { return ui.doc->schematic().labels(); };
    const auto answer = [&](const QString& text) {
        QTimer::singleShot(100, &ui.window, [text] {
            auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            dialog->setTextValue(text);
            dialog->accept();
        });
    };
    // D4 to D7, side by side, two grid units apart.
    ui.view->setTool(SchematicView::Tool::Label);
    for (int i = 0; i < 4; ++i) {
        const GridPoint pin = pins[10 + i];
        answer(QStringLiteral("PORTA%1").arg(i));
        ui.click(pin.x, pin.y);
        REQUIRE(labels().size() == size_t(i + 1));
        CHECK(labels()[i].text == "PORTA" + std::to_string(i));
        CHECK(labels()[i].pos == pin);
        CHECK(labels()[i].rotation == 3); // up, away from the display
    }
    // The same with the names lying over the next pin.
    ui.doc->undoStack()->undo();
    ui.doc->edit("deitar", [&](Schematic& d) { d.label(d.labels()[2].id)->rotation = 0; return true; });
    answer("PORTA3");
    ui.click(pins[13].x, pins[13].y);
    REQUIRE(labels().size() == 4);
    CHECK(labels()[2].text == "PORTA2");

    // R over a label turns it, also with the label tool still on.
    ui.key(Qt::Key_R);
    CHECK(labels()[3].rotation == 2);
    ui.escape();
    ui.view->setSelection({{ItemType::Label, labels()[3].id}});
    ui.view->rotateSelection();
    CHECK(labels()[3].rotation == 1);
    ui.view->rotateSelection();
    CHECK(labels()[3].rotation == 0);
    // R before placing chooses how the next one goes.
    ui.view->setTool(SchematicView::Tool::Label);
    ui.move(pins[3].x, pins[3].y);
    ui.view->rotateSelection();
    answer("RS");
    ui.click(pins[3].x, pins[3].y);
    REQUIRE(labels().size() == 5);
    CHECK(labels()[4].rotation == 2);
    // The file keeps it.
    Schematic back;
    QString error;
    REQUIRE(SchematicFile::fromJson(SchematicFile::toJson(ui.doc->schematic()), back, &error));
    CHECK(back.labels()[4].rotation == 2);
}

TEST_CASE("Text LCD with 8 data wires: D0 to D3 take labels and wires, and the program writes", "[editor][displays]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    const bool wires = GENERATE(false, true);
    CAPTURE(wires);
    // The example, with the six signal wires (they end on the chip) taken off.
    Schematic s = Examples::lcdParallel(std::string(SIMC_SOURCE_DIR) + "/tests/data/lcd-8fios.hex");
    std::vector<int> off;
    for (const auto& w : s.wires())
        if (w.points.front().x == 9 && w.points.size() == 3) off.push_back(w.id);
    REQUIRE(off.size() == 6);
    for (int id : off) s.remove({ItemType::Wire, id});
    const auto pinAt = [&s](const char* ref, const std::string& name) {
        const Part* p = s.partByReference(ref);
        const auto& pins = p->component->pins();
        for (size_t i = 0; i < pins.size(); ++i)
            if (pins[i].name == name) return s.pinPositions(*p)[i];
        FAIL("no pin " << name);
        return GridPoint{};
    };
    std::vector<std::array<GridPoint, 2>> links{{pinAt("LCD1", "RS"), pinAt("U1", "PB1")}, {pinAt("LCD1", "E"), pinAt("U1", "PB2")}};
    const char* data[] = {"PB3", "PB4", "PB5", "PC0", "PC1", "PC2", "PC3", "PC4"};
    for (int i = 0; i < 8; ++i) links.push_back({pinAt("LCD1", "D" + std::to_string(i)), pinAt("U1", data[i])});
    ui.doc->reset(std::move(s));
    ui.view->fitToView();
    const size_t before = ui.doc->schematic().wires().size();
    for (size_t i = 0; i < links.size(); ++i) {
        for (int end = 0; end < 2 && !wires; ++end) {
            ui.view->setTool(SchematicView::Tool::Label);
            QTimer::singleShot(50, &ui.window, [i] {
                auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                dialog->setTextValue(QStringLiteral("SINAL%1").arg(i));
                dialog->accept();
            });
            ui.click(links[i][size_t(end)].x, links[i][size_t(end)].y);
        }
        if (!wires) continue;
        ui.view->setTool(SchematicView::Tool::Wire);
        ui.click(links[i][0].x, links[i][0].y);
        ui.click(links[i][1].x, links[i][1].y);
        ui.escape();
        // It leaves the pin upwards, not over the pins next to it.
        CHECK(ui.doc->schematic().wires().back().points.at(1).x == links[i][0].x);
    }
    if (wires) CHECK(ui.doc->schematic().wires().size() == before + links.size());
    else CHECK(ui.doc->schematic().labels().size() == 2 * links.size());
    const int id = ui.doc->schematic().partByReference("LCD1")->id;
    ui.window.runAction()->trigger();
    const auto text = [&](size_t line) {
        const auto it = ui.view->displays().find(id);
        return it == ui.view->displays().end() || it->second.text.size() < 2 ? std::string() : it->second.text[line];
    };
    CHECK(QTest::qWaitFor([&] { return text(1) == "D0 a D3 ok      "; }, 4000));
    CHECK(text(0) == "Oito fios 0123  ");
    INFO(ui.view->notice().toStdString());
    CHECK_FALSE(ui.view->noticeIsProblem());
    ui.window.stopAction()->trigger();
}

TEST_CASE("Text LCD worked by hand with logic switches, without a chip", "[editor][displays]") {
    Ui ui;
    ui.window.setSpiceMode(false);
    Schematic s;
    s.addPart(ComponentFactory::create("lcd1602", "LCD1"), {{40, 40}});
    const Part* lcd = s.partByReference("LCD1");
    const auto pins = s.pinPositions(*lcd);
    for (int i : {0, 2, 4, 15}) s.addPart(ComponentFactory::create("ground", "GND"), {pins[size_t(i)], 2});
    s.addPart(ComponentFactory::create("vterm", "VT1"), {pins[1]});
    s.addPart(ComponentFactory::create("vterm", "VT2"), {pins[14]});
    std::map<int, int> switchOf; // LCD pin -> part
    for (int i : {3, 5, 6, 7, 8, 9, 10, 11, 12, 13}) {
        const std::string name = "K" + std::to_string(i);
        auto toggle = ComponentFactory::create("lswitch", name);
        REQUIRE(toggle->setParameter("state", 0.0));
        switchOf[i] = s.addPart(std::move(toggle), {{-20, 6 * i}});
        s.addLabel(s.pinPositions(*s.partByReference(name))[0], name);
        s.addLabel(pins[size_t(i)], name);
    }
    ui.doc->reset(std::move(s));
    const int id = ui.doc->schematic().partByReference("LCD1")->id;
    ui.window.runAction()->trigger();
    REQUIRE(QTest::qWaitFor([&] { return ui.view->displays().count(id) > 0; }, 8000));
    std::map<int, bool> now;
    const auto set = [&](int pin, bool high) {
        if (now[pin] == high) return;
        now[pin] = high;
        ui.view->operateInput(switchOf.at(pin), 1.0);
        QTest::qWait(60);
    };
    const auto send = [&](bool rs, int value) {
        set(3, rs);
        for (int bit = 0; bit < 8; ++bit) set(6 + bit, value >> bit & 1);
        set(5, true);
        set(5, false);
    };
    send(false, 0x38);
    send(false, 0x0C);
    send(true, 'G');
    CHECK(QTest::qWaitFor([&] { const auto& t = ui.view->displays().at(id).text; return !t.empty() && t[0][0] == 'G'; }, 3000));
    ui.window.stopAction()->trigger();
}

TEST_CASE("Bug report: a .zip with the circuit and the program, without the name of the user", "[editor][report]") {
    Ui ui;
    QTemporaryDir folder;
    const std::string original = (ui.window.libraries()->paths().basicLibrary / "atmega328p" / "exemplos" / "pisca-led.hex").string();
    // A program inside the home folder, as it usually is.
    QTemporaryDir home(QDir::homePath() + "/simc-report-XXXXXX");
    REQUIRE(home.isValid());
    const QString program = home.filePath("meu.hex");
    REQUIRE(QFile::copy(QString::fromStdString(original), program));
    ui.doc->reset(Examples::blink(program.toStdString()));

    const QString log = "erro em " + home.filePath("x.cir");
    BugReportDialog dialog(&ui.doc->schematic(), log, "* netlist", &ui.window);
    dialog.findChild<QPlainTextEdit*>("bugHappened")->setPlainText("O LED não pisca & para # 100%");
    dialog.show();
    QApplication::processEvents();
    shot(dialog, "relatar-defeito.png");

    const QString zip = folder.filePath("defeito.zip");
    REQUIRE(dialog.savePackage(zip));
    QProcess unzip;
    unzip.start("python3", {"-I", "-c", "import sys,zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])", zip, folder.path()});
    REQUIRE(unzip.waitForFinished());
    REQUIRE(unzip.exitCode() == 0);
    const QDir out(folder.filePath("defeito"));
    CHECK(out.entryList(QDir::Files) == QStringList{"circuito.simc", "log.txt", "meu.hex", "netlist.cir", "relato.txt"});
    for (const QString& name : out.entryList(QDir::Files)) {
        QFile f(out.filePath(name));
        REQUIRE(f.open(QIODevice::ReadOnly));
        CHECK_FALSE(f.readAll().contains(QDir::homePath().toUtf8()));
    }
    Schematic back;
    QString error;
    REQUIRE(SchematicFile::load(back, out.filePath("circuito.simc"), &error));
    CHECK(back.parts().size() == ui.doc->schematic().parts().size());

    // Only what is ticked goes in.
    dialog.findChild<QCheckBox*>("bugCircuit")->setChecked(false);
    dialog.findChild<QCheckBox*>("bugLog")->setChecked(false);
    const BugReport little = dialog.report();
    CHECK(little.circuit.isEmpty());
    CHECK(little.programs.isEmpty());
    CHECK(little.log.isEmpty());
    CHECK(little.netlist.isEmpty());

    // A program that is gone does not make a package without saying so.
    dialog.findChild<QCheckBox*>("bugCircuit")->setChecked(true);
    dialog.findChild<QCheckBox*>("bugPrograms")->setChecked(true);
    REQUIRE(QFile::remove(program));
    CHECK_FALSE(dialog.savePackage(folder.filePath("outro.zip")));
    CHECK_FALSE(QFile::exists(folder.filePath("outro.zip")));
    CHECK(dialog.findChild<QLabel*>("bugMessage")->text().contains("meu.hex"));
}

TEST_CASE("Bug report: the address opens the form of the language, with the fields the form has", "[editor][report]") {
    CHECK(BugReport::formUrl({}, "en", "a", "b").isEmpty());
    for (const char* language : {"pt_BR", "en", "zh_TW"}) {
        const QUrl url = BugReport::formUrl("https://github.com/someone/PiscaLab", language, "a & b # 100%", "c");
        CHECK(url.isValid());
        const QUrlQuery query(url);
        CHECK(query.queryItemValue("happened", QUrl::FullyDecoded) == "a & b # 100%");
        QFile form(QStringLiteral(SIMC_SOURCE_DIR "/.github/ISSUE_TEMPLATE/") + query.queryItemValue("template"));
        INFO(form.fileName().toStdString());
        REQUIRE(form.open(QIODevice::ReadOnly));
        const QByteArray text = form.readAll();
        for (const auto& item : query.queryItems())
            if (item.first != "template") CHECK(text.contains("id: " + item.first.toUtf8() + "\n"));
    }
}

TEST_CASE("New version: what counts as newer, and which answers are believed", "[editor][update]") {
    CHECK(UpdateCheck::isNewer("v0.10.0", "0.9.9"));
    CHECK(UpdateCheck::isNewer("1", "0.9"));
    CHECK_FALSE(UpdateCheck::isNewer("v0.1.0", "0.1.0"));
    CHECK_FALSE(UpdateCheck::isNewer("0.1", "0.1.0"));
    CHECK_FALSE(UpdateCheck::isNewer("0.0.9", "0.1.0"));
    CHECK_FALSE(UpdateCheck::isNewer("0.2.0-beta", "0.1.0"));
    CHECK_FALSE(UpdateCheck::isNewer("", "0.1.0"));

    const QString repo = "https://github.com/someone/PiscaLab";
    CHECK(UpdateCheck::addressFor(repo) == QUrl("https://api.github.com/repos/someone/PiscaLab/releases/latest"));
    CHECK(UpdateCheck::addressFor("").isEmpty());
    const auto good = UpdateCheck::parse(R"({"tag_name":"v9.8.7","html_url":"https://github.com/someone/PiscaLab/releases/tag/v9.8.7"})", repo);
    CHECK(good.version == "9.8.7");
    CHECK_FALSE(UpdateCheck::parse(R"({"tag_name":"v9.8.7","html_url":"https://example.com/releases/tag/v9.8.7"})", repo).isValid());
    CHECK_FALSE(UpdateCheck::parse(R"({"message":"Not Found"})", repo).isValid());
    CHECK_FALSE(UpdateCheck::parse("<html>", repo).isValid());
}

TEST_CASE("New version: asked once a day, and not at all when turned off", "[editor][update]") {
    // A stand-in for GitHub, in this computer.
    QTcpServer server;
    REQUIRE(server.listen(QHostAddress::LocalHost));
    int asked = 0;
    QByteArray received;
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        QTcpSocket* s = server.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead, s, [&, s] {
            received += s->readAll();
            if (!received.endsWith("\r\n\r\n")) return;
            ++asked;
            const QByteArray body = R"({"tag_name":"v9.8.7","html_url":"https://github.com/someone/PiscaLab/releases/tag/v9.8.7"})";
            s->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            s->disconnectFromHost();
        });
    });
    const QUrl address(QStringLiteral("http://127.0.0.1:%1/latest").arg(server.serverPort()));
    const QString repo = "https://github.com/someone/PiscaLab";
    struct Clean {
        Clean() { appSettings().remove("atualizacao"); }
        ~Clean() { appSettings().remove("atualizacao"); }
    } clean;

    UpdateCheck off(repo);
    off.setAddress(address);
    off.setEnabled(false);
    off.start();
    QTest::qWait(100);
    CHECK(asked == 0);

    UpdateCheck first(repo);
    first.setAddress(address);
    first.setEnabled(true);
    REQUIRE(QTest::qWaitFor([&] { return first.newer().isValid(); }));
    CHECK(first.newer().version == "9.8.7");
    CHECK(asked == 1);
    CHECK_FALSE(received.contains(QDir::home().dirName().toUtf8() + "@"));

    // Opened again the same day: it remembers, without asking.
    UpdateCheck second(repo);
    second.setAddress(address);
    second.start();
    CHECK(second.newer().version == "9.8.7");
    QTest::qWait(100);
    CHECK(asked == 1);
    second.setEnabled(false);
    CHECK_FALSE(second.newer().isValid());
}

TEST_CASE("Corner of the menu bar: report a bug, the version and the update", "[editor][update]") {
    Ui ui;
    auto* report = ui.window.findChild<QToolButton*>("cornerReport");
    auto* update = ui.window.findChild<QToolButton*>("cornerUpdate");
    REQUIRE(report);
    REQUIRE(update);
    CHECK(report->isVisible());
    CHECK(update->isHidden());
    CHECK(ui.window.findChild<QLabel*>("cornerVersion")->text() == "v" SIMC_VERSION);
    shot(ui.window, "canto-sem.png");
    ui.window.showUpdate("9.8.7");
    QApplication::processEvents();
    CHECK(update->isVisible());
    CHECK(update->text().contains("9.8.7"));
    // Whole inside the window, and the menus are still there.
    const QRect r(update->mapTo(&ui.window, QPoint(0, 0)), update->size());
    CHECK(ui.window.rect().contains(r));
    CHECK(update->width() >= update->sizeHint().width());
    shot(ui.window, "canto-com.png");
    ui.window.resize(1024, 700);
    QApplication::processEvents();
    shot(ui.window, "canto-1024.png");
    ui.window.showUpdate({});
    CHECK(update->isHidden());

    bool opened = false;
    QTimer::singleShot(0, [&] {
        opened = qobject_cast<BugReportDialog*>(QApplication::activeModalWidget());
        if (auto* w = QApplication::activeModalWidget()) w->close();
    });
    QTest::mouseClick(report, Qt::LeftButton);
    CHECK(opened);
}

// The serial example with a probe on its LED, stopped when the clock says so.
static void probedRun(Ui& ui, const char* until) {
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    ui.window.openExample("serial");
    ui.view->fitToView();
    ui.window.document()->edit("P", [](Schematic& s) {
        for (const auto& p : s.parts())
            if (p.component->kindId() == "led") {
                s.addProbe(Probe{0, ProbeKind::Voltage, s.pinPositions(p).front(), {}});
                return true;
            }
        return false;
    });
    ui.window.runAction()->trigger();
    const auto* time = ui.window.findChild<QLabel*>("timeLabel");
    REQUIRE(showsWithin(90000, [&] { return time->text().contains(QLatin1String(until)); }));
    CHECK(ui.window.runner().isRunning());
    shot(ui.window, "longa-rodando.png");
    stopAndWait(ui);
    QTest::qWait(300);
}

TEST_CASE("After Parar the graph shows the probe, not other nets", "[editor]") {
    Ui ui;
    probedRun(ui, "t = 1,");
    const auto* wave = ui.window.findChild<WaveformView*>();
    REQUIRE(wave->traces().size() == 1);
    CHECK(wave->traces().front().name.startsWith("CH1"));
    CHECK(wave->xData().front() < 0.01);
    CHECK(wave->xData().back() > 1.0);
}

// Takes 75 s of the clock on the wall, so only when asked for: "[long]".
TEST_CASE("The live run goes past a minute and the graph shows its end", "[.][long]") {
    Ui ui;
    probedRun(ui, "1 min 15 s");
    const auto* time = ui.window.findChild<QLabel*>("timeLabel");
    INFO(time->text().toStdString());
    CHECK(time->text().contains(QStringLiteral("gráfico: últimos 1 min 00 s")));
    const auto* wave = ui.window.findChild<WaveformView*>();
    const auto& x = wave->xData();
    REQUIRE(x.size() > 2);
    CHECK(x.back() > 75.0);
    CHECK(std::fabs(x.back() - x.front() - 60.0) < 0.1);
    REQUIRE(wave->traces().size() == 1);
    CHECK(wave->traces().front().name.startsWith("CH1"));
    shot(ui.window, "longa-parada.png");
    shot(*ui.window.findChild<WaveformView*>()->window(), "longa-grafico.png");
}

TEST_CASE("Clock of an AVR: crystal, internal oscillator and divider, from the properties", "[editor][clock]") {
    Ui ui;
    ui.window.resize(1366, 768);
    ui.window.setSpiceMode(false);
    ui.window.openExample("crystal");
    ui.view->fitToView();
    const int chip = partNamed(ui, "U1"), led = partNamed(ui, "D1"), quartz = partNamed(ui, "Y1");
    const auto lit = [&] { return ui.view->litLeds().count(led) > 0; };
    const auto box = [&]() -> const BoxDefinition& { return *ui.window.document()->schematic().part(chip)->component->boxDefinition(); };
    const auto panel = [&](const char* name) { return ui.window.findChild<QWidget*>(name); };
    // It blinks twice a second.
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(6000, lit));
    REQUIRE(showsWithin(1500, [&] { return !lit(); }));
    CHECK(showsWithin(1500, lit));
    stopAndWait(ui);

    ui.view->setSelection({{ItemType::Part, chip}});
    QTest::qWait(100);
    auto* source = qobject_cast<QComboBox*>(panel("clockSource"));
    REQUIRE(source);
    CHECK(source->currentText().startsWith("Cristal de 8 MHz a 16 MHz"));
    CHECK(qobject_cast<QLineEdit*>(panel("lowFuse"))->text() == "0xFF");
    shot(ui.window, "clock-cristal.png");

    // The new chip: internal oscillator, divided by 8. PB6 is a pin again.
    auto* fuse = qobject_cast<QLineEdit*>(panel("lowFuse"));
    fuse->setText("62");
    emit fuse->editingFinished();
    QTest::qWait(100);
    CHECK(box().lowFuse == 0x62);
    CHECK(box().pins[8].name == "PB6");
    source = qobject_cast<QComboBox*>(panel("clockSource"));
    CHECK(source->currentText() == "Oscilador interno: 8 MHz");
    CHECK(qobject_cast<QCheckBox*>(panel("clockDivide"))->isChecked());
    shot(ui.window, "clock-interno.png");
    // Eight times slower than the program thinks... twice as slow without the divider.
    qobject_cast<QCheckBox*>(panel("clockDivide"))->setChecked(false);
    QTest::qWait(100);
    CHECK(box().lowFuse == 0xE2);

    // It is kept in the file, and can be undone.
    const QByteArray saved = SchematicFile::toJson(ui.window.document()->schematic());
    Schematic back;
    QString error;
    REQUIRE(SchematicFile::fromJson(saved, back, &error));
    CHECK(back.part(chip)->component->boxDefinition()->lowFuse == 0xE2);
    for (int i = 0; i < 2; ++i) ui.window.document()->undoStack()->undo();
    CHECK(box().lowFuse == 0xFF);
    CHECK(box().pins[8].name == "XTAL1");

    // Without the crystal it runs too, at the Clock field.
    ui.view->setSelection({{ItemType::Part, quartz}});
    ui.view->deleteSelection();
    ui.window.runAction()->trigger();
    REQUIRE(showsWithin(6000, lit));
    REQUIRE(showsWithin(1500, [&] { return !lit(); }));
    CHECK_FALSE(ui.view->noticeIsProblem());
    stopAndWait(ui);
    ui.view->setSelection({{ItemType::Part, chip}});
    QTest::qWait(100);
    shot(ui.window, "clock-sem-cristal.png");
}

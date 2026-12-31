// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
// Several sheets in one project: each on its own, or linked as one circuit.

#include "EditorDocument.h"
#include "Examples.h"
#include "MainWindow.h"
#include "PageBar.h"
#include "SchematicFile.h"
#include "SchematicPrint.h"
#include "SchematicView.h"
#include "SheetDialog.h"

#include "simc/core/Displays.h"
#include "simc/core/Netlist.h"
#include "simc/core/ComponentFactory.h"
#include "simc/pcb/BoardSync.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUndoStack>

#include <poppler-qt6.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <clocale>

using namespace simc;
using namespace simc::ui;
using Catch::Approx;
using C = SchematicView::Command;

int main(int argc, char** argv) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    // Libraries and settings go to a throwaway folder, never to the real home.
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + "/share").toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    QApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    return Catch::Session().run(argc, argv);
}

namespace {

void part(Schematic& s, const char* kind, const char* ref, int x, int y, const char* key = nullptr, double value = 0) {
    auto c = ComponentFactory::create(kind, ref);
    REQUIRE(c);
    if (key) c->setParameter(key, value);
    s.addPart(std::move(c), Placement{{x, y}, 0, false});
}

// The supply on one sheet and a divider by two on another; the label VIN is
// on both. Returns the slot of the second sheet.
int twoSheets(Schematic& s) {
    s = Schematic();
    part(s, "vdc", "V1", 0, 0, "dc", 10); // pins at y -4 and 4
    part(s, "ground", "GND1", 0, 4);
    s.addWire({{0, -4}, {6, -4}});
    s.addLabel({6, -4}, "VIN");
    s.renamePage(0, "Fonte");
    const int slot = s.addPage("Divisor");
    const int x = Schematic::originX(slot);
    part(s, "resistor", "R1", x + 3, 0, "resistance", 1000); // pins at 0 and 6
    part(s, "resistor", "R2", x + 9, 0, "resistance", 1000);
    part(s, "ground", "GND2", x + 12, 0);
    s.addLabel({x, 0}, "VIN");
    s.addLabel({x + 6, 0}, "VOUT");
    return slot;
}

bool runDone(QSignalSpy& spy) { return spy.count() > 0 ? (spy.clear(), true) : spy.wait(20000) ? (spy.clear(), true) : false; }

template <class D>
void whenOpen(std::function<void(D*)> fn) {
    QTimer::singleShot(0, [fn] {
        auto* d = qobject_cast<D*>(QApplication::activeModalWidget());
        REQUIRE(d);
        fn(d);
        if (d->isVisible()) d->reject();
    });
}

// The LCD of the example goes to a sheet of its own: only the labels go
// from it to the chip.
int displayApart(Schematic& s) {
    s.renamePage(0, "Microcontrolador");
    const int slot = s.addPage("Display");
    const int split = s.partByReference("U1")->placement.pos.y + 16;
    std::set<ItemRef> below;
    for (const auto& p : s.parts())
        if (p.placement.pos.y > split) below.insert({ItemType::Part, p.id});
    for (const auto& l : s.labels())
        if (l.pos.y > split) below.insert({ItemType::Label, l.id});
    for (const auto& wire : s.wires())
        if (wire.points.front().y > split) below.insert({ItemType::Wire, wire.id});
    s.move(below, {Schematic::originX(slot), 0});
    return slot;
}

void settle() { for (int i = 0; i < 5; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 20); }

} // namespace

TEST_CASE("pages: each point is on one sheet", "[pages]") {
    for (int slot : {0, 1, 7})
        for (int dx : {-90000, -1, 0, 1, 90000}) CHECK(Schematic::slotOf(Schematic::originX(slot) + dx) == slot);
}

TEST_CASE("pages: linked sheets are one circuit by the labels, the others are not", "[pages]") {
    Schematic s;
    const int two = twoSheets(s);
    CHECK_FALSE(s.linked(0, two));
    auto nets = [&](const Schematic& sch) {
        auto b = sch.buildCircuit();
        Diagnostics d;
        const NetMap m = b.circuit->resolveNets(d);
        const auto *v = b.circuit->findByReference("V1"), *r = b.circuit->findByReference("R1");
        return std::pair(v ? m.netOf(v->pin(0)) : std::string("-"), r ? m.netOf(r->pin(0)) : std::string("-"));
    };
    auto [v, r] = nets(s);
    CHECK(v != r);
    CHECK(nets(s.linkedWith(0)).second == "-"); // alone: the other is not even there
    CHECK(nets(s.linkedWith(two)) == std::pair(std::string("-"), std::string("vin")));
    REQUIRE(s.setLinked(0, two, true));
    std::tie(v, r) = nets(s);
    CHECK(v == r);
    CHECK(v == "vin");
    // A third one joins both through any of them, and leaves alone.
    const int three = s.addPage("C");
    s.setLinked(two, three, true);
    CHECK(s.linked(0, three));
    s.setLinked(0, two, false);
    CHECK(s.linked(0, three));
    CHECK_FALSE(s.linked(two, three));
}

TEST_CASE("pages: moving, removing and keeping ids", "[pages]") {
    Schematic s;
    const int two = twoSheets(s);
    const int r1 = s.partByReference("R1")->id;
    CHECK(s.sheet(two).place == 2);
    CHECK(s.sheet(two).total == 2);
    CHECK(s.only({two}).sheet().place == 2);
    CHECK(s.only({two}).part(r1));
    CHECK(s.only({two}).parts().size() == 3);
    CHECK(s.movePage(1, 0));
    CHECK(s.sheet(two).place == 1);
    CHECK(s.removePage(two));
    CHECK(s.parts().size() == 2);
    CHECK(s.labels().size() == 1);
    CHECK(s.sheet().total == 1);
    CHECK_FALSE(s.removePage(0)); // the last one
    // The free place is used again.
    CHECK(s.addPage("x") == two);
}

TEST_CASE("pages: kept in the file; one sheet is saved as before", "[pages]") {
    Schematic s, back;
    const int two = twoSheets(s);
    DrawingSheet sheet = SheetDialog::suggested(s.only({two}), "Divisor");
    sheet.paper = DrawingSheet::Paper::A3;
    s.setSheet(sheet, two);
    s.setLinked(0, two, true);
    REQUIRE(SchematicFile::fromJson(SchematicFile::toJson(s), back, nullptr));
    CHECK(back.pages() == s.pages());
    CHECK(back.linked(0, two));
    CHECK(back.only({two}).parts().size() == 3);
    CHECK_FALSE(back.sheet(0).shown);
    CHECK_FALSE(SchematicFile::toJson(Examples::rc()).contains("folhas"));
    // Repeated or absurd sheets do not break anything.
    REQUIRE(SchematicFile::fromJson(R"({"formato":"simcircuito-esquema","versao":1,"folhas":[{"area":-5},{"area":0,"nome":"b"},3]})", back, nullptr) ==
            SchematicFile::fromJson(R"({"formato":"simcircuito-esquema","versao":1})", back, nullptr));
}

TEST_CASE("pages: the board has the parts of all, near each other", "[pages][board]") {
    Schematic s;
    const int two = twoSheets(s);
    pcb::Board b;
    pcb::syncBoard(b, s, {});
    REQUIRE(b.partByReference("R1"));
    const auto net = [&](const char* ref, const char* pad) { return b.partByReference(ref)->padNet.at(pad); };
    const std::string alone = net("R1", "1");
    CHECK(alone.find("vin") == 0);
    CHECK(alone != "vin"); // the name belongs to the other sheet
    s.setLinked(0, two, true);
    pcb::syncBoard(b, s, {});
    CHECK(net("R1", "1") == "vin");
    CHECK(net("R1", "2") == net("R2", "1"));
    const auto *r1 = b.partByReference("R1"), *r2 = b.partByReference("R2");
    CHECK(std::abs(r1->pos.x) < pcb::mm(1000));
    CHECK(std::abs(r1->pos.x - r2->pos.x) < pcb::mm(1000));
}

TEST_CASE("pages: made, linked, changed and removed in the window", "[pages][window]") {
    MainWindow w;
    w.resize(1366, 740);
    w.show();
    REQUIRE(QTest::qWaitForWindowExposed(&w));
    w.openExample("rc");
    settle();
    auto* doc = w.document();
    auto* view = w.schematicView();
    auto* bar = w.findChild<PageBar*>();
    auto* tabs = w.findChild<QTabBar*>("pageTabs");
    auto* link = w.findChild<QToolButton*>("linkPages");
    REQUIRE(bar);
    REQUIRE(tabs->count() == 1);
    CHECK_FALSE(link->isVisible());
    const std::size_t parts = doc->schematic().parts().size();

    QTest::mouseClick(w.findChild<QToolButton*>("newPage"), Qt::LeftButton);
    settle();
    REQUIRE(tabs->count() == 2);
    CHECK(tabs->currentIndex() == 1);
    CHECK(tabs->tabText(1) == "Folha 2");
    CHECK(link->isVisible());
    CHECK(doc->pageDrawing().empty());
    CHECK(doc->schematic().parts().size() == parts);
    const int two = doc->page();

    // What is drawn here stays here.
    view->startPlacing("resistor");
    const QPoint middle = view->rect().center();
    QTest::mouseMove(view, middle);
    QTest::mouseClick(view, Qt::LeftButton, {}, middle);
    QTest::keyClick(view, Qt::Key_Escape);
    REQUIRE(doc->pageDrawing().parts().size() == 1);
    CHECK(doc->pageDrawing().parts().front().component->reference() == "R2"); // names go on through the sheets
    view->action(C::SelectAll)->trigger();
    CHECK(view->selection().size() == 1);

    // Back to the first; an item of another sheet brings it to the front.
    tabs->setCurrentIndex(0);
    CHECK(doc->page() == 0);
    CHECK(view->selection().empty());
    const int r2 = doc->schematic().partByReference("R2")->id;
    view->setSelection({{ItemType::Part, r2}});
    CHECK(doc->page() == two);
    CHECK(tabs->currentIndex() == 1);
    CHECK(view->selection().size() == 1);

    // Copied to another sheet: in front of the user.
    view->action(C::Copy)->trigger();
    tabs->setCurrentIndex(0);
    view->action(C::Paste)->trigger();
    CHECK(doc->page() == 0);
    CHECK(doc->pageDrawing().parts().size() == parts + 1);
    // Undoing goes to where the change was.
    tabs->setCurrentIndex(1);
    doc->undoStack()->undo();
    CHECK(doc->page() == 0);
    CHECK(doc->pageDrawing().parts().size() == parts);

    // The button.
    auto choose = [&](const QString& text) {
        QMenu* menu = link->menu();
        emit menu->aboutToShow();
        for (QAction* a : menu->actions())
            if (a->text() == text) return a->trigger();
        FAIL("no entry");
    };
    choose("Folha 2");
    CHECK(doc->schematic().linked(0, two));
    CHECK_FALSE(tabs->tabIcon(1).isNull());
    choose("Folha 2");
    CHECK_FALSE(doc->schematic().linked(0, two));
    CHECK(tabs->tabIcon(1).isNull());

    // The same in the properties, by two clicks on the tab, with the name.
    bool seen = false;
    whenOpen<SheetDialog>([&](SheetDialog* d) {
        seen = true;
        CHECK_FALSE(d->findChild<QCheckBox*>("sheetShown")->isChecked()); // it has no frame: none is put
        d->findChild<QLineEdit*>("pageName")->setText("Filtro");
        d->findChild<QListWidget*>("pageLinks")->item(0)->setCheckState(Qt::Checked);
        QTest::mouseClick(d->findChild<QPushButton*>("primaryButton"), Qt::LeftButton);
    });
    QTest::mouseDClick(tabs, Qt::LeftButton, {}, tabs->tabRect(0).center());
    CHECK(seen);
    CHECK(tabs->tabText(0) == "Filtro");
    CHECK(doc->schematic().linked(0, two));
    CHECK_FALSE(doc->pageDrawing().sheet().shown);
    doc->undoStack()->undo();
    CHECK(tabs->tabText(0) == "Folha 1");
    CHECK_FALSE(doc->schematic().linked(0, two));

    // Removed with what it has, and back.
    bar->removePage(two, false);
    CHECK(tabs->count() == 1);
    CHECK(doc->schematic().parts().size() == parts);
    doc->undoStack()->undo();
    CHECK(tabs->count() == 2);
    CHECK(doc->schematic().partByReference("R2"));
    // The step that made the sheet, undone while looking at it.
    tabs->setCurrentIndex(1);
    while (doc->undoStack()->canUndo()) doc->undoStack()->undo();
    CHECK(tabs->count() == 1);
    CHECK(doc->page() == 0);
    doc->undoStack()->redo();
    CHECK(doc->page() == two);
    doc->markSaved();
}

TEST_CASE("pages: F5 runs the sheet in front with the linked ones", "[pages][window]") {
    MainWindow w;
    w.resize(1366, 740);
    w.show();
    REQUIRE(QTest::qWaitForWindowExposed(&w));
    auto* doc = w.document();
    Schematic s;
    const int two = twoSheets(s);
    const int probe = s.addProbe(Probe{0, ProbeKind::Voltage, {Schematic::originX(two) + 6, 0}, {}});
    s.setLinked(0, two, true);
    doc->reset(s);
    w.setSpiceMode(true);
    QSignalSpy finished(const_cast<SimulationRunner*>(&w.runner()), &SimulationRunner::finished);
    auto volts = [&](const char* net) {
        const auto r = w.lastResult();
        const SimVector* v = r && r->ok() ? r->voltage(net) : nullptr;
        return v && !v->real.empty() ? v->real.back() : -1.0;
    };
    w.runAction()->trigger();
    REQUIRE(runDone(finished));
    settle();
    CHECK(volts("VOUT") == Approx(5).epsilon(1e-3));
    CHECK(volts("VIN") == Approx(10).epsilon(1e-3));
    CHECK(probe > 0);

    // Apart: the supply alone, without the divider.
    doc->edit("x", [&](Schematic& a) { return a.setLinked(0, two, false); });
    doc->setPage(0);
    finished.clear();
    w.runAction()->trigger();
    REQUIRE(runDone(finished));
    settle();
    CHECK(volts("VIN") == Approx(10).epsilon(1e-3));
    CHECK(volts("VOUT") == -1.0);

    // Interactive: the sheets can be looked at, not changed.
    doc->edit("x", [&](Schematic& a) { return a.setLinked(0, two, true); });
    w.setSpiceMode(false);
    finished.clear();
    w.runAction()->trigger();
    settle();
    CHECK_FALSE(w.findChild<QToolButton*>("newPage")->isEnabled());
    CHECK_FALSE(w.findChild<QToolButton*>("linkPages")->isEnabled());
    w.findChild<QTabBar*>("pageTabs")->setCurrentIndex(1);
    CHECK(doc->page() == two);
    CHECK(doc->pageInCircuit());
    w.stopAction()->trigger();
    runDone(finished);
    settle();
    CHECK(w.findChild<QToolButton*>("newPage")->isEnabled());
    doc->markSaved();
}

TEST_CASE("pages: one PDF with every sheet on its paper", "[pages]") {
    QTemporaryDir folder;
    Schematic s;
    const int two = twoSheets(s);
    DrawingSheet a = SheetDialog::suggested(s.only({0}), "Fonte de teste"), b = SheetDialog::suggested(s.only({two}), "Divisor de teste");
    b.paper = DrawingSheet::Paper::A3;
    b.landscape = false;
    s.setSheet(a, 0);
    s.setSheet(b, two);
    CHECK(SchematicView::outOfSheet(s.only({0})).isEmpty());
    const QString path = folder.filePath("x.pdf");
    REQUIRE(SchematicPrint::pdf(s, std::nullopt, true, "x", path, nullptr));
    const auto pdf = Poppler::Document::load(path);
    REQUIRE(pdf);
    REQUIRE(pdf->numPages() == 2);
    const QString one = pdf->page(0)->text(QRectF()), other = pdf->page(1)->text(QRectF());
    CHECK((one.contains("Fonte de teste") && one.contains("1/2") && one.contains("V1") && !one.contains("R1")));
    CHECK((other.contains("Divisor de teste") && other.contains("2/2") && other.contains("R1") && !other.contains("V1")));
    CHECK(pdf->page(0)->pageSizeF().width() * 25.4 / 72 == Approx(297).margin(0.5));
    CHECK(pdf->page(1)->pageSizeF().width() * 25.4 / 72 == Approx(297).margin(0.5)); // A3 standing
    CHECK(pdf->page(1)->pageSizeF().height() * 25.4 / 72 == Approx(420).margin(0.5));

    PrintDialog dialog(s, two);
    CHECK_FALSE(dialog.paper());
    CHECK(dialog.chosen().pages().size() == 2);
    dialog.findChild<QComboBox*>("printPages")->setCurrentIndex(1);
    CHECK(dialog.chosen().pages().size() == 1);
    CHECK(dialog.chosen().sheet().title == "Divisor de teste");
    REQUIRE(SchematicPrint::pdf(dialog.chosen(), DrawingSheet::Paper::A4, true, "x", path, nullptr));
    CHECK(Poppler::Document::load(path)->numPages() == 1);
}

TEST_CASE("pages: exported from the window, with a frame for the sheet that has none", "[pages][window]") {
    QTemporaryDir folder;
    MainWindow w;
    w.show();
    Schematic s;
    const int two = twoSheets(s);
    s.addPage("Vazia");
    DrawingSheet a = SheetDialog::suggested(s.only({0}), "Fonte de teste");
    a.company = "Oficina";
    s.setSheet(a, 0);
    w.document()->reset(s);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    whenOpen<PrintDialog>([&](PrintDialog* d) {
        whenOpen<QFileDialog>([&](QFileDialog* f) {
            f->selectFile(folder.filePath("x.pdf"));
            f->findChild<QLineEdit*>()->setText(folder.filePath("x.pdf"));
            QTest::keyClick(f->findChild<QLineEdit*>(), Qt::Key_Return);
        });
        QTest::mouseClick(d->findChild<QPushButton*>("primaryButton"), Qt::LeftButton);
    });
    w.findChild<QAction*>("exportSchematic")->trigger();
    const auto pdf = Poppler::Document::load(folder.filePath("x.pdf"));
    REQUIRE(pdf->numPages() == 2); // without the empty one
    const QString other = pdf->page(1)->text(QRectF());
    CHECK((other.contains("Divisor") && other.contains("Oficina") && other.contains("2/2")));
    CHECK_FALSE(w.document()->schematic().sheet(two).shown); // the project stays as it was
    w.document()->markSaved();
}

TEST_CASE("pages: a chip on one sheet writes on the display of another, live", "[pages][window]") {
    MainWindow w;
    w.show();
    w.openExample("lcd-16");
    settle();
    auto* doc = w.document();
    int two = 0;
    doc->edit("x", [&](Schematic& s) {
        two = displayApart(s);
        return s.setLinked(0, two, true);
    });
    doc->setPage(0);
    const int lcd = doc->schematic().partByReference("LCD1")->id;
    REQUIRE(doc->schematic().only({two}).part(lcd));
    w.runAction()->trigger();
    doc->setPage(two); // looked at while it runs
    auto shows = [&] {
        const auto& all = w.schematicView()->displays();
        const auto it = all.find(lcd);
        return it != all.end() && !it->second.text.empty() && it->second.text[0].find("16 pinos") == 0;
    };
    CHECK(QTest::qWaitFor(shows, 20000));
    if (!qEnvironmentVariableIsEmpty("SIMC_SHOTS")) w.grab().save(qEnvironmentVariable("SIMC_SHOTS") + "/folhas-rodando.png");
    w.stopAction()->trigger();
    settle();
    doc->markSaved();
}

// SIMC_SHOTS=folder: pictures to look at.
TEST_CASE("pages: pictures", "[.shots]") {
    const QString dir = qEnvironmentVariable("SIMC_SHOTS");
    REQUIRE_FALSE(dir.isEmpty());
    MainWindow w;
    w.resize(1366, 740);
    w.show();
    REQUIRE(QTest::qWaitForWindowExposed(&w));
    Schematic s = Examples::lcdAllPins("");
    const int two = displayApart(s), three = s.addPage("Rascunho");
    s.setLinked(0, two, true);
    for (int slot : {0, two}) {
        DrawingSheet sheet = SheetDialog::suggested(s.only({slot}), slot ? "Display LCD 16x2" : "Microcontrolador ATmega328P");
        sheet.company = "Oficina Exemplo";
        s.setSheet(sheet, slot);
    }
    CHECK(three > 0);
    w.document()->reset(s);
    w.document()->setPage(two);
    settle();
    w.schematicView()->fitToView();
    QTest::qWait(100);
    w.grab().save(dir + "/folhas-editor.png");
    auto* menu = w.findChild<QToolButton*>("linkPages")->menu();
    emit menu->aboutToShow();
    menu->ensurePolished();
    menu->adjustSize();
    menu->grab().save(dir + "/folhas-menu.png");
    SheetDialog props(w.document()->pageDrawing(), "x", &w);
    props.setPages(s, two);
    props.show();
    QTest::qWait(50);
    props.grab().save(dir + "/folhas-propriedades.png");
    PrintDialog print(s.only({0, two}), two, &w);
    print.show();
    QTest::qWait(50);
    print.grab().save(dir + "/folhas-pdf.png");
    REQUIRE(SchematicPrint::pdf(s.only({0, two}), std::nullopt, true, "x", dir + "/folhas.pdf", nullptr));
    w.document()->markSaved();
}

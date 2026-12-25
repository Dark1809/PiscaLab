// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Several circuits open in one window, each in its tab, and circuits copied
// from one to another.

#include "AnalysisPanel.h"
#include "EditorDocument.h"
#include "Examples.h"
#include "MainWindow.h"
#include "PropertiesPanel.h"
#include "SchematicFile.h"
#include "SchematicView.h"
#include "Theme.h"

#include "simc/core/ComponentFactory.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QUndoView>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <clocale>

using namespace simc;
using namespace simc::ui;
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

Schematic oneResistor(const char* name, double ohms = 1000) {
    Schematic s;
    auto r = ComponentFactory::create("resistor", name);
    r->setParameter("resistance", ohms);
    s.addPart(std::move(r), {{0, 0}});
    return s;
}

// Two saved circuits, "a" (R1) and "b" (the RC circuit), open in tabs.
struct Two {
    QTemporaryDir folder;
    MainWindow w;
    QString a = folder.filePath("a.simc"), b = folder.filePath("b.simc");
    Two() {
        REQUIRE(SchematicFile::save(oneResistor("R1"), a, nullptr));
        REQUIRE(SchematicFile::save(Examples::rc(), b, nullptr));
        w.resize(1366, 768);
        w.showStartPage();
        w.show();
        REQUIRE(QTest::qWaitForWindowExposed(&w));
        REQUIRE(w.circuitCount() == 0);
        REQUIRE(w.openFile(a));
        REQUIRE(w.openFile(b));
        settle();
    }
    static void settle() {
        for (int i = 0; i < 5; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    void run(C c) { w.schematicView()->action(c)->trigger(); }
    void copyAll() {
        run(C::SelectAll);
        run(C::Copy);
    }
};

// Presses a button of the next message box; `text` gets what it said.
void answer(QMessageBox::StandardButton button, QString* text = nullptr) {
    auto* timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, timer, [timer, button, text] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box) return;
        if (text) *text = box->text();
        timer->deleteLater();
        timer->stop();
        box->button(button)->click();
    });
    timer->start(10);
}

} // namespace

TEST_CASE("Each project opens in its own tab, with its own history, view and analysis", "[tabs]") {
    Two t;
    MainWindow& w = t.w;
    QTabBar* tabs = w.circuitTabs();
    REQUIRE(w.circuitCount() == 2);
    REQUIRE(tabs->count() == 3); // the first one is the start screen
    CHECK(tabs->tabText(1) == "a");
    CHECK(tabs->tabText(2) == "b");
    CHECK(tabs->currentIndex() == 2);
    CHECK(w.document()->filePath() == t.b);

    // The same file again goes to its tab.
    REQUIRE(w.openFile(t.a));
    CHECK(w.circuitCount() == 2);
    CHECK(tabs->currentIndex() == 1);

    EditorDocument* a = w.document();
    w.analysisPanel()->setTransient(2.0, 500);
    w.schematicView()->setViewport({{50, 60}, 2.0, false});
    a->edit("x", [](Schematic& s) { s.addLabel({20, 20}, "x"); return true; });
    CHECK(tabs->tabText(1).contains(QStringLiteral("●")));

    tabs->setCurrentIndex(2); // as a click does
    CHECK(w.document() != a);
    CHECK(w.document()->schematic().parts().size() == Examples::rc().parts().size());
    CHECK_FALSE(w.document()->isModified());
    CHECK_FALSE(w.schematicView()->action(C::Undo)->isEnabled());
    CHECK(w.findChild<QUndoView*>()->stack() == w.document()->undoStack());
    CHECK(w.analysisPanel()->state().tranStop != Catch::Approx(2.0));

    tabs->setCurrentIndex(1);
    CHECK(w.document() == a);
    CHECK(w.analysisPanel()->state().tranStop == Catch::Approx(2.0));
    CHECK(w.schematicView()->viewport().zoom == 2.0);
    CHECK(w.schematicView()->viewport().offset == QPointF(50, 60));
    REQUIRE(w.schematicView()->action(C::Undo)->isEnabled());
    t.run(C::Undo);
    CHECK(a->schematic().labels().empty());
    CHECK_FALSE(tabs->tabText(1).contains(QStringLiteral("●")));

    // The start screen keeps the circuits open.
    tabs->setCurrentIndex(0);
    CHECK(w.onStartPage());
    CHECK(tabs->isVisible());
    CHECK(w.circuitCount() == 2);
    tabs->setCurrentIndex(2);
    CHECK_FALSE(w.onStartPage());
    CHECK(w.document()->filePath() == t.b);
}

TEST_CASE("A circuit is copied to another project: names, wires, labels and probes", "[tabs][paste]") {
    Two t;
    MainWindow& w = t.w;
    // In b: the RC circuit with a label and both kinds of probe.
    w.document()->edit("x", [](Schematic& s) {
        const Part* r = s.partByReference("R1");
        REQUIRE(r);
        s.addLabel(s.pinPositions(*r).front(), "entrada");
        s.addProbe({0, ProbeKind::Current, r->placement.pos, "R1"});
        s.addProbe({0, ProbeKind::Voltage, s.pinPositions(*r).front(), {}});
        return true;
    });
    const Schematic source = w.document()->schematic();
    t.copyAll();
    QSignalSpy hint(w.schematicView(), &SchematicView::hintChanged);
    w.activateCircuit(0);
    t.run(C::Paste);
    const Schematic& s = w.document()->schematic();
    REQUIRE(s.parts().size() == source.parts().size() + 1);
    CHECK(s.wires().size() == source.wires().size());
    CHECK(s.labels().size() == source.labels().size());
    // R1 was taken here; the other names stay.
    const Part* r2 = s.partByReference("R2");
    REQUIRE(r2);
    for (const auto& p : source.parts()) CHECK(s.partByReference(p.component->reference()));
    CHECK(r2->component->parameter("resistance") == source.partByReference("R1")->component->parameter("resistance"));
    // The current probe follows the resistor that came along.
    bool current = false;
    for (const auto& p : s.probes())
        if (p.kind == ProbeKind::Current) current = p.partReference == "R2";
    CHECK(current);
    // It lands beside what was there, connected to nothing of it, in sight.
    const auto net = s.connectivity();
    const Part* r1 = s.partByReference("R1");
    for (int pin : {0, 1})
        CHECK(std::count(net.unconnectedPins.begin(), net.unconnectedPins.end(), std::pair{r1->id, pin}) == 1);
    CHECK(net.unconnectedPins.size() == source.connectivity().unconnectedPins.size() + 2);
    for (const auto& p : s.parts())
        CHECK(w.schematicView()->rect().contains(w.schematicView()->toScreen(p.placement.pos).toPoint()));
    // Everything pasted is selected, to be dragged; one step undoes it.
    CHECK(w.schematicView()->selection().size() ==
          source.parts().size() + source.wires().size() + source.labels().size() + source.probes().size());
    CHECK_FALSE(hint.isEmpty());

    // Again: the label is already here, and that is said.
    t.run(C::Paste);
    CHECK(hint.last().first().toString().contains("entrada"));
    CHECK(s.parts().size() == 2 * source.parts().size() + 1);
    t.run(C::Undo);
    t.run(C::Undo);
    CHECK(s.parts().size() == 1);
    // The project it came from did not change.
    w.activateCircuit(1);
    CHECK(w.document()->schematic().parts().size() == source.parts().size());

    // Another window of the program takes it too.
    MainWindow other;
    other.document()->reset(Schematic());
    other.schematicView()->paste();
    CHECK(other.document()->schematic().parts().size() == source.parts().size());
    CHECK(other.document()->schematic().partByReference("R1"));
    // Something else in the clipboard is left alone.
    QApplication::clipboard()->setText("R1 1k");
    other.schematicView()->paste();
    CHECK(other.document()->schematic().parts().size() == source.parts().size());
}

TEST_CASE("Pasting in the same circuit goes further away each time", "[tabs][paste]") {
    Two t;
    t.w.activateCircuit(0);
    t.copyAll();
    t.run(C::Paste);
    t.run(C::Paste);
    const auto& parts = t.w.document()->schematic().parts();
    REQUIRE(parts.size() == 3);
    CHECK(parts[1].placement.pos == GridPoint{4, 4});
    CHECK(parts[2].placement.pos == GridPoint{8, 8});
    t.run(C::Copy); // the last one: a new copy starts over
    t.run(C::Paste);
    CHECK(parts.back().placement.pos == GridPoint{12, 12});
}

TEST_CASE("A value being typed stays in its own circuit when the tab changes", "[tabs]") {
    Two t;
    MainWindow& w = t.w;
    w.activateCircuit(0);
    EditorDocument* a = w.document();
    w.schematicView()->setSelection({ItemRef{ItemType::Part, a->schematic().parts().front().id}});
    Two::settle();
    QLineEdit* name = nullptr;
    for (auto* e : w.findChild<PropertiesPanel*>()->findChildren<QLineEdit*>())
        if (e->text() == "R1") name = e;
    REQUIRE(name);
    w.activateWindow();
    name->setFocus();
    REQUIRE(QApplication::focusWidget() == name);
    name->setText("R_carga");
    w.circuitTabs()->setCurrentIndex(2);
    Two::settle();
    CHECK(a->schematic().partByReference("R_carga"));
    CHECK_FALSE(w.document()->schematic().partByReference("R_carga"));
    CHECK_FALSE(w.document()->isModified());
}

TEST_CASE("Closing tabs: asks about that circuit, and the last one leads to the start screen", "[tabs]") {
    Two t;
    MainWindow& w = t.w;
    const auto closeTab = [&](int tab) {
        qobject_cast<QToolButton*>(w.circuitTabs()->tabButton(tab, QTabBar::RightSide))->click();
        Two::settle();
    };
    w.activateCircuit(0);
    w.document()->edit("x", [](Schematic& s) { s.addLabel({20, 20}, "x"); return true; });
    w.activateCircuit(1);
    // Cancel keeps it, and shows which one it was.
    QString text;
    answer(QMessageBox::Cancel, &text);
    closeTab(1);
    CHECK(text.contains(" a "));
    CHECK(w.circuitCount() == 2);
    CHECK(w.currentCircuit() == 0);
    // The window does not close over it either.
    answer(QMessageBox::Cancel);
    CHECK_FALSE(w.close());
    CHECK(w.isVisible());
    // A saved one behind goes without questions, and the one in front stays.
    closeTab(2);
    CHECK(w.circuitCount() == 1);
    CHECK(w.document()->filePath() == t.a);
    answer(QMessageBox::Save);
    closeTab(1);
    CHECK(w.circuitCount() == 0);
    CHECK(w.onStartPage());
    CHECK_FALSE(w.circuitTabs()->isVisible());
    Schematic saved;
    REQUIRE(SchematicFile::load(saved, t.a, nullptr));
    CHECK(saved.labels().size() == 1);
    // And the program goes on.
    w.openExample("rc");
    CHECK(w.circuitCount() == 1);
    CHECK_FALSE(w.onStartPage());
}

TEST_CASE("Changing tab stops the simulation and takes its results away", "[tabs]") {
    Two t;
    MainWindow& w = t.w;
    w.setSpiceMode(true);
    QSignalSpy done(&w.runner(), &SimulationRunner::finished);
    w.runAction()->trigger();
    w.activateCircuit(0); // while it runs, or just after
    REQUIRE((done.count() > 0 || done.wait(30000)));
    Two::settle();
    CHECK_FALSE(w.lastResult());
    CHECK_FALSE(w.isSimulating());
    CHECK_FALSE(w.schematicView()->plotPicking());
    w.activateCircuit(1);
    done.clear();
    w.runAction()->trigger();
    REQUIRE((done.count() > 0 || done.wait(30000)));
    Two::settle();
    CHECK(w.lastResult());
    w.activateCircuit(0);
    CHECK_FALSE(w.lastResult());
    w.setSpiceMode(false);
}

TEST_CASE("Many tabs scroll instead of widening the window; a new theme keeps them", "[tabs][theme]") {
    auto* w = new MainWindow;
    w->setAttribute(Qt::WA_DeleteOnClose);
    w->resize(1024, 600);
    w->show();
    REQUIRE(QTest::qWaitForWindowExposed(w));
    for (int i = 0; i < 12; ++i) {
        w->openExample("rc");
        w->document()->edit("x", [i](Schematic& s) { s.addLabel({20 + i, 20}, "x"); return true; });
    }
    Two::settle();
    CHECK(w->circuitCount() == 12);
    CHECK(w->size() == QSize(1024, 600));
    auto* more = w->findChild<QToolButton*>("newTab");
    CHECK(more->isVisible());
    CHECK(more->mapTo(w, QPoint(more->width(), 0)).x() <= w->width());
    CHECK(w->circuitTabs()->width() > 700);

    w->activateCircuit(3);
    EditorDocument* fourth = w->document();
    QPointer<MainWindow> old = w;
    w->chooseTheme(QStringLiteral("claro"));
    REQUIRE(QTest::qWaitFor([&] { return old.isNull(); }, 3000));
    MainWindow* next = nullptr;
    for (QWidget* top : QApplication::topLevelWidgets())
        if (auto* m = qobject_cast<MainWindow*>(top); m && m->isVisible()) next = m;
    REQUIRE(next);
    CHECK(next->circuitCount() == 12);
    CHECK(next->currentCircuit() == 3);
    CHECK(next->document() == fourth);
    CHECK(fourth->isModified());
    CHECK(next->circuitTabs()->count() == 13);
    delete next;
    Theme::setCurrent(QStringLiteral("escuro"));
}

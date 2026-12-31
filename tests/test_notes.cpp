// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Rectangles and texts that explain the drawing: placed, moved, resized and
// printed without ever touching the circuit.

#include "EditorDocument.h"
#include "Examples.h"
#include "MainWindow.h"
#include "NotePainter.h"
#include "SchematicFile.h"
#include "SchematicPrint.h"
#include "SchematicView.h"
#include "SheetDialog.h"
#include "Theme.h"

#include "simc/core/Netlist.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFontDatabase>
#include <QInputDialog>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUndoStack>

#include <poppler-qt6.h>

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

Note box(int x, int y, int w, int h, const char* title = "") {
    Note n;
    n.x = x;
    n.y = y;
    n.width = w;
    n.height = h;
    n.text = title;
    return n;
}

Note text(int x, int y, const char* what) {
    Note n;
    n.kind = Note::Kind::Text;
    n.x = x;
    n.y = y;
    n.text = what;
    return n;
}

struct Canvas {
    EditorDocument doc;
    SchematicView view{&doc};
    Canvas() {
        view.resize(900, 700);
        view.setViewport({QPointF(300, 300), 1.0, false});
        view.show();
        REQUIRE(QTest::qWaitForWindowExposed(&view));
    }
    QPoint at(int x, int y) const { return view.toScreen({x, y}).toPoint(); }
    void drag(QPoint from, QPoint to) {
        QTest::mouseMove(&view, from);
        QTest::mousePress(&view, Qt::LeftButton, {}, from);
        QTest::mouseMove(&view, (from + to) / 2);
        QTest::mouseMove(&view, to);
        QTest::mouseRelease(&view, Qt::LeftButton, {}, to);
    }
    const Note& only() const {
        REQUIRE(doc.schematic().notes().size() == 1);
        return doc.schematic().notes().front();
    }
};

void answer(const QString& what) {
    QTimer::singleShot(0, [what] {
        auto* d = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        REQUIRE(d);
        if (auto* many = d->findChild<QPlainTextEdit*>()) many->setPlainText(what);
        else d->setTextValue(what);
        d->accept();
    });
}

} // namespace

TEST_CASE("notes: the netlist and the connections are the same with and without them", "[notes]") {
    for (const Schematic& plain : {Examples::rc(), Examples::counter()}) {
        Schematic s = plain;
        s.addNote(box(-20, -20, 60, 60, "Tudo"));
        s.addNote(text(0, 0, "R1 = 1 MEG\n.end\nV1 0 1 5")); // over the parts, and looking like SPICE
        const auto a = plain.connectivity(), b = s.connectivity();
        CHECK(a.pinGroup == b.pinGroup);
        CHECK(a.junctions == b.junctions);
        CHECK(a.unconnectedPins == b.unconnectedPins);
        auto listing = [](const Schematic& sch) {
            auto built = sch.buildCircuit();
            Diagnostics d;
            return NetlistGenerator::generate(*built.circuit, OpAnalysis{}, d).text();
        };
        CHECK(listing(plain) == listing(s));
    }
}

TEST_CASE("notes: kept in the file", "[notes]") {
    Schematic s;
    Note a = box(-3, 4, 20, 10, "Alimentação");
    a.color = Note::Color::Red;
    a.line = Note::Line::Dotted;
    a.thickness = 3;
    a.filled = a.bold = true;
    a.size = 30;
    Note b = text(1, 2, "duas\nlinhas");
    b.rotation = 3;
    b.color = Note::Color::Ink;
    s.addNote(a);
    s.addNote(b);
    Schematic back;
    REQUIRE(SchematicFile::fromJson(SchematicFile::toJson(s), back, nullptr));
    CHECK(back.notes() == s.notes());
    CHECK_FALSE(SchematicFile::toJson(Examples::rc()).contains("anotacoes"));
    // Strange values do not break anything.
    QByteArray json = SchematicFile::toJson(s);
    json.replace("\"vermelho\"", "\"???\"").replace("\"espessura\": 3", "\"espessura\": 900").replace("\"letra\": 30", "\"letra\": -4");
    REQUIRE(SchematicFile::fromJson(json, back, nullptr));
    CHECK(back.notes()[0].thickness == 4);
    CHECK(back.notes()[0].size == Note::kMinSize);
}

TEST_CASE("notes: a rectangle is dragged, moved, resized and undone", "[notes][editor]") {
    Canvas c;
    c.view.action(C::Box)->trigger();
    c.drag(c.at(2, 3), c.at(22, 13));
    CHECK((c.only().x == 2 && c.only().y == 3 && c.only().width == 20 && c.only().height == 10));
    CHECK(c.view.tool() == SchematicView::Tool::Select);
    CHECK(c.view.selection().size() == 1);

    c.drag(c.at(10, 8), c.at(15, 6)); // selected: by the inside
    CHECK((c.only().x == 7 && c.only().y == 1));
    c.view.setSelection({});
    c.drag(c.at(12, 1), c.at(12, 3)); // not selected: by its line
    CHECK((c.only().x == 7 && c.only().y == 3 && c.only().width == 20));

    c.drag(c.at(27, 13), c.at(30, 20)); // the bottom right corner
    CHECK((c.only().x == 7 && c.only().y == 3 && c.only().width == 23 && c.only().height == 17));
    c.drag(c.at(7, 3), c.at(5, 2)); // the top left one
    CHECK((c.only().x == 5 && c.only().y == 2 && c.only().width == 25 && c.only().height == 18));
    c.drag(c.at(30, 11), c.at(-9, 11)); // a side never crosses the other
    CHECK((c.only().x == 5 && c.only().width == 1 && c.only().height == 18));
    for (int i = 0; i < 5; ++i) c.doc.undoStack()->undo();
    CHECK((c.only().x == 2 && c.only().width == 20));
    c.doc.undoStack()->undo();
    CHECK(c.doc.schematic().notes().empty());

    // Two clicks do the same as dragging, and Esc gives up.
    c.view.action(C::Box)->trigger();
    QTest::mouseClick(&c.view, Qt::LeftButton, {}, c.at(0, 0));
    QTest::keyClick(&c.view, Qt::Key_Escape);
    CHECK(c.view.tool() == SchematicView::Tool::Box);
    QTest::mouseClick(&c.view, Qt::LeftButton, {}, c.at(9, 9));
    QTest::mouseMove(&c.view, c.at(4, 4));
    QTest::mouseClick(&c.view, Qt::LeftButton, {}, c.at(4, 4));
    CHECK((c.only().x == 4 && c.only().y == 4 && c.only().width == 5));
}

TEST_CASE("notes: a circuit inside a rectangle can still be worked on", "[notes][editor]") {
    Canvas c;
    Schematic s = Examples::rc();
    const auto* r1 = s.partByReference("R1");
    REQUIRE(r1);
    const GridPoint at = r1->placement.pos;
    const int id = r1->id;
    s.addNote(box(-20, -30, 60, 60, "RC"));
    c.doc.reset(s);
    QTest::mouseClick(&c.view, Qt::LeftButton, {}, c.at(at.x, at.y));
    CHECK(c.view.selection() == std::set<ItemRef>{{ItemType::Part, id}});
    // Empty room inside: a selection box starts, the rectangle stays.
    c.view.setSelection({});
    c.drag(c.at(at.x - 6, at.y - 4), c.at(at.x + 6, at.y + 4));
    CHECK(c.view.selection().count({ItemType::Part, id}));
    CHECK(c.doc.schematic().notes().front().x == -20);
}

TEST_CASE("notes: a text is written anywhere, moved, turned and changed", "[notes][editor]") {
    Canvas c;
    c.view.action(C::Text)->trigger();
    answer("Entrada\n5 V");
    QTest::mouseClick(&c.view, Qt::LeftButton, {}, c.at(6, 6));
    CHECK(c.only().text == "Entrada\n5 V");
    CHECK((c.only().x == 6 && c.only().y == 6));
    c.drag(c.at(7, 7), c.at(17, 9));
    CHECK((c.only().x == 16 && c.only().y == 8));
    const QRectF lying = NotePainter::box(c.only(), c.view.font());
    c.view.action(C::Rotate)->trigger();
    const QRectF standing = NotePainter::box(c.only(), c.view.font());
    CHECK(standing.width() == Catch::Approx(lying.height()));
    CHECK(c.view.changeNote(c.only().id, [](Note& n) { n.size = 28; }));
    CHECK(NotePainter::box(c.only(), c.view.font()).width() == Catch::Approx(2 * standing.width()));
    CHECK_FALSE(c.view.changeNote(c.only().id, [](Note& n) { n.text.clear(); })); // would be lost from sight
    answer("Saída");
    QTest::mouseDClick(&c.view, Qt::LeftButton, {}, c.at(17, 9));
    CHECK(c.only().text == "Saída");
    c.view.setSelection({{ItemType::Note, c.only().id}});
    c.view.action(C::Copy)->trigger();
    c.view.action(C::Paste)->trigger();
    CHECK(c.doc.schematic().notes().size() == 2);
    c.view.action(C::Delete)->trigger();
    CHECK(c.doc.schematic().notes().size() == 1);
}

TEST_CASE("notes: size and look in the properties panel; the results stay", "[notes][window]") {
    MainWindow w;
    w.resize(1500, 800);
    w.show();
    REQUIRE(QTest::qWaitForWindowExposed(&w));
    w.openExample("rc");
    auto* view = w.schematicView();
    auto settle = [] { for (int i = 0; i < 5; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 20); };
    settle();
    int id = 0;
    w.document()->edit("x", [&](Schematic& s) { id = s.addNote(box(-10, -20, 30, 30)); return true; });
    // Something that a run leaves on the drawing.
    const int part = w.document()->schematic().parts().front().id;
    view->setPartReadouts({{part, "2950 rpm"}}, {});
    view->setSelection({{ItemType::Note, id}});
    settle();
    auto field = [&](const char* name) { QWidget* f = w.findChild<QWidget*>(name); REQUIRE(f); return f; };
    qobject_cast<QSpinBox*>(field("noteWidth"))->setValue(44);
    settle();
    qobject_cast<QSpinBox*>(field("noteHeight"))->setValue(33);
    settle();
    // Typed, and Tab to the next field: the fields are made again and the next one keeps the keyboard.
    field("noteWidth")->setFocus();
    qobject_cast<QSpinBox*>(field("noteWidth"))->selectAll();
    QTest::keyClicks(field("noteWidth"), "45");
    QTest::keyClick(field("noteWidth"), Qt::Key_Tab);
    settle();
    CHECK(w.document()->schematic().note(id)->width == 45);
    REQUIRE(QApplication::focusWidget());
    CHECK(QApplication::focusWidget()->objectName() == "noteHeight");
    auto* title = qobject_cast<QLineEdit*>(field("noteTitle"));
    title->setText("Filtro");
    emit title->editingFinished();
    settle();
    qobject_cast<QCheckBox*>(field("noteFilled"))->setChecked(true);
    settle();
    auto* colour = qobject_cast<QComboBox*>(field("noteColor"));
    colour->setCurrentIndex(3);
    emit colour->activated(3);
    settle();
    const Note n = *w.document()->schematic().note(id);
    CHECK((n.width == 45 && n.height == 33 && n.text == "Filtro" && n.filled && n.color == Note::Color::Green));
    CHECK(view->partReadouts().size() == 1);
    w.document()->undoStack()->undo();
    CHECK(view->partReadouts().size() == 1);
    // A change in the circuit does clear them, even together with a note.
    w.document()->edit("x", [&](Schematic& s) {
        s.note(id)->x = 0;
        s.part(part)->component->setReference("V9");
        return true;
    });
    CHECK(view->partReadouts().empty());
    // While a simulation runs nothing can be drawn.
    view->setSimulating(true);
    CHECK_FALSE(view->action(C::Box)->isEnabled());
    CHECK_FALSE(view->action(C::Text)->isEnabled());
    CHECK_FALSE(view->changeNote(id, [](Note& m) { m.width = 5; }));
    view->setSimulating(false);
    w.document()->markSaved();
}

TEST_CASE("notes: printed with the sheet, which counts them to find the room", "[notes]") {
    QTemporaryDir folder;
    Schematic s = Examples::rc();
    s.addNote(box(-14, -18, 40, 30, "Filtro"));
    s.addNote(text(-14, 14, "Corte em 16 Hz"));
    s.setSheet(SheetDialog::suggested(s, "RC"));
    CHECK(SchematicView::outOfSheet(s).isEmpty());
    const QString path = folder.filePath("x.pdf");
    REQUIRE(SchematicPrint::pdf(s, DrawingSheet::Paper::A4, true, "x", path, nullptr));
    const QString out = Poppler::Document::load(path)->page(0)->text(QRectF());
    CHECK(out.contains("Filtro"));
    CHECK(out.contains("Corte em 16 Hz"));
    s.addNote(text(2000, 0, "longe"));
    CHECK(SchematicView::outOfSheet(s).size() == 1);
}

TEST_CASE("notes: words with fi and fl are found in the PDF whatever the letters", "[notes]") {
    const QFont before = QApplication::font();
    QTemporaryDir folder;
    Schematic s = Examples::rc();
    s.addNote(text(-14, 14, "Oficina do fluxo"));
    s.addLabel({0, 20}, "filtro");
    s.setSheet(SheetDialog::suggested(s, "RC"));
    // Letters that join "fi" on some computers, when they are installed.
    for (const char* family : {"", "Ubuntu", "Noto Sans", "DejaVu Sans"}) {
        if (*family) {
            if (!QFontDatabase::families().contains(QLatin1String(family))) continue;
            QApplication::setFont(QFont(QLatin1String(family)));
        }
        INFO(family);
        const QString path = folder.filePath("x.pdf");
        REQUIRE(SchematicPrint::pdf(s, DrawingSheet::Paper::A4, true, "x", path, nullptr));
        const QString out = Poppler::Document::load(path)->page(0)->text(QRectF());
        CHECK(out.contains("Oficina do fluxo"));
        CHECK(out.contains("filtro"));
    }
    QApplication::setFont(before);
}

// SIMC_SHOTS=folder: pictures to look at.
TEST_CASE("notes: pictures", "[.shots]") {
    const QString dir = qEnvironmentVariable("SIMC_SHOTS");
    REQUIRE_FALSE(dir.isEmpty());
    MainWindow w;
    w.resize(1500, 800);
    w.show();
    REQUIRE(QTest::qWaitForWindowExposed(&w));
    w.openExample("rc");
    Schematic s = Examples::lcdAllPins("");
    auto spot = [&](const char* ref) { return s.partByReference(ref)->placement.pos; };
    const GridPoint u = spot("U1"), lcd = spot("LCD1"), pot = spot("RV1");
    auto add = [&](Note n, Note::Color c, bool filled) {
        n.color = c;
        n.filled = filled;
        n.bold = true;
        n.size = 18;
        return s.addNote(n);
    };
    const int id = add(box(u.x - 15, u.y - 27, 32, 42, "Microcontrolador"), Note::Color::Blue, false);
    add(box(pot.x - 11, lcd.y - 23, 54, 36, "Display"), Note::Color::Orange, true);
    Note t = text(u.x + 20, u.y - 24, "O pino PB0 (RS) escolhe entre\ncomando e letra.\nO RV1 ajusta o contraste.");
    t.color = Note::Color::Ink;
    s.addNote(t);
    DrawingSheet sheet = SheetDialog::suggested(s, "LCD 16x2 com ATmega328P");
    sheet.company = "Oficina Exemplo";
    s.setSheet(sheet);
    w.document()->reset(s);
    w.schematicView()->fitToView();
    w.schematicView()->setSelection({{ItemType::Note, id}});
    QTest::qWait(100);
    w.grab().save(dir + "/notas-editor.png");
    REQUIRE(SchematicPrint::pdf(s, sheet.paper, true, "x", dir + "/notas.pdf", nullptr));
    w.document()->markSaved();
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The board screen, used with the mouse and the keyboard as a person does.

#include "Board3DWindow.h"
#include "BoardFile.h"
#include "BoardPage.h"
#include "BoardView.h"
#include "EditorDocument.h"
#include "BoardExport.h"
#include "FootprintDialog.h"
#include "Language.h"
#include "MainWindow.h"
#include "MillDialog.h"
#include "SchematicFile.h"
#include "SchematicView.h"

#include "simc/core/ComponentFactory.h"
#include "simc/library/Library.h"
#include "simc/pcb/Gerber.h"
#include "simc/pcb/BoardCheck.h"
#include "simc/pcb/BoardShape.h"
#include "simc/pcb/KicadFootprint.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QToolButton>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QListWidget>
#include <QMouseEvent>
#include <QScrollArea>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QPushButton>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <clocale>

using namespace simc;
using namespace simc::ui;
using namespace simc::pcb;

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

struct Screen {
    MainWindow w;
    explicit Screen(const char* example) {
        w.resize(1366, 768);
        w.openExample(example);
        w.show();
        QTest::qWait(50);
        QTest::keyClick(w.schematicView(), Qt::Key_F6);
        if (!w.onBoardPage()) w.showBoard();
        QTest::qWait(50);
    }
    BoardPage& page() { return *w.boardPage(); }
    BoardView& view() { return *page().view(); }
    const Board& board() { return w.document()->board(); }
    const BoardPart& part(const char* ref) {
        for (const auto& p : board().parts)
            if (p.reference == ref) return p;
        FAIL("no part " << ref);
        return board().parts.front();
    }
    Pt pad(const char* ref, const char* number) {
        const BoardPart& p = part(ref);
        const auto copper = board().padCopper(p);
        for (const auto& c : copper)
            if (footprintOf(p).pads[c.pad].number == number) return c.at;
        FAIL("no pad");
        return {};
    }
    QPoint at(Pt p) { return view().toScreen(p).toPoint(); }
    void click(Pt p, Qt::KeyboardModifiers m = {}) { QTest::mouseClick(&view(), Qt::LeftButton, m, at(p)); }
    void hover(Pt p) {
        const QPointF q = at(p);
        QMouseEvent move(QEvent::MouseMove, q, view().mapToGlobal(q), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&view(), &move);
    }
    void drag(Pt a, Pt b) { drag(at(a), at(b)); }
    void drag(QPoint a, QPoint b) {
        QTest::mousePress(&view(), Qt::LeftButton, {}, a);
        for (int i = 1; i <= 4; ++i) {
            const QPointF p = a + (b - a) * i / 4.0;
            QMouseEvent move(QEvent::MouseMove, p, view().mapToGlobal(p), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(&view(), &move);
        }
        QTest::mouseRelease(&view(), Qt::LeftButton, {}, b);
    }
    void finish() {
        if (!page().isWorking()) return;
        QSignalSpy done(&page(), &BoardPage::workFinished);
        REQUIRE(done.wait(60000));
        QTest::qWait(20);
    }
    void shot(const char* name) {
        const QString folder = qEnvironmentVariable("SIMC_SHOTS");
        if (folder.isEmpty()) return;
        QTest::qWait(60);
        w.grab().save(folder + '/' + name + ".png");
    }
};

} // namespace

TEST_CASE("One button makes the whole board", "[board]") {
    Screen s("blink");
    s.shot("1-aberta");
    REQUIRE(s.board().started);
    REQUIRE(!s.view().links().missing.empty());
    s.page().makeBoard();
    CHECK(s.page().isWorking());
    s.finish();
    CHECK(s.view().links().missing.empty());
    for (const auto& i : s.view().issues()) CHECK(!i.serious);
    s.shot("2-pronta");
    s.view().select({{BoardItem::Part, s.board().parts.front().id}});
    s.shot("3-peca");
    s.page().findChild<QTabWidget*>()->setCurrentIndex(1);
    s.shot("4-regras");
    s.page().findChild<QTabWidget*>()->setCurrentIndex(2);
    s.shot("5-avisos");
}

TEST_CASE("The user says on which side the tracks go", "[board]") {
    Screen s("blink");
    s.page().makeBoard();
    s.finish();
    auto* sides = s.page().findChild<QComboBox*>("trackSides");
    auto* tabs = s.page().findChild<QTabWidget*>();
    REQUIRE(sides);
    tabs->setCurrentIndex(1);
    CHECK(sides->currentIndex() == 0);
    // Tracks of the side without copper are only wires between two vias.
    for (const auto& [choice, copper, name] : {std::tuple{1, Side::Bottom, "8-so-embaixo"}, std::tuple{2, Side::Top, "9-so-em-cima"}}) {
        CAPTURE(choice);
        s.page().chooseSides(choice);
        CHECK(s.page().isWorking());
        s.finish();
        CHECK(sides->currentIndex() == choice);
        CHECK(s.board().rules.layers == 1);
        CHECK(s.board().rules.copper == copper);
        CHECK(s.view().side() == copper);
        CHECK(s.view().links().missing.empty());
        for (const auto& i : s.view().issues()) CHECK(!i.serious);
        const auto on = std::count_if(s.board().tracks.begin(), s.board().tracks.end(), [side = copper](const Track& t) { return t.side == side; });
        CHECK(on > 0);
        CHECK(on > int(s.board().tracks.size()) / 2);
        s.view().setSide(otherSide(copper));
        CHECK(s.view().side() == copper);
        s.shot(name);
    }
    s.page().chooseSides(0);
    s.finish();
    CHECK(s.board().rules.layers == 2);
    CHECK(sides->currentIndex() == 0);
    // One step to undo: rules and tracks together.
    s.w.document()->boardStack()->undo();
    CHECK(s.board().rules.copper == Side::Top);
    CHECK(s.board().rules.layers == 1);
}

TEST_CASE("A track is drawn by hand from pad to pad", "[board]") {
    Screen s("blink");
    s.page().arrange();
    s.finish();
    REQUIRE(s.board().tracks.empty());
    const int before = int(s.view().links().missing.size());
    // R1 and D1 share a net.
    const Missing* m = nullptr;
    for (const auto& x : s.view().links().missing)
        if (x.net != "0" && !s.board().powerNets.count(x.net)) m = &x;
    REQUIRE(m);
    const Pt a = m->a, b = m->b;
    QTest::keyClick(&s.view(), Qt::Key_W);
    REQUIRE(s.view().tool() == BoardView::Tool::Track);
    s.click(a);
    s.hover({a.x + (b.x - a.x) * 2 / 3, a.y + (b.y - a.y) / 3});
    s.shot("6-trilha");
    s.click(b);
    REQUIRE(!s.board().tracks.empty());
    CHECK(int(s.view().links().missing.size()) == before - 1);
    CHECK(s.board().tracks.front().width == s.board().rules.track);

    SECTION("the autorouter keeps it and does the rest") {
        const auto mine = s.board().tracks;
        QTest::keyClick(&s.view(), Qt::Key_Escape);
        s.page().route();
        s.finish();
        CHECK(s.view().links().missing.empty());
        for (const auto& t : mine) CHECK(s.board().contains({BoardItem::Track, t.id}));
        for (const auto& i : s.view().issues()) CHECK(!i.serious);
    }
    SECTION("undo takes it out, redo brings it back") {
        QTest::keyClick(&s.view(), Qt::Key_Z, Qt::ControlModifier);
        CHECK(s.board().tracks.empty());
        QTest::keyClick(&s.view(), Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        CHECK(!s.board().tracks.empty());
        // The drawing was not touched by the undo of the board.
        CHECK(s.w.document()->undoStack()->count() == 0);
    }
    SECTION("two clicks take the whole track, Del deletes it") {
        QTest::keyClick(&s.view(), Qt::Key_Escape);
        const Track t = s.board().tracks.front();
        const QPoint middle = s.at({(t.a.x + t.b.x) / 2, (t.a.y + t.b.y) / 2});
        QTest::mouseClick(&s.view(), Qt::LeftButton, {}, middle);
        QTest::mouseDClick(&s.view(), Qt::LeftButton, {}, middle);
        CHECK(s.view().selection().size() == s.board().tracks.size());
        QTest::qWait(20);
        auto* width = s.page().findChild<QDoubleSpinBox*>("widthBox");
        REQUIRE(width);
        width->setValue(0.5);
        for (const auto& u : s.board().tracks) CHECK(u.width == 500);
        s.view().setFocus();
        QTest::keyClick(&s.view(), Qt::Key_Delete);
        CHECK(s.board().tracks.empty());
    }
}

TEST_CASE("A track changes side with a via", "[board]") {
    Screen s("blink");
    s.page().arrange();
    s.finish();
    const auto m = s.view().links().missing.front();
    REQUIRE(s.view().side() == Side::Bottom);
    QTest::keyClick(&s.view(), Qt::Key_W);
    s.click(m.a);
    s.hover(s.board().outline.center() + Pt{0, mm(1)});
    QTest::keyClick(&s.view(), Qt::Key_V);
    CHECK(s.view().side() == Side::Top);
    s.click(m.b);
    REQUIRE(s.board().vias.size() == 1);
    CHECK(s.board().vias[0].net == m.net);
    std::set<Side> sides;
    for (const auto& t : s.board().tracks) sides.insert(t.side);
    CHECK(sides.size() == 2);
    CHECK(s.view().links().missing.size() + 1 == std::size_t(s.view().links().total));
}

TEST_CASE("Parts are moved, turned and passed to the other side", "[board]") {
    Screen s("blink");
    s.page().makeBoard();
    s.finish();
    const int id = s.part("R1").id;
    const Pt from = s.part("R1").pos;
    s.drag(from, from + Pt{0, mm(2.54)});
    const Pt to = s.part("R1").pos;
    CHECK(to != from);
    CHECK(to.y > from.y);
    // It landed on the grid, and its tracks came along.
    CHECK(to.x % 1270 == 0);
    s.shot("8-movida");
    CHECK(s.view().links().missing.empty());
    REQUIRE(s.view().selection() == std::set<BoardRef>{{BoardItem::Part, id}});
    const int turn = s.part("R1").rotation;
    QTest::keyClick(&s.view(), Qt::Key_R);
    CHECK(s.part("R1").rotation == ((turn + 1) & 3));
    QTest::keyClick(&s.view(), Qt::Key_F);
    CHECK(s.part("R1").side == Side::Bottom);
    // A part of the drawing is not deleted here.
    QTest::keyClick(&s.view(), Qt::Key_Delete);
    CHECK(s.board().part(id));

    // The edge of the board follows the mouse.
    const Box o = s.board().outline;
    const Coord width = o.width();
    const QPoint edge = s.at({o.x1, o.y0 + mm(1)});
    s.drag(edge, edge + QPoint(60, 0));
    CHECK(s.board().outline.width() > width);
    CHECK(s.board().outline.height() == o.height());
}

TEST_CASE("The package and the pins of a part can be changed", "[board]") {
    Screen s("blink");
    s.view().select({{BoardItem::Part, s.part("D1").id}});
    QTest::qWait(20);
    auto* box = s.page().findChild<QComboBox*>("footprintBox");
    REQUIRE(box);
    REQUIRE(box->count() > 2);
    const std::string old = s.part("D1").footprint;
    box->setCurrentIndex(1);
    emit box->activated(1);
    CHECK(s.part("D1").footprint != old);
    QTest::qWait(20);

    // Swapping the pads of the two pins swaps their nets.
    auto* table = s.page().findChild<QTableWidget*>("pinTable");
    REQUIRE(table);
    REQUIRE(table->rowCount() == 2);
    const auto nets = s.part("D1").padNet;
    table->item(0, 1)->setText(table->item(1, 1)->text());
    const auto after = s.part("D1").padNet;
    CHECK(after.at("1") == nets.at("2"));
    CHECK(after.at("2") == nets.at("1"));
}

TEST_CASE("The board follows the drawing and is saved with it", "[board]") {
    Screen s("blink");
    s.page().makeBoard();
    s.finish();
    const Pt place = s.part("R1").pos;
    const auto tracks = s.board().tracks.size();

    // A new resistor in the drawing comes to the board; the rest stays.
    QTest::keyClick(&s.view(), Qt::Key_F6);
    REQUIRE(!s.w.onBoardPage());
    s.w.document()->edit("novo", [](Schematic& d) {
        d.addPart(ComponentFactory::create("resistor", "R99"), {{60, 60}});
        return true;
    });
    s.w.showBoard();
    CHECK(s.part("R99").footprint == "R-AXIAL");
    CHECK(s.part("R1").pos == place);
    CHECK(s.board().tracks.size() == tracks);
    bool told = false;
    for (auto* l : s.page().findChildren<QLabel*>()) told |= l->isVisible() && l->text().contains("R99");
    CHECK(told);

    QTemporaryDir folder;
    const QString file = folder.filePath("p.simc");
    REQUIRE(SchematicFile::save(s.w.document()->schematic(), file, nullptr, &s.board()));
    s.w.document()->markSaved();
    REQUIRE(s.w.openFile(file));
    CHECK(!s.w.onBoardPage());
    CHECK(BoardFile::toJson(s.board()) == BoardFile::toJson(s.w.document()->board()));
    CHECK(s.part("R1").pos == place);
    s.w.showBoard();
    CHECK(!s.w.document()->isModified()); // nothing changed since then

    // Each tab remembers whether its board was in front.
    s.w.activateCircuit(0);
    CHECK(s.w.onBoardPage());
    CHECK(s.w.document()->filePath().isEmpty());
    // Closing the page while the router works does no harm.
    s.page().route({}, true);
    s.w.activateCircuit(1);
    CHECK(!s.page().isWorking());
}

TEST_CASE("The shape of the board", "[board][outline]") {
    Screen s("supply-board");
    s.page().makeBoard();
    s.finish();
    auto* form = s.page().findChild<QComboBox*>("boardForm");
    const auto choose = [&](int i) {
        form->setCurrentIndex(i);
        emit form->activated(i);
        QTest::qWait(20);
    };
    const auto serious = [&] {
        return std::count_if(s.view().issues().begin(), s.view().issues().end(), [](const BoardIssue& i) { return i.serious; });
    };
    CHECK(form->currentIndex() == 0);

    choose(1);
    CHECK(formOf(s.board()) == BoardForm::Rounded);
    s.page().findChild<QDoubleSpinBox*>("boardRadius")->setValue(5);
    CHECK(s.board().corners[0].radius == mm(5));
    s.page().makeBoard();
    s.finish();
    CHECK(formOf(s.board()) == BoardForm::Rounded);
    CHECK(serious() == 0);
    auto* tabs = s.page().findChild<QTabWidget*>();
    tabs->setCurrentIndex(1);
    if (auto* scroll = tabs->currentWidget()->findChild<QScrollArea*>() ? tabs->currentWidget()->findChild<QScrollArea*>() : qobject_cast<QScrollArea*>(tabs->currentWidget()))
        scroll->ensureWidgetVisible(s.page().findChild<QDoubleSpinBox*>("boardRadius"), 0, 200);
    s.shot("contorno-cantos");
    tabs->setCurrentIndex(0);

    choose(2);
    CHECK(formOf(s.board()) == BoardForm::Round);
    CHECK(s.board().outline.width() == s.board().outline.height());
    s.page().makeBoard();
    s.finish();
    CHECK(serious() == 0);
    s.shot("contorno-redonda");
    s.w.document()->boardStack()->undo();
    CHECK(formOf(s.board()) == BoardForm::Round);

    // Free: corners with the mouse.
    choose(0);
    s.w.document()->editBoard("tamanho", [](Board& b) {
        b.outline = {0, 0, mm(80), mm(60)};
        return true;
    });
    s.view().fitToView();
    choose(3);
    CHECK(s.view().tool() == BoardView::Tool::Outline);
    CHECK(s.board().corners.size() == 4);
    // Two new corners on the right side, and the lower one pushed inwards.
    s.drag(Pt{mm(80), mm(25)}, Pt{mm(80), mm(35)});
    REQUIRE(s.board().corners.size() == 5);
    CHECK(s.board().corners[2].at.y == mm(35));
    s.drag(Pt{mm(80), mm(42)}, Pt{mm(50), mm(35)});
    REQUIRE(s.board().corners.size() == 6);
    CHECK(s.board().corners[3].at == Pt{mm(50), mm(35)});
    s.drag(Pt{mm(80), mm(60)}, Pt{mm(50), mm(60)});
    CHECK(s.board().corners[4].at == Pt{mm(50), mm(60)});
    CHECK(form->currentIndex() == 3);
    s.shot("contorno-mexendo");

    // Double click: the exact measures and the round.
    QTimer::singleShot(50, [&] {
        auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        REQUIRE(d);
        CHECK(d->findChild<QDoubleSpinBox*>("cornerX")->value() == 50);
        d->findChild<QDoubleSpinBox*>("cornerRadius")->setValue(4);
        d->accept();
    });
    QTest::mouseDClick(&s.view(), Qt::LeftButton, {}, s.at({mm(50), mm(35)}));
    CHECK(s.board().corners[3].radius == mm(4));

    // The parts go inside what was drawn.
    s.page().makeBoard();
    s.finish();
    CHECK(s.board().corners.size() == 6);
    CHECK(serious() == 0);
    s.shot("contorno-livre");

    // It survives the file, and older programs still see the box.
    const Board back = BoardFile::fromJson(BoardFile::toJson(s.board()));
    CHECK(back.corners == s.board().corners);
    CHECK(back.outline.width() == s.board().outline.width());

    QTemporaryDir folder;
    CHECK(s.page().exportAs(BoardPage::Export::Home, folder.filePath("a.pdf")));
    if (const QString keep = qEnvironmentVariable("SIMC_SHOTS"); !keep.isEmpty()) QFile::copy(folder.filePath("a.pdf"), keep + "/contorno.pdf");

    if (const QString keep = qEnvironmentVariable("SIMC_SHOTS"); !keep.isEmpty()) {
        auto* solid = s.page().show3D();
        solid->resize(1000, 700);
        QTest::qWait(1200);
        solid->grab().save(keep + "/contorno-3d.png");
        solid->close();
    }

    // The right button takes a corner away, down to three.
    s.view().setTool(BoardView::Tool::Outline);
    for (int left = 5; left >= 2; --left) {
        QTest::mouseClick(&s.view(), Qt::RightButton, {}, s.at(s.board().corners[0].at));
        CHECK(int(s.board().corners.size()) == std::max(3, left));
    }
    QTest::keyClick(&s.view(), Qt::Key_Escape);
    CHECK(s.view().tool() == BoardView::Tool::Select);
}

TEST_CASE("An outline drawn from nothing", "[board][outline]") {
    Screen s("supply-board");
    s.w.document()->editBoard("tamanho", [](Board& b) {
        b.outline = {0, 0, mm(100), mm(80)};
        return true;
    });
    s.view().fitToView();
    s.page().findChild<QPushButton*>("drawOutline")->click();
    REQUIRE(s.view().tool() == BoardView::Tool::Pen);
    CHECK(s.board().bare); // from an empty board
    QTest::qWait(50); // the command line takes its place
    const Board before = s.board();

    // Corners one by one, with a wrong one taken back; nothing changes until
    // it is closed.
    s.click({mm(10), mm(70)});
    s.click({mm(10), mm(10)});
    s.click({mm(70), mm(30)});
    QTest::keyClick(&s.view(), Qt::Key_Backspace);
    s.click({mm(70), mm(12)}, Qt::ShiftModifier); // straight
    CHECK(s.board().corners == before.corners);
    // Then by hand, round to the bottom.
    QTest::mousePress(&s.view(), Qt::LeftButton, {}, s.at({mm(90), mm(30)}));
    const auto move = [&](Pt p) {
        const QPointF q = s.at(p);
        QMouseEvent e(QEvent::MouseMove, q, s.view().mapToGlobal(q), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&s.view(), &e);
    };
    for (int i = 1; i <= 30; ++i) move({Coord(mm(50) + mm(40) * std::cos(M_PI / 2 * i / 30)), Coord(mm(30) + mm(40) * std::sin(M_PI / 2 * i / 30))});
    s.shot("contorno-desenhando");
    QTest::mouseRelease(&s.view(), Qt::LeftButton, {}, s.at({mm(50), mm(70)}));
    CHECK(s.board().corners == before.corners);
    s.click({mm(10), mm(70)}); // on the first one
    CHECK(s.view().tool() == BoardView::Tool::Outline);
    REQUIRE(formOf(s.board()) == BoardForm::Free);
    const auto& c = s.board().corners;
    CHECK(c.size() >= 7);
    CHECK(c[0].at == Pt{mm(10), mm(70)});
    CHECK(c[1].at == Pt{mm(10), mm(10)});
    CHECK(c[2].at == Pt{mm(70), mm(10)});
    CHECK(c[3].at == Pt{mm(90), mm(30)});
    CHECK(c[4].radius > 0);
    CHECK(std::abs(s.board().outline.y1 - mm(70)) < 150);

    // A side by its middle becomes a curve; the right button undoes it, and
    // the measure can be typed.
    s.drag(sideMiddle(c, 0), {mm(4), mm(40)});
    CHECK(s.board().corners[0].bend == mm(6));
    CHECK(s.board().outline.x0 == mm(4));
    QTest::mouseClick(&s.view(), Qt::RightButton, {}, s.at({mm(4), mm(40)}));
    CHECK(s.board().corners[0].bend == 0);
    QTimer::singleShot(50, [&] {
        auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        REQUIRE(d);
        d->findChild<QDoubleSpinBox*>("sideBend")->setValue(-5);
        d->accept();
    });
    QTest::mouseDClick(&s.view(), Qt::LeftButton, {}, s.at({mm(10), mm(40)}));
    CHECK(s.board().corners[0].bend == -mm(5));
    s.shot("contorno-curva");

    // The rest goes inside, and it survives the file.
    s.page().makeBoard();
    s.finish();
    CHECK(s.view().links().missing.empty());
    CHECK(std::none_of(s.view().issues().begin(), s.view().issues().end(), [](const BoardIssue& i) { return i.serious; }));
    s.shot("contorno-do-zero");
    CHECK(BoardFile::fromJson(BoardFile::toJson(s.board())).corners == s.board().corners);

    // One go of the hand, closed where it began; and giving up.
    QTest::keyClick(&s.view(), Qt::Key_C);
    QTest::keyClick(&s.view(), Qt::Key_Delete);
    QTest::keyClick(&s.view(), Qt::Key_Escape);
    QTest::keyClick(&s.view(), Qt::Key_P);
    const auto now = s.board().corners;
    s.click({mm(20), mm(20)});
    s.click({mm(40), mm(20)});
    QTest::keyClick(&s.view(), Qt::Key_Escape);
    CHECK(s.view().tool() == BoardView::Tool::Pen);
    CHECK(s.board().corners == now);
    QTest::mousePress(&s.view(), Qt::LeftButton, {}, s.at({mm(80), mm(40)}));
    for (int i = 1; i <= 60; ++i) move({Coord(mm(50) + mm(30) * std::cos(2 * M_PI * i / 60)), Coord(mm(40) + mm(30) * std::sin(2 * M_PI * i / 60))});
    QTest::mouseRelease(&s.view(), Qt::LeftButton, {}, s.at({mm(80), mm(40)}));
    CHECK(s.view().tool() == BoardView::Tool::Outline);
    CHECK(std::abs(s.board().outline.width() - mm(60)) < 1500);
    CHECK(std::all_of(s.board().corners.begin(), s.board().corners.end(), [](const BoardCorner& k) { return k.radius > 0; }));
}

TEST_CASE("The outline by buttons", "[board][outline]") {
    Screen s("supply-board");
    s.w.document()->editBoard("tamanho", [](Board& b) {
        b.outline = {0, 0, mm(100), mm(80)};
        return true;
    });
    auto* bar = s.page().findChild<QWidget*>("outlineBar");
    auto* tool = s.page().findChild<QAction*>("outlineTool");
    const auto button = [&](const char* name) { return s.page().findChild<QToolButton*>(name); };
    CHECK(!bar->isVisible());
    tool->trigger();
    s.view().fitToView();
    QTest::qWait(50);
    CHECK(bar->isVisible());
    CHECK(tool->isChecked());
    CHECK(bar->sizeHint().width() <= 1000); // small screens too
    s.shot("contorno-barra");

    // A line that goes on as an arc and back, all with the mouse.
    button("outlineDEL")->click();
    button("outlineL")->click();
    CHECK(button("outlineL")->isChecked());
    s.click({mm(10), mm(70)});
    s.click({mm(10), mm(20)});
    s.click({mm(60), mm(20)});
    button("outlineA")->click();
    CHECK(button("outlineA")->isChecked());
    CHECK(!button("outlineL")->isChecked());
    CHECK(s.view().pen().size() == 3); // nothing lost
    s.click({mm(60), mm(70)});
    CHECK(button("outlineEnd")->text() == "Fechar figura");
    button("outlineU")->click();
    CHECK(s.view().pen().size() == 3);
    s.click({mm(60), mm(70)});
    button("outlineL")->click();
    s.shot("contorno-barra-desenho");
    button("outlineEnd")->click();
    CHECK(s.board().corners.size() == 4);
    CHECK(s.board().outline.x1 == mm(85));
    CHECK(!button("outlineL")->isChecked());

    button("outlineF")->click();
    CHECK(button("outlineF")->isChecked());
    s.click({mm(11), mm(21)});
    CHECK(s.board().corners[0].radius == mm(3));
    button("outlineU")->click();
    CHECK(s.board().corners[0].radius == 0);
    CHECK(button("outlineF")->isChecked()); // goes on

    button("outlineDEL")->click();
    button("outlineREC")->click();
    s.click({mm(10), mm(70)});
    s.click({mm(70), mm(30)});
    CHECK(formOf(s.board()) == BoardForm::Rectangle);
    CHECK(s.board().outline.width() == mm(60));
    CHECK(button("outlineEnd")->text() == "Pronto");
    button("outlineEnd")->click();
    CHECK(s.view().tool() == BoardView::Tool::Select);
    CHECK(!bar->isVisible());
    CHECK(!tool->isChecked());
}

TEST_CASE("The outline can be taken away", "[board][outline]") {
    Screen s("supply-board");
    const auto button = [&](const char* name) { return s.page().findChild<QToolButton*>(name); };
    const auto has = [&](BoardIssueCode code) {
        return std::any_of(s.view().issues().begin(), s.view().issues().end(), [&](const BoardIssue& i) { return i.code == code; });
    };
    const Box was = s.board().outline;
    s.page().findChild<QAction*>("outlineTool")->trigger();
    QTest::qWait(50);
    button("outlineDEL")->click();
    CHECK(s.board().bare);
    CHECK(s.board().parts.size() == 8); // only the edge goes
    CHECK(has(BoardIssueCode::NoOutline));
    CHECK(!has(BoardIssueCode::PartOutside));
    CHECK(!has(BoardIssueCode::NearEdge));
    s.shot("contorno-apagado");
    // Nothing left to change, and nothing breaks by trying.
    button("outlineF")->click();
    CHECK(s.page().findChild<QLabel*>("commandAnswer")->text().contains("contorno"));
    s.click({was.x0, was.y0});
    QTest::keyClick(&s.view(), Qt::Key_Delete);
    CHECK(s.board().bare);
    // No file for the edge, and the one saved remembers.
    for (const auto& f : fabricationFiles(s.board(), "x")) CHECK(f.first.find("Edge") == std::string::npos);
    CHECK(BoardFile::fromJson(BoardFile::toJson(s.board())).bare);
    // It comes back, and goes again.
    button("outlineU")->click();
    CHECK(!s.board().bare);
    CHECK(s.board().outline.x1 == was.x1);
    button("outlineREDO")->click();
    CHECK(s.board().bare);
    // Another one in its place.
    button("outlineREC")->click();
    s.click({mm(0), mm(0)});
    s.click({mm(50), mm(40)});
    CHECK(!s.board().bare);
    CHECK(s.board().outline.width() == mm(50));
    CHECK(!has(BoardIssueCode::NoOutline));
    // By the key too; and a whole board always gets one.
    QTest::keyClick(&s.view(), Qt::Key_Delete);
    CHECK(s.board().bare);
    s.page().makeBoard();
    s.finish();
    CHECK(!s.board().bare);
    CHECK(s.view().links().missing.empty());
}

TEST_CASE("The outline by typed commands", "[board][outline]") {
    Screen s("supply-board");
    s.w.document()->editBoard("tamanho", [](Board& b) {
        b.outline = {0, 0, mm(100), mm(80)};
        return true;
    });
    s.view().fitToView();
    auto* line = s.page().findChild<QLineEdit*>("commandLine");
    auto* prompt = s.page().findChild<QLabel*>("commandPrompt");
    auto* answer = s.page().findChild<QLabel*>("commandAnswer");
    CHECK(!line->isVisible());
    QTest::keyClick(&s.view(), Qt::Key_C);
    QTest::qWait(50);
    CHECK(line->isVisible());
    // Typed over the board, it goes to the line.
    const auto type = [&](const char* text) {
        QTest::keyClicks(line->hasFocus() ? static_cast<QWidget*>(line) : &s.view(), text);
        CHECK(line->text() == QString(text));
        QTest::keyClick(line, Qt::Key_Return);
        CHECK(line->text().isEmpty());
    };
    const auto size = [&] { return std::pair{s.board().outline.width(), s.board().outline.height()}; };

    // An L by its measures: up is up, and angles go against the clock.
    s.view().setFocus();
    type("DEL");
    type("L");
    CHECK(s.view().tool() == BoardView::Tool::Pen);
    type("0,0");
    type("@60,0");
    type("@20<90");
    type("@-30,0");
    type("U");
    type("@-30,0");
    s.hover({mm(30), mm(20)}); // straight up from the last point
    type("25");
    type("@-30,0");
    CHECK(s.view().pen().size() == 6);
    s.shot("contorno-comandos");
    type("C");
    CHECK(s.view().tool() == BoardView::Tool::Outline);
    CHECK(size() == std::pair{mm(60), mm(45)});
    CHECK(s.board().outline.y1 == mm(80)); // from the lower left of the one before
    CHECK(s.board().corners.size() == 6);

    // Round corners and cut ones, by a click near them.
    type("F");
    type("4");
    s.click({mm(1), mm(36)});
    CHECK(std::count_if(s.board().corners.begin(), s.board().corners.end(), [](const BoardCorner& c) { return c.radius == mm(4); }) == 1);
    QTest::keyClick(&s.view(), Qt::Key_Return);
    CHECK(prompt->text() == "Comando:");
    s.view().setFocus();
    type("CHA");
    type("2,5");
    s.click({mm(59), mm(79)});
    CHECK(s.board().corners.size() == 7);
    QTest::keyClick(&s.view(), Qt::Key_Escape);
    CHECK(s.view().tool() == BoardView::Tool::Outline);

    // Moved, turned, scaled, and all taken back.
    type("M");
    type("0,0");
    type("@10,5");
    CHECK((s.board().outline.x0 == mm(10) && s.board().outline.y1 == mm(75)));
    type("RO");
    type("90");
    CHECK(size() == std::pair{mm(45), mm(60)});
    type("SC");
    type("0.5");
    CHECK(size() == std::pair{mm(22.5), mm(30)});
    type("U");
    type("U");
    type("U");
    CHECK(size() == std::pair{mm(60), mm(45)});
    CHECK(s.board().outline.x0 == 0);

    // Plain shapes.
    type("DEL");
    type("REC");
    type("0;0");
    type("@70,5;40");
    CHECK(formOf(s.board()) == BoardForm::Rectangle);
    CHECK(size() == std::pair{mm(70.5), mm(40)});
    type("DEL");
    type("C");
    type("30,30");
    type("D50");
    CHECK(formOf(s.board()) == BoardForm::Round);
    CHECK(size() == std::pair{mm(50), mm(50)});

    // An arc goes on from the line: a board with a round end.
    type("DEL");
    type("L");
    type("0,0");
    type("@40,0");
    type("A");
    type("@0,30");
    type("L");
    type("@-40,0");
    type("C");
    CHECK(size() == std::pair{mm(55), mm(30)});
    CHECK(s.board().corners.size() == 4);
    CHECK(std::any_of(s.board().corners.begin(), s.board().corners.end(), [](const BoardCorner& c) { return c.bend == mm(15); }));

    // Mirrored: the round end is now at the left. And one corner less.
    const Coord left = s.board().outline.x0;
    type("MI");
    type("0,0");
    type("@0,10");
    CHECK((s.board().outline.x0 == left - mm(55) && s.board().outline.x1 == left));
    CHECK(std::count_if(s.board().corners.begin(), s.board().corners.end(), [](const BoardCorner& c) { return c.bend == mm(15); }) == 1);
    type("DEL");
    type("REC");
    type("0,0");
    type("@50,30");
    type("RO");
    type("90");
    CHECK(formOf(s.board()) == BoardForm::Rectangle); // still a plain one
    type("E");
    s.click({s.board().outline.x0, s.board().outline.y0 + mm(7)});
    CHECK(s.board().bare);
    type("U");
    CHECK(!s.board().bare);
    QTest::keyClick(line, Qt::Key_Return);
    s.view().setFocus();

    // What makes no sense changes nothing, and says so.
    const Board now = s.board();
    type("XYZ");
    CHECK(answer->text().contains("XYZ"));
    type("SC");
    type("0.001");
    CHECK(answer->text().contains("0,5 mm"));
    QTest::keyClick(line, Qt::Key_Escape);
    CHECK(prompt->text() == "Comando:");
    type("L");
    type("@5,5"); // from nowhere
    CHECK(s.view().pen().empty());
    QTest::keyClick(line, Qt::Key_F8);
    CHECK(s.view().ortho());
    type("0,0");
    s.hover({mm(30), mm(71)});
    CHECK(s.view().aim().y == mm(80));
    QTest::keyClick(line, Qt::Key_F8);
    QTest::keyClick(line, Qt::Key_Escape);
    QTest::keyClick(&s.view(), Qt::Key_Escape);
    QTest::keyClick(&s.view(), Qt::Key_Escape);
    CHECK(s.view().tool() == BoardView::Tool::Select);
    CHECK(!line->isVisible());
    CHECK(s.board().corners == now.corners);

    // Letters are again for the board.
    QTest::keyClick(&s.view(), Qt::Key_W);
    CHECK(s.view().tool() == BoardView::Tool::Track);
}

TEST_CASE("Restrictions of the automatic board", "[board][limits]") {
    Screen s("supply-board");
    auto* sides = s.page().findChild<QComboBox*>("trackSides");
    auto* wires = s.page().findChild<QCheckBox*>("allowWires");
    CHECK(wires->isHidden()); // two sides: no wires to speak of
    sides->setCurrentIndex(1);
    emit sides->activated(1);
    s.finish();
    CHECK(!wires->isHidden());
    CHECK(wires->isChecked());
    wires->setChecked(false);
    CHECK(!s.board().rules.jumpers);
    s.page().findChild<QDoubleSpinBox*>("maxWidth")->setValue(45);
    CHECK(s.board().limits.width == mm(45));
    s.page().makeBoard();
    s.finish();
    CHECK(s.board().wireCount() == 0);
    CHECK(s.board().outline.width() <= mm(45));
    CHECK(s.view().links().missing.empty());
    // Forbidden stays forbidden on the other side.
    sides->setCurrentIndex(2);
    emit sides->activated(2);
    s.finish();
    CHECK(!s.board().rules.jumpers);
    s.page().findChild<QTabWidget*>()->setCurrentIndex(1);
    s.shot("restricoes");

    const Board back = BoardFile::fromJson(BoardFile::toJson(s.board()));
    CHECK(back.limits == s.board().limits);
    CHECK(back.rules.jumpers == false);

    // Some parts only.
    const Pt held = s.part("U1").pos;
    s.view().select({{BoardItem::Part, s.part("R1").id}, {BoardItem::Part, s.part("D1").id}});
    s.page().findChild<QTabWidget*>()->setCurrentIndex(0);
    QTest::qWait(20);
    auto* these = s.page().findChild<QPushButton*>("arrangeThese");
    REQUIRE(these);
    these->click();
    s.finish();
    CHECK(s.part("U1").pos == held);
}

TEST_CASE("The files for the milling machine", "[board][mill]") {
    Screen s("supply-board");
    s.w.document()->editBoard("casa", [](Board& b) {
        b.rules = Rules::homeMade();
        return true;
    });
    s.page().makeBoard();
    s.finish();
    MillDialog dialog(s.board(), QStringLiteral("Fonte é (1)"));
    dialog.show();
    QTest::qWait(50);
    const auto keep = [&](const char* name) {
        if (const QString to = qEnvironmentVariable("SIMC_SHOTS"); !to.isEmpty()) dialog.grab().save(to + '/' + QLatin1String(name) + ".png");
    };
    auto* problems = dialog.findChild<QLabel*>("millProblems");
    auto* steps = dialog.findChild<QListWidget*>("millSteps");
    CHECK(!problems->isVisible());
    CHECK(steps->count() == int(dialog.plan().jobs.size()));
    keep("fresa-isolar");
    steps->setCurrentRow(steps->count() - 1);
    keep("fresa-cortar");

    // The drills of the user, written with commas.
    dialog.findChild<QLineEdit*>("millBits")->setText("0,8; 1 1,3mm");
    CHECK(dialog.settings().bits == std::vector<double>{0.8, 1.0, 1.3});

    // A tool that does not fit: it says so, and still writes.
    dialog.findChild<QComboBox*>("millToolType")->setCurrentIndex(1);
    dialog.findChild<QDoubleSpinBox*>("millFlat")->setValue(1.0);
    dialog.refresh();
    steps->setCurrentRow(0);
    CHECK(problems->isVisible());
    CHECK(problems->text().contains("curto"));
    keep("fresa-nao-cabe");

    QTemporaryDir folder;
    QString error;
    const QString first = dialog.save(folder.path(), &error);
    CAPTURE(error.toStdString());
    REQUIRE(!first.isEmpty());
    CHECK(QDir(first).dirName() == "Fonte-e-1-gcode");
    CHECK(QDir(first).entryList({"*.nc"}, QDir::Files).size() == steps->count());
    CHECK(QFile::exists(first + "/1-isolar-baixo.nc"));
    QFile readMe(first + "/LEIA-ME.txt");
    REQUIRE(readMe.open(QIODevice::ReadOnly));
    const QString text = readMe.readAll();
    if (const QString to = qEnvironmentVariable("SIMC_SHOTS"); !to.isEmpty()) qInfo().noquote() << text;
    for (const QString& name : QDir(first).entryList({"*.nc"}, QDir::Files)) CHECK(text.contains(name));
    // Never over what is there.
    const QString second = dialog.save(folder.path(), &error);
    CHECK(second != first);
    QFile blocked(folder.filePath("arquivo"));
    REQUIRE(blocked.open(QIODevice::WriteOnly));
    CHECK(dialog.save(blocked.fileName(), &error).isEmpty());
    CHECK(!error.isEmpty());

    // Two sides: pins first, and the sheet is turned over in the middle.
    s.w.document()->editBoard("duas", [](Board& b) {
        b.rules.layers = 2;
        return true;
    });
    MillDialog both(s.board(), "x");
    both.show();
    QTest::qWait(50);
    QStringList order;
    for (int i = 0; i < both.findChild<QListWidget*>("millSteps")->count(); ++i) order << both.findChild<QListWidget*>("millSteps")->item(i)->text();
    CHECK(order.first().contains("alinhar"));
    CHECK(order.filter("vire a placa").size() == 1);
    if (const QString to = qEnvironmentVariable("SIMC_SHOTS"); !to.isEmpty()) both.grab().save(to + "/fresa-duas-faces.png");

    // The next time, the tools are the same.
    MillDialog again(s.board(), "x");
    CHECK(again.settings().flat == 1.0);
    CHECK(!again.settings().vBit);
    CHECK(again.settings().bits.size() == 3);
}

TEST_CASE("The files of the board are written", "[board]") {
    Screen s("blink");
    s.page().makeBoard();
    s.finish();
    QTemporaryDir folder;
    for (auto [what, name, magic] : {std::tuple{BoardPage::Export::Factory, "a.zip", "PK"}, std::tuple{BoardPage::Export::Home, "a.pdf", "%PDF"},
                                     std::tuple{BoardPage::Export::Parts, "a.csv", ""}}) {
        const QString path = folder.filePath(name);
        CHECK(s.page().exportAs(what, path));
        QFile f(path);
        REQUIRE(f.open(QIODevice::ReadOnly));
        CHECK(f.readAll().contains(magic));
        if (const QString keep = qEnvironmentVariable("SIMC_SHOTS"); !keep.isEmpty()) QFile::copy(path, keep + '/' + name);
    }
    s.shot("7-exportada");
}

namespace {

// A footprint with long holes and a name of its own.
Footprint jack() {
    Footprint f;
    f.name = "Jack P4";
    f.pads = {{"1", {-3000, 0}, 2400, 4000, Pad::Form::Rect, 1000, true, {0, 1000}}, {"2", {3000, 0}, 2400, 4000, Pad::Form::Oval, 1000, true, {0, 1000}}};
    f.body = {-5000, -4000, 5000, 4000};
    outlineFootprint(f);
    return f;
}

void type(QDialog& d, const char* box, double value) { d.findChild<QDoubleSpinBox*>(box)->setValue(value); }

} // namespace

TEST_CASE("A footprint is drawn from the measures of the datasheet", "[board][own]") {
    FootprintDialog d("C1", 2, *makeFootprint("C-DISC"));
    CHECK(d.type() == FootprintDialog::Type::HoleRow);
    d.findChild<QLineEdit*>("footprintName")->setText("Poliéster 5 mm");
    type(d, "footprintPitch", 5);
    type(d, "footprintLead", 0.6);
    type(d, "footprintBodyWidth", 7.2);
    type(d, "footprintBodyHeight", 2.5);
    Footprint f = d.footprint();
    REQUIRE(f.pads.size() == 2);
    CHECK(f.name == "Poliéster 5 mm");
    CHECK(f.pads[1].pos.x - f.pads[0].pos.x == 5000);
    CHECK(f.pads[0].drill == 900);
    CHECK(f.body.width() == 7200);
    auto* warnings = d.findChild<QLabel*>("footprintWarnings");
    CHECK(warnings->isHidden());

    // One pad changed in the table: from now on, pad by pad.
    auto* table = d.findChild<QTableWidget*>("padTable");
    REQUIRE(table->rowCount() == 2);
    table->setCurrentCell(0, 5);
    table->item(0, 5)->setText("1,2 x 3");
    CHECK(d.type() == FootprintDialog::Type::Free);
    f = d.footprint();
    CHECK(f.pads[0].drill == 1200);
    CHECK(f.pads[0].slot == Pt{0, 900});
    CHECK_FALSE(warnings->isHidden()); // the hole is now bigger than the pad
    table->setCurrentCell(0, 4);
    table->item(0, 4)->setText("4");
    table->setCurrentCell(0, 3);
    table->item(0, 3)->setText("2,2");
    CHECK(warnings->isHidden());
    table->setCurrentCell(0, 3);
    table->item(0, 3)->setText("abc"); // not a number: stays as it was
    CHECK(d.footprint().pads[0].w == 2200);
    CHECK(table->item(0, 3)->text() == "2,2");

    // From millimetres of a row to a chip on four sides.
    d.setType(FootprintDialog::Type::SmdFourSides);
    d.findChild<QSpinBox*>("footprintPins")->setValue(32);
    CHECK(d.footprint().pads.size() == 32);
    CHECK(d.footprint().surfaceMount());
}

TEST_CASE("A KiCad file is imported, and a wrong one is explained", "[board][own]") {
    QTemporaryDir folder;
    auto write = [&](const char* name, const std::string& text) {
        QFile f(folder.filePath(name));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QByteArray::fromStdString(text));
        return f.fileName();
    };
    FootprintDialog d("J1", 2, *makeFootprint("HEADER-2"));
    CHECK_FALSE(d.importKicad(write("ruim.kicad_mod", "isto não é")));
    CHECK(d.findChild<QLabel*>("footprintNotice")->text().contains(".kicad_mod"));
    REQUIRE(d.importKicad(write("jack.kicad_mod", writeKicadFootprint(jack()))));
    CHECK(d.type() == FootprintDialog::Type::Free);
    CHECK(registerFootprint(d.footprint()) == registerFootprint(jack()));
    const QString sheet = folder.filePath("folha.pdf");
    REQUIRE(d.saveTestSheet(sheet));
    CHECK(QFileInfo(sheet).size() > 1000);
}

TEST_CASE("A footprint of the user goes in the project, in the library and back", "[board][own]") {
    Screen s("blink");
    const int d1 = s.part("D1").id;
    const auto nets = s.part("D1").padNet;
    const std::string id = registerFootprint(jack());
    s.page().useFootprint(d1, id);
    CHECK(s.part("D1").footprint == id);
    CHECK(s.part("D1").padNet == nets);
    s.view().select({{BoardItem::Part, d1}});
    QTest::qWait(20);
    CHECK(s.page().findChild<QComboBox*>("footprintBox")->currentText().contains("Jack P4"));

    // The project file carries the drawing.
    QByteArray text = SchematicFile::toJson(s.w.document()->schematic(), &s.board());
    CHECK(text.contains("encapsulamentos"));
    Schematic again;
    Board board;
    REQUIRE(SchematicFile::fromJson(text, again, nullptr, &board));
    CHECK(board.partByReference("D1")->footprint == id);
    // Changed by hand in the file: another drawing, and the part follows it.
    text.replace("(size 2.4 4)", "(size 2.6 4)");
    REQUIRE(SchematicFile::fromJson(text, again, nullptr, &board));
    CHECK(board.partByReference("D1")->footprint != id);
    CHECK(footprintOf(*board.partByReference("D1")).pads[0].w == 2600);

    // Kept with the component, swapped pins and all.
    s.w.document()->editBoard("pinos", [&](Board& b) {
        FootprintChoice c{id, b.part(d1)->pins, {}, {}};
        REQUIRE(c.pins.size() == 2);
        std::swap(c.pins.begin()->second, c.pins.rbegin()->second);
        setFootprint(b, d1, c);
        return true;
    });
    const PinMap swapped = s.part("D1").pins;
    int part = 0;
    for (const auto& p : s.w.document()->schematic().parts())
        if (p.component->reference() == "D1") part = p.id;
    REQUIRE(s.w.saveToLibrary(part, "LED com jack"));
    library::LibraryManager libs(library::Paths::standard());
    libs.load();
    std::optional<library::ComponentDef> def;
    for (const auto& lib : libs.libraries())
        for (const auto& c : lib.components)
            if (c.name == "LED com jack") def = c;
    REQUIRE(def);
    CHECK(QFile::exists(QString::fromStdString((def->folder / "footprint.kicad_mod").string())));
    const library::Variant& v = *def->variant("");
    CHECK(v.footprint == "footprint.kicad_mod");
    CHECK(v.footprintPins == swapped);

    // A part placed from the library comes with it.
    s.w.showSchematic();
    s.w.document()->edit("novo", [&](Schematic& d) {
        auto c = library::instantiate(*def, "", "D77");
        REQUIRE(c);
        d.addPart(std::move(c), {{60, 60}});
        return true;
    });
    s.w.showBoard();
    CHECK(s.part("D77").footprint == id);
    CHECK(s.part("D77").pins == swapped);
}

TEST_CASE("Create or import, from the list of the part to the board", "[board][own]") {
    Screen s("blink");
    s.view().select({{BoardItem::Part, s.part("R1").id}});
    QTest::qWait(20);
    auto* box = s.page().findChild<QComboBox*>("footprintBox");
    QTimer::singleShot(100, [] {
        auto* d = qobject_cast<FootprintDialog*>(QApplication::activeModalWidget());
        REQUIRE(d);
        d->findChild<QLineEdit*>("footprintName")->setText("Resistor de 5 W");
        type(*d, "footprintPitch", 25.4);
        QTest::mouseClick(d->findChild<QPushButton*>("primaryButton"), Qt::LeftButton);
    });
    emit box->activated(box->count() - 1);
    QTest::qWait(20);
    CHECK(footprintOf(s.part("R1")).name == "Resistor de 5 W");
    CHECK(s.pad("R1", "2").x - s.pad("R1", "1").x + s.pad("R1", "2").y - s.pad("R1", "1").y != 0);
    // Kept, and now in the list of the other parts too.
    s.view().select({{BoardItem::Part, s.part("D1").id}});
    QTest::qWait(20);
    box = s.page().findChild<QComboBox*>("footprintBox");
    CHECK(box->findText("Resistor de 5 W (meu)") >= 0);
}

TEST_CASE("The footprints of the user are files that are never overwritten", "[board][own]") {
    QTemporaryDir folder;
    OwnFootprints own;
    own.setFolder(folder.filePath("encapsulamentos"));
    CHECK(own.ids().empty());
    CHECK_FALSE(QFile::exists(own.folder())); // looking does not create anything
    QString error;
    const QString first = own.save(jack(), &error);
    REQUIRE(QFileInfo(first).fileName() == "Jack P4.kicad_mod");
    CHECK(own.save(jack(), &error) == first);
    Footprint other = jack();
    other.pads[0].w = 2600;
    CHECK(QFileInfo(own.save(other, &error)).fileName() == "Jack P4 (2).kicad_mod");
    CHECK(own.ids().size() == 2);
    other.name = "../../fora";
    CHECK(QFileInfo(own.save(other, &error)).absolutePath() == QFileInfo(own.folder()).absoluteFilePath());
}

// Pictures for the guide: SIMC_SHOTS=folder test_board "[.pictures]"
TEST_CASE("The current of the simulation makes the tracks wider", "[board][current]") {
    Screen s("supply-board");
    auto* tabs = s.page().findChild<QTabWidget*>();
    auto* table = s.page().findChild<QTableWidget*>("currentTable");
    REQUIRE(table);
    const auto row = [&](const char* net) {
        for (int i = 0; i < table->rowCount(); ++i)
            if (table->item(i, 0)->text() == net) return i;
        FAIL("no net " << net);
        return -1;
    };
    tabs->setCurrentIndex(3);
    CHECK(table->item(row("vout"), 1)->text() == QString::fromUtf8("—"));
    s.page().findChild<QPushButton*>("measureCurrents")->click();
    s.finish();
    // 5 V over 330 Ω and a red LED: about 10 mA in the regulator.
    REQUIRE(s.board().currents.count("vout"));
    CHECK(s.board().currents.at("vout").simulated > 0.007);
    CHECK(s.board().currents.at("vout").simulated < 0.012);
    CHECK(s.board().currentOf("vout") == 2 * s.board().currents.at("vout").simulated);
    CHECK(s.board().widthFor("vout") == s.board().rules.track);

    // What the person knows goes in by hand, in any of the usual forms.
    table->item(row("vout"), 2)->setText("1,5 A");
    REQUIRE(s.board().currents.at("vout").typed == 1.5);
    CHECK(s.board().widthFor("vout") == 550);
    table->item(row("vout"), 2)->setText("muita");
    QTest::qWait(20);
    CHECK(s.board().currents.at("vout").typed == 1.5);
    CHECK(table->item(row("vout"), 2)->text() == "1,5 A");
    s.page().findChild<QDoubleSpinBox*>("currentFactor")->setValue(4);
    CHECK(s.board().currentOf("vout") == 1.5);
    CHECK(s.board().currentOf("vin") == 4 * s.board().currents.at("vin").simulated);

    s.page().findChild<QDoubleSpinBox*>("currentFactor")->setValue(2);
    s.page().makeBoard();
    s.finish();
    for (const auto& t : s.board().tracks)
        if (t.net == "vout" && distance(t.a, t.b) > 3000) CHECK(t.width == 550);
    s.shot("corrente");
    for (const auto& t : s.board().tracks)
        if (t.net == "vout") s.view().select({{BoardItem::Track, t.id}});
    QTest::qWait(20);
    REQUIRE(s.page().findChild<QLabel*>("trackHolds"));
    CHECK(s.page().findChild<QLabel*>("trackHolds")->text().contains("1,5 A"));
    table->item(row("vout"), 2)->setText("");
    CHECK(!s.board().currents.at("vout").typed);
    s.w.document()->boardStack()->undo();
    CHECK(s.board().currents.at("vout").typed == 1.5);
}

TEST_CASE("Pictures of the board screen", "[.pictures]") {
    {
        Screen s("lcd");
        s.w.document()->editBoard("terra", [](Board& b) {
            b.fill[1] = "0";
            return true;
        });
        s.page().makeBoard();
        s.finish();
        s.shot("lcd-terra");
        s.view().highlight("0");
        s.shot("lcd-gnd");
        s.view().highlight({});
        s.w.resize(1024, 600);
        s.shot("lcd-pequena");
    }
    {
        Screen s("lcd");
        s.w.document()->editBoard("casa", [](Board& b) {
            b.rules = Rules::homeMade();
            return true;
        });
        s.page().makeBoard();
        s.finish();
        s.shot("lcd-casa");
        const QString keep = qEnvironmentVariable("SIMC_SHOTS");
        s.page().exportAs(BoardPage::Export::Home, keep + "/casa.pdf");
        s.page().findChild<QTabWidget*>()->setCurrentIndex(2);
        s.w.document()->editBoard("erros", [&](Board& b) {
            b.movePart(b.partByReference("RV1") ? b.partByReference("RV1")->id : b.parts.back().id, {mm(12), 0});
            b.refreshNets();
            return true;
        });
        s.shot("lcd-avisos");
    }
    {
        Screen s("counter");
        s.shot("contador");
    }
    {
        const QString keep = qEnvironmentVariable("SIMC_SHOTS");
        auto grab = [&](FootprintDialog& d, const char* name) {
            d.show();
            QTest::qWait(60);
            d.grab().save(keep + '/' + name + ".png");
        };
        Screen s("blink");
        FootprintDialog d("C1", 2, *makeFootprint("C-DISC"), &s.w);
        d.findChild<QLineEdit*>("footprintName")->setText("Capacitor de poliéster, 5 mm");
        type(d, "footprintPitch", 5);
        type(d, "footprintLead", 0.6);
        type(d, "footprintBodyWidth", 7.2);
        type(d, "footprintBodyHeight", 2.5);
        grab(d, "encapsulamento-furos");
        d.saveTestSheet(keep + "/folha.pdf");
        FootprintDialog q("U1", 32, *makeFootprint("DIP-28"), &s.w);
        q.setType(FootprintDialog::Type::SmdFourSides);
        q.findChild<QLineEdit*>("footprintName")->setText("TQFP-32");
        type(q, "footprintPitch", 0.8);
        type(q, "footprintSpan", 9);
        type(q, "footprintLead", 0.45);
        type(q, "footprintFoot", 0.6);
        type(q, "footprintBodyWidth", 7);
        type(q, "footprintBodyHeight", 7);
        grab(q, "encapsulamento-smd");
        type(q, "footprintPitch", 0.5);
        grab(q, "encapsulamento-aviso");
        s.page().useFootprint(s.part("D1").id, registerFootprint(jack()));
        s.view().select({{BoardItem::Part, s.part("D1").id}});
        s.shot("encapsulamento-na-placa");
    }
}

TEST_CASE("Many figures make one outline", "[board][outline]") {
    Screen s("supply-board");
    const auto button = [&](const char* name) { return s.page().findChild<QToolButton*>(name); };
    auto* answer = s.page().findChild<QLabel*>("commandAnswer");
    const auto rectangle = [&](Pt a, Pt b) {
        button("outlineREC")->click();
        s.click(a);
        s.click(b);
    };
    s.w.document()->editBoard("tamanho", [](Board& b) {
        b.outline = {0, 0, mm(100), mm(80)};
        return true;
    });
    s.page().findChild<QAction*>("outlineTool")->trigger();
    s.view().fitToView();
    QTest::qWait(50);
    // A second figure never takes the first away.
    rectangle({mm(20), mm(20)}, {mm(50), mm(50)});
    CHECK(s.board().outline.width() == mm(100));
    REQUIRE(s.board().figures.size() == 1);
    CHECK(answer->text().contains("maior figura"));
    CHECK(std::any_of(s.view().issues().begin(), s.view().issues().end(), [](const BoardIssue& i) { return i.code == BoardIssueCode::LooseFigures && !i.serious; }));
    // Without the first, it is the board.
    button("outlineE")->click();
    CHECK(button("outlineE")->isChecked());
    s.click({mm(80), 0});
    CHECK(s.board().figures.empty());
    CHECK(s.board().outline.width() == mm(30));
    button("outlineU")->click();
    CHECK(s.board().figures.size() == 1);

    // A rectangle, a circle on its side and a line across a corner.
    button("outlineDEL")->click();
    CHECK(s.board().bare);
    CHECK(s.board().figures.empty());
    rectangle({mm(10), mm(20)}, {mm(70), mm(60)});
    button("outlineC")->click();
    s.click({mm(70), mm(40)});
    s.click({mm(82), mm(40)});
    button("outlineL")->click();
    s.click({mm(5), mm(40)});
    s.click({mm(35), mm(10)});
    QTest::mouseClick(&s.view(), Qt::RightButton, {}, s.at({mm(35), mm(10)})); // ends open
    CHECK(s.board().figures.size() == 2);
    const Board back = BoardFile::fromJson(BoardFile::toJson(s.board()));
    CHECK(back.figures == s.board().figures);
    s.shot("contorno-figuras");
    button("outlineTR")->click();
    CHECK(button("outlineTR")->isChecked());
    s.hover({mm(59), mm(35)});
    s.shot("contorno-cortar");
    s.click({mm(58), mm(40)}); // the circle, inside
    s.click({mm(70), mm(40)}); // the side, inside the circle
    CHECK(!s.board().bare);
    CHECK(std::abs(s.board().outline.x1 - mm(82)) < 5);
    s.click({mm(10), mm(20)}); // the corner, outside the line
    CHECK(s.board().bare);
    CHECK(answer->text().contains("vermelho"));
    s.shot("contorno-cortar-pontas");
    s.click({mm(7), mm(38)});
    s.click({mm(33), mm(12)});
    CHECK(!s.board().bare);
    CHECK(s.board().figures.empty());
    CHECK(!crossedEdge(s.board()));
    s.shot("contorno-cortado");
    s.click({mm(40), mm(5)}); // on nothing
    CHECK(answer->text().contains("Clique"));
    QTest::keyClick(&s.view(), Qt::Key_Return);
    CHECK(!button("outlineTR")->isChecked());

    // Three lines that hold on to the board, one of them too short.
    button("outlineDEL")->click();
    rectangle({mm(10), mm(30)}, {mm(70), mm(60)});
    button("outlineL")->click();
    s.click({mm(20), mm(24)});
    s.click({mm(20), mm(10)});
    s.click({mm(40), mm(10)});
    s.click({Coord(mm(40.3)), Coord(mm(30.2))}); // near the side: on it
    REQUIRE(s.view().pen().size() == 4);
    CHECK(s.view().pen().back().at == Pt{mm(40), mm(30)});
    QTest::keyClick(&s.view(), Qt::Key_Return);
    REQUIRE(s.board().figures.size() == 1);
    button("outlineEX")->click();
    s.hover({mm(20), mm(22)});
    s.shot("contorno-estender");
    s.click({mm(50), mm(60)}); // closed: nothing to extend
    CHECK(answer->text().contains("fechada"));
    s.click({mm(20), mm(22)});
    button("outlineTR")->click();
    s.click({mm(30), mm(30)});
    CHECK(s.board().figures.empty());
    CHECK(s.board().outline.y0 == mm(10));
    CHECK(s.board().corners.size() == 8);

    // With more than one, moving asks which.
    button("outlineC")->click();
    s.click({mm(85), mm(20)});
    s.click({mm(85), mm(26)});
    button("outlineM")->click();
    CHECK(s.page().findChild<QLabel*>("commandPrompt")->text().contains("figura"));
    s.click({mm(79), mm(20)});
    s.click({mm(85), mm(20)});
    s.click({mm(85), mm(50)});
    REQUIRE(s.board().figures.size() == 1);
    CHECK(std::abs(figureBox(s.board().figures[0]).center().y - mm(50)) < 5);
    CHECK(s.board().outline.y0 == mm(10)); // the board stayed
    button("outlineRO")->click();
    s.click({mm(40), mm(60)});
    QTest::keyClicks(s.page().findChild<QLineEdit*>("commandLine"), "90");
    QTest::keyClick(s.page().findChild<QLineEdit*>("commandLine"), Qt::Key_Return);
    CHECK(s.board().outline.width() == mm(50));
    CHECK(s.board().figures.size() == 1);

    // A line half drawn is kept by the next command.
    button("outlineL")->click();
    s.click({mm(90), mm(70)});
    s.click({mm(98), mm(75)});
    button("outlineE")->click();
    CHECK(s.board().figures.size() == 2);
}

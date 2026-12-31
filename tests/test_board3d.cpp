// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The 3D view of the board: the solids, how they stand on the board, the
// picture and the window.

#include "Board3DWindow.h"
#include "BoardPage.h"
#include "BoardView.h"
#include "EditorDocument.h"
#include "Language.h"
#include "MainWindow.h"
#include "BoardText.h"
#include "FootprintGallery.h"
#include "SchematicFile.h"

#include "simc/core/BoxPart.h"
#include "simc/core/ComponentFactory.h"
#include "simc/pcb/FootprintChoice.h"
#include "simc/pcb/Gerber.h"
#include "simc/pcb/Model3D.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QListWidget>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUndoStack>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <set>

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
    return Catch::Session().run(argc, argv);
}

namespace {

// No leg at all: a USB-C has flat contacts and a shell with legs.
bool withoutLegs(const Footprint& f) {
    return std::all_of(f.pads.begin(), f.pads.end(), [](const Pad& p) { return p.drill == 0; });
}

std::vector<std::string> allFootprints() {
    auto ids = fixedFootprints();
    for (const char* more : {"DIP-8", "DIP-28", "DIP-40", "SOIC-8", "HEADER-4", "HEADER2-10", "SOCKET-4", "SOCKET2-6", "JST-XH-3", "JST-PH-2", "TERMINAL-2", "TERMINAL-3", "MODULE-30-25.4", "MODULE-16-15.24", "DIP-8S", "DIP-28S", "DIP-40S", "SOIC-8W", "SOIC-20W", "HEADERA-4", "TERMINAL35-2", "TERMINAL35-3"}) ids.push_back(more);
    Footprint own;
    own.name = "jack";
    own.body = {-4500, -7000, 4500, 7000};
    own.courtyard = own.body.grown(250);
    own.pads = {{"1", {0, -6000}, 4000, 2000, Pad::Form::Oval, 1000, true, {1000, 0}}, {"2", {0, 0}, 2000, 4000, Pad::Form::Oval, 1000, true, {0, 1000}}};
    ids.push_back(registerFootprint(own));
    return ids;
}

BoardPart partWith(const std::string& footprint) {
    BoardPart p;
    p.id = 1;
    p.reference = "X1";
    p.footprint = footprint;
    return p;
}

// Holes of the part where solids go through the middle of the board.
void checkLegs(const Board& b, const Mesh& mesh) {
    const auto copper = b.copper();
    for (const Triangle3& t : mesh) {
        if (!t.part) continue;
        // Points of the edges in the middle of the board.
        for (int i = 0; i < 3; ++i) {
            const Vec3 p = t.p[i], q = t.p[(i + 1) % 3];
            const float z = float(kBoardThickness / 2);
            if ((p.z < z) == (q.z < z)) continue;
            const Vec3 at = p + (q - p) * ((z - p.z) / (q.z - p.z));
            const Pt where{mm(at.x), mm(at.y)};
            const bool inHole = std::any_of(copper.begin(), copper.end(), [&](const Copper& c) { return c.drill && gap(c.hole(), where) <= 5; });
            if (!inHole) FAIL("a leg misses the hole at " << at.x << ", " << at.y);
        }
    }
}

struct Screen {
    MainWindow w;
    explicit Screen(const char* example, bool make = true) {
        w.resize(1366, 768);
        w.openExample(example);
        w.show();
        QTest::qWait(20);
        w.showBoard();
        if (make) {
            page().makeBoard();
            QSignalSpy done(&page(), &BoardPage::workFinished);
            if (page().isWorking()) REQUIRE(done.wait(60000));
        }
        QTest::qWait(20);
    }
    BoardPage& page() { return *w.boardPage(); }
    const Board& board() { return w.document()->board(); }
    Board3DWindow& open(int width = 1000, int height = 680) {
        auto* s = page().show3D();
        s->resize(width, height);
        QTest::qWait(30);
        return *s;
    }
};

// Where a point of the board is on the screen.
QPointF onScreen(const Board3DView& v, Vec3 p) {
    const auto a = Renderer3D::axes(v.camera());
    const Vec3 d = p - v.scene().middle - v.camera().pan;
    const double far = 4.2 * v.scene().radius, k = Renderer3D::scale(v.scene(), v.camera(), v.size()) * far / (far - d.dot(a.back));
    return {v.width() / 2.0 + d.dot(a.right) * k, v.height() / 2.0 - d.dot(a.up) * k};
}

bool near(QColor a, QColor b, int most) {
    return std::abs(a.red() - b.red()) <= most && std::abs(a.green() - b.green()) <= most && std::abs(a.blue() - b.blue()) <= most;
}

} // namespace

TEST_CASE("Resistors show their value", "[3d]") {
    const std::uint32_t black = 0x17181a, brown = 0x6b3d1e, red = 0xcf2b26, orange = 0xe8792b, yellow = 0xeccb35, green = 0x2f9a4a, violet = 0x7d469e,
                        white = 0xf1f1ee, gold = 0xc9a13b;
    using Bands = std::vector<std::uint32_t>;
    CHECK(resistorBands(220) == Bands{red, red, brown, gold});
    CHECK(resistorBands(1000) == Bands{brown, black, red, gold});
    CHECK(resistorBands(4700) == Bands{yellow, violet, red, gold});
    CHECK(resistorBands(10e3) == Bands{brown, black, orange, gold});
    CHECK(resistorBands(1.5) == Bands{brown, green, gold, gold});
    CHECK(resistorBands(4990) == Bands{yellow, white, white, brown, brown}); // 1 %: three digits
    CHECK(resistorBands(0).empty());
    CHECK(resistorBands(-5).empty());
    CHECK(resistorBands(1e15).empty());
    CHECK(resistorCode(10e3) == "103");
    CHECK(resistorCode(220) == "221");
    CHECK(resistorCode(47) == "470");
    CHECK(resistorCode(4.7) == "4R7");
    CHECK(capacitorCode(100e-9) == "104");
    CHECK(capacitorCode(22e-12) == "220");
    CHECK(capacitorCode(4.7e-9) == "472");
    CHECK(capacitorCode(8e-12) == "8");
}

TEST_CASE("Every footprint has a body that fits it", "[3d]") {
    for (const auto& id : allFootprints()) {
        CAPTURE(id);
        const BoardPart p = partWith(id);
        const Footprint& f = footprintOf(p);
        const Mesh m = partModel(p, {4700.0, 1, "NOME"});
        if (id == "HOLE-3.2") {
            CHECK(m.empty());
            continue;
        }
        REQUIRE(m.size() > 12);
        CHECK(m.size() < 20000);
        float low = 0, high = 0, reach = 0;
        const Box room = f.courtyard;
        for (const Triangle3& t : m)
            for (int i = 0; i < 3; ++i) {
                const Vec3 q = t.p[i];
                REQUIRE((std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z)));
                REQUIRE(std::fabs(t.n[i].length() - 1) < 0.01f);
                low = std::min(low, q.z), high = std::max(high, q.z);
                const float out = id == "POT-16H" ? 17 : 0; // the shaft goes over the edge, well above the board
                const float pins = id == "HEADERA-4" ? 6 : 0; // and the pins
                if (out && q.y > float(toMm(room.y1))) CHECK(q.z > 3.5f);
                reach = std::max({reach, float(toMm(room.x0)) - q.x, q.x - float(toMm(room.x1)) - pins, float(toMm(room.y0)) - q.y, q.y - float(toMm(room.y1)) - out});
            }
        CHECK(high > 0.4f);
        CHECK(high < 30);
        CHECK(reach < 1.1f); // the knob of a potentiometer and a plug may hang over
        if (withoutLegs(f)) CHECK(low > -0.01f);
        else CHECK(low < -kBoardThickness); // to be soldered on the other side
    }
}

TEST_CASE("Legs go through the holes however the part is turned", "[3d]") {
    for (const auto& id : allFootprints())
        for (int turn = 0; turn < 4; ++turn)
            for (Side side : {Side::Top, Side::Bottom}) {
                CAPTURE(id, turn, int(side));
                Board b;
                BoardPart p = partWith(id);
                p.pos = {mm(30), mm(20)};
                p.rotation = turn;
                p.side = side;
                b.parts.push_back(p);
                const Mesh m = boardModel(b);
                checkLegs(b, m);
                if (id == "HOLE-3.2") continue;
                const ModelHeights h = modelHeights(m);
                if (withoutLegs(footprintOf(p))) CHECK((side == Side::Top ? h.below : h.above) < 0.01);
                CHECK((side == Side::Top ? h.above : h.below) > 0.4);
            }
}

TEST_CASE("On a one-sided board, what crosses over is a wire", "[3d]") {
    Board b;
    b.rules = Rules::homeMade();
    b.outline = {0, 0, mm(30), mm(20)};
    b.addVia({mm(5), mm(10)}, "n1");
    b.addVia({mm(25), mm(10)}, "n1");
    const ModelHeights flat = modelHeights(boardModel(b, {false, {}}));
    CHECK(flat.above == 0);
    b.addTrack(Side::Top, {mm(5), mm(10)}, {mm(25), mm(10)}, 800, "n1");
    const Mesh m = boardModel(b);
    const ModelHeights h = modelHeights(m);
    CHECK(h.above > 0.5); // over the board
    CHECK(h.above < 1.2);
    CHECK(h.below > 0.5); // and soldered below
    // It is not drawn as copper on the top.
    const QImage top = Board3DWindow::face(b, Side::Top, Board3DWindow::paint("green"), true);
    CHECK(top.pixelColor(top.width() / 2, top.height() / 2) == top.pixelColor(top.width() / 2, 5));
}

TEST_CASE("The picture shows the board as it is", "[3d]") {
    Screen s("blink");
    auto& window = s.open();
    auto& view = *window.view();
    window.setPartsShown(false);
    const Board& b = s.board();
    const auto paint = Board3DWindow::paint("green");
    const float top = float(kBoardThickness);

    view.look(0, 90);
    QImage im = view.picture(view.size());
    int seen = 0;
    for (const Copper& c : b.copper()) {
        if (c.kind != Copper::Kind::Pad || !c.drill || !c.plated) continue;
        // Through the hole the background is seen, and beside it the tin.
        const Vec3 mid{float(toMm(c.at.x)), float(toMm(c.at.y)), top};
        const QPointF hole = onScreen(view, mid), pad = onScreen(view, mid + Vec3{float(toMm(c.drill / 2 + (c.shape.bounds().width() - c.drill) / 4)), 0, 0});
        const QColor dark = im.pixelColor(hole.toPoint()), tin = im.pixelColor(pad.toPoint());
        CHECK(dark.lightness() < 80);
        CHECK(tin.lightness() > 140);
        CHECK(tin.saturation() < 40);
        ++seen;
    }
    CHECK(seen > 4);

    // Below, left and right are swapped, as when the board is turned over.
    const Copper first = b.copper().front();
    const Vec3 mid{float(toMm(first.at.x)), float(toMm(first.at.y)), top / 2};
    const QPointF above = onScreen(view, mid);
    view.look(180, -90);
    const QPointF below = onScreen(view, mid);
    CHECK(std::fabs((above.x() - view.width() / 2.0) + (below.x() - view.width() / 2.0)) < 2);
    CHECK(std::fabs(above.y() - below.y()) < 2);
    im = view.picture(view.size());
    for (const Track& t : b.tracks) {
        if (t.side != Side::Bottom || distance(t.a, t.b) < 3000) continue;
        const Pt m{(t.a.x + t.b.x) / 2, (t.a.y + t.b.y) / 2};
        const auto all = b.copper(); // not where the track meets a pad or a hole
        if (std::any_of(all.begin(), all.end(), [&](const Copper& k) { return k.kind != Copper::Kind::Track && gap(k.shape, m) < 300; })) continue;
        const QColor c = im.pixelColor(onScreen(view, {float(toMm(m.x)), float(toMm(m.y)), 0}).toPoint());
        CAPTURE(m.x, m.y, c.name().toStdString());
        CHECK(near(c, QColor(paint.copper), 45));
    }
}

TEST_CASE("Parts are found with the mouse", "[3d]") {
    Screen s("blink");
    auto& window = s.open();
    auto& view = *window.view();
    view.look(0, 90);
    for (const BoardPart& p : s.board().parts) {
        const Box body = p.toBoard(footprintOf(p).body);
        const QPointF at = onScreen(view, {float(toMm(body.center().x)), float(toMm(body.center().y)), float(kBoardThickness + 1)});
        CAPTURE(p.reference);
        CHECK(view.partAt(at) == p.id);
        // A click chooses it on the board, too.
        QTest::mouseClick(&view, Qt::LeftButton, {}, at.toPoint());
        CHECK(s.page().view()->selection() == std::set<BoardRef>{{BoardItem::Part, p.id}});
    }
    CHECK(!view.partAt({2, 2}));
    window.setPartsShown(false);
    for (int x = 0; x < view.width(); x += 40) CHECK(view.partAt({double(x), view.height() / 2.0}).value_or(0) == 0);
}

TEST_CASE("The window turns, comes closer and follows the board", "[3d]") {
    Screen s("blink", false);
    QTest::keyClick(&s.page(), Qt::Key_F7);
    auto& window = s.open();
    REQUIRE(window.isVisible());
    CHECK(s.page().show3D() == &window); // only one
    auto& view = *window.view();
    const Camera3D before = view.camera();
    QTest::mousePress(&view, Qt::LeftButton, {}, {200, 200});
    QMouseEvent move(QEvent::MouseMove, QPointF(260, 240), view.mapToGlobal(QPointF(260, 240)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &move);
    QTest::mouseRelease(&view, Qt::LeftButton, {}, {260, 240});
    CHECK(view.camera().yaw < before.yaw);
    CHECK(view.camera().pitch > before.pitch);

    QTest::keyClick(&view, Qt::Key_3);
    CHECK(QTest::qWaitFor([&] { return view.camera().pitch == -90; }));
    QTest::keyClick(&view, Qt::Key_1);
    CHECK(QTest::qWaitFor([&] { return view.camera().pitch == before.pitch && !view.flying(); }));
    QTest::keyClick(&view, Qt::Key_P);
    CHECK(modelHeights(view.scene().mesh).above == 0);
    QTest::keyClick(&view, Qt::Key_P);
    CHECK(modelHeights(view.scene().mesh).above > 1);

    // What is under the mouse stays under it.
    const Vec3 corner{float(toMm(s.board().outline.x0)), float(toMm(s.board().outline.y0)), float(kBoardThickness)};
    view.look(0, 90);
    const QPointF at = onScreen(view, corner);
    const double whole = view.camera().zoom;
    CHECK(view.rect().contains(at.toPoint()));
    QWheelEvent wheel(at, view.mapToGlobal(at), {}, {0, 240}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(&view, &wheel);
    CHECK(view.camera().zoom > whole * 1.3);
    CHECK((onScreen(view, corner) - at).manhattanLength() < 4);

    const std::size_t triangles = view.scene().mesh.size();
    const int gone = s.board().parts.front().id;
    REQUIRE(s.w.document()->editBoard("tirar", [&](Board& b) { return b.remove({BoardItem::Part, gone}); }));
    CHECK(QTest::qWaitFor([&] { return view.scene().mesh.size() < triangles; }));

    auto* colour = window.findChild<QComboBox*>("boardColour");
    REQUIRE(colour);
    CHECK(colour->isEnabled());
    colour->setCurrentIndex(colour->findData("blue"));
    CHECK(near(view.scene().pictures[0].levels[0].pixelColor(3, 3), QColor(Board3DWindow::paint("blue").mask), 3));
    s.w.document()->editBoard("casa", [](Board& b) {
        b.rules = Rules::homeMade();
        return true;
    });
    CHECK(QTest::qWaitFor([&] { return !colour->isEnabled(); }));

    QTemporaryDir folder;
    CHECK(window.saveImage(folder.filePath("placa.png")));
    const QImage saved(folder.filePath("placa.png"));
    CHECK(saved.width() == 2000);

    // Another circuit: its board, in the same window.
    s.w.openExample("lcd");
    s.w.showBoard();
    CHECK(QTest::qWaitFor([&] {
        return colour->isEnabled() && view.scene().pictures[0].area.width() == toMm(s.board().outline.width());
    }));
    CHECK(near(view.scene().pictures[0].levels[0].pixelColor(3, 3), QColor(Board3DWindow::paint("blue").mask), 3));
    QTest::keyClick(&window, Qt::Key_Escape);
    CHECK(!window.isVisible());
}

TEST_CASE("The cube shows and chooses the view", "[3d]") {
    using Spot = OrientationCube::Spot;
    using Kind = Spot::Kind;
    const QSize area(800, 600);
    // From several places, every visible part of the cube leads to the view
    // that looks at it, and all 26 are reachable.
    std::set<std::array<int, 3>> found;
    for (const auto& [yaw, pitch] : {std::pair{-28.0, 42.0}, {152.0, -42.0}, {62.0, 20.0}, {-118.0, 20.0}, {0.0, 90.0}, {0.0, 0.0}}) {
        const Camera3D c{yaw, pitch, 1, {}};
        const Vec3 back = Renderer3D::axes(c).back;
        for (int y = 0; y < 170; y += 2)
            for (int x = area.width() - 170; x < area.width(); x += 2) {
                const Spot s = OrientationCube::spotAt(area, c, QPointF(x, y));
                if (s.kind != Kind::View) continue;
                found.insert({s.x, s.y, s.z});
                const auto v = OrientationCube::viewOf(s, c);
                const Vec3 to = Renderer3D::axes({v.yaw, v.pitch, 1, {}}).back;
                const float n = std::sqrt(float(s.x * s.x + s.y * s.y + s.z * s.z));
                CHECK((to - Vec3{s.x / n, s.y / n, s.z / n}).length() < 1e-4f);
                CHECK(std::max({s.x * back.x, s.y * back.y, s.z * back.z}) > 0); // on a face that is seen
            }
    }
    CHECK(found.size() == 26);
    CHECK(!OrientationCube::spotAt(area, {}, {300, 300}));

    // The arrows go to the next face, and back.
    const Camera3D front{0, 0, 1, {}}, top{0, 90, 1, {}}, right{90, 0, 1, {}};
    auto goes = [](Kind k, const Camera3D& from, double yaw, double pitch) {
        const auto v = OrientationCube::viewOf({k}, from);
        return std::abs(std::remainder(v.yaw - yaw, 360.0)) < 1e-3 && std::abs(v.pitch - pitch) < 1e-3;
    };
    CHECK(goes(Kind::Right, front, 90, 0));
    CHECK(goes(Kind::Left, right, 0, 0));
    CHECK(goes(Kind::Up, front, 0, 90));
    CHECK(goes(Kind::Down, top, 0, 0));
    CHECK(goes(Kind::Right, top, 90, 0));
    CHECK(goes(Kind::SpinRight, top, 90, 90));

    Screen s("blink", false);
    auto& window = s.open();
    auto& view = *window.view();
    const QPoint cube(view.width() - 80, 80);
    auto arrived = [&](double yaw, double pitch) {
        return QTest::qWaitFor([&] { return !view.flying() && std::abs(std::remainder(view.camera().yaw - yaw, 360.0)) < 1e-3 && std::abs(view.camera().pitch - pitch) < 1e-3; });
    };
    auto drag = [&](Qt::MouseButton button, Qt::KeyboardModifiers keys, QPoint from, QPoint to) {
        QTest::mousePress(&view, button, keys, from);
        QMouseEvent move(QEvent::MouseMove, QPointF(to), view.mapToGlobal(QPointF(to)), Qt::NoButton, button, keys);
        QApplication::sendEvent(&view, &move);
        QTest::mouseRelease(&view, button, keys, to);
    };
    view.look(0, 0);
    QTest::mouseClick(&view, Qt::LeftButton, {}, cube - QPoint(0, 48)); // the arrow above
    CHECK(arrived(0, 90));
    QTest::mouseClick(&view, Qt::LeftButton, {}, cube + QPoint(30, 30)); // a corner
    CHECK(arrived(45, 35.2644));
    QTest::mouseClick(&view, Qt::LeftButton, {}, cube - QPoint(62, 60)); // the house
    CHECK(arrived(-28, 42));

    // Dragging the cube turns; no part is chosen under it.
    int chosen = 0;
    QObject::connect(&view, &Board3DView::clicked, [&] { ++chosen; });
    drag(Qt::LeftButton, {}, cube, cube + QPoint(40, 0));
    CHECK(view.camera().yaw < -28);
    CHECK(chosen == 0);

    // The wheel button: moves, turns with Shift, and twice shows everything.
    view.look(-28, 42);
    const double whole = view.camera().zoom;
    drag(Qt::MiddleButton, {}, {200, 200}, {260, 230});
    CHECK(view.camera().yaw == -28);
    CHECK(view.camera().pan.length() > 1);
    drag(Qt::MiddleButton, Qt::ShiftModifier, {200, 200}, {260, 230});
    CHECK(view.camera().yaw != -28);
    const double yaw = view.camera().yaw, pitch = view.camera().pitch;
    QTest::mouseDClick(&view, Qt::MiddleButton, {}, {200, 200});
    CHECK(arrived(yaw, pitch));
    CHECK(view.camera().pan.length() == 0);
    drag(Qt::RightButton, {}, {200, 200}, {260, 230});
    CHECK(view.camera().pan.length() > 1);
    QTest::keyClick(&view, Qt::Key_Home);
    CHECK(arrived(-28, 42));
    CHECK(std::abs(view.camera().zoom - whole) < 1e-6);
}

TEST_CASE("Copper only on the top: the wires go below", "[3d]") {
    Board b;
    b.rules = Rules::homeMade();
    b.rules.copper = Side::Top;
    b.outline = {0, 0, mm(30), mm(20)};
    b.addVia({mm(5), mm(10)}, "n1");
    b.addVia({mm(25), mm(10)}, "n1");
    b.addTrack(Side::Bottom, {mm(5), mm(10)}, {mm(25), mm(10)}, 800, "n1");
    const ModelHeights h = modelHeights(boardModel(b));
    CHECK(h.below > 0.5);
    CHECK(h.below < 1.2);
    CHECK(h.above > 0.5); // soldered above
    const QImage bottom = Board3DWindow::face(b, Side::Bottom, Board3DWindow::paint("green"), true);
    CHECK(bottom.pixelColor(bottom.width() / 2, bottom.height() / 2) == bottom.pixelColor(bottom.width() / 2, 5));
}

TEST_CASE("The whole board fits, whatever its shape", "[3d]") {
    EditorDocument doc;
    Board b;
    b.started = true;
    Board3DWindow w(&doc, nullptr);
    w.resize(900, 500);
    w.show();
    auto& view = *w.view();
    for (const Box& o : {Box{0, 0, mm(20), mm(150)}, Box{0, 0, mm(150), mm(20)}, Box{mm(-300), mm(50), mm(-290), mm(60)}}) {
        b.outline = o;
        doc.setBoard(b);
        REQUIRE(QTest::qWaitFor([&] { return view.scene().pictures[0].area.width() == toMm(o.width()) && view.scene().pictures[0].area.left() == toMm(o.x0); }));
        for (const auto& [yaw, pitch] : {std::pair{0, 90}, {180, -90}, {-28, 42}, {90, 10}}) {
            view.look(yaw, pitch);
            double wide = 0;
            for (Coord x : {o.x0, o.x1})
                for (Coord y : {o.y0, o.y1}) {
                    const QPointF at = onScreen(view, {float(toMm(x)), float(toMm(y)), 0});
                    CHECK(view.rect().contains(at.toPoint()));
                    wide = std::max({wide, std::fabs(at.x() / view.width() - 0.5), std::fabs(at.y() / view.height() - 0.5)});
                }
            CHECK(wide > 0.35); // and it is not tiny
        }
    }
}

// How long a frame takes: test_board3d "[.speed]"
TEST_CASE("Speed of the 3D view", "[.speed]") {
    Screen s("lcd");
    QElapsedTimer clock;
    clock.start();
    const Scene3D scene = Board3DWindow::buildScene(*s.w.document(), "green", true);
    WARN("scene " << clock.elapsed() << " ms, " << scene.mesh.size() << " triangles");
    Renderer3D r;
    for (bool fine : {false, true}) {
        clock.restart();
        for (int i = 0; i < 10; ++i) r.render(scene, {i * 36.0, 40, 1, {}}, {1300, 700}, Qt::black, Qt::black, fine);
        WARN((fine ? "still " : "turning ") << clock.elapsed() / 10.0 << " ms");
    }
}

// Pictures for the guide: SIMC_SHOTS=folder test_board3d "[.pictures]"
TEST_CASE("Pictures of the cube", "[.pictures]") {
    const QString folder = qEnvironmentVariable("SIMC_SHOTS");
    REQUIRE(!folder.isEmpty());
    Screen s("blink", false);
    auto& w = s.open(1100, 640);
    auto& view = *w.view();
    auto shot = [&](const char* name) {
        QTest::qWait(400);
        w.grab().save(folder + '/' + name + ".png");
    };
    shot("cubo-1-inicial");
    auto hover = [&](QPointF at) {
        QMouseEvent move(QEvent::MouseMove, at, view.mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &move);
    };
    hover(QPointF(view.width() - 50, 72)); // the edge between the top and the front
    shot("cubo-2-aresta");
    hover({300, 300});
    view.look(0, 0);
    shot("cubo-3-frente");
    view.look(0, 90);
    shot("cubo-4-cima");
    view.look(135, -35.2644);
    shot("cubo-5-canto-baixo");
    Screen many("counter");
    many.page().chooseSides(2);
    CHECK(QTest::qWaitFor([&] { return !many.page().isWorking(); }, 60000));
    auto& other = many.open(1100, 640);
    other.view()->look(28, -40);
    QTest::qWait(400);
    other.grab().save(folder + "/cubo-6-so-em-cima.png");
}

TEST_CASE("Every part of the library that is sold in several ways shows them", "[3d][gallery]") {
    std::size_t kinds = 0;
    for (const char* kind : {"resistor", "capacitor", "ecap", "inductor", "transformer", "diode", "zener", "schottky", "led", "diac", "npn", "pnp", "nmos", "pmos", "njf", "pjf", "scr", "triac", "bridge", "opamp", "regulator",
                             "button", "switch", "spdt", "potentiometer", "battery", "vdc", "conn-header", "conn-screw", "conn-jst"}) {
        CAPTURE(kind);
        const auto c = ComponentFactory::create(kind, "X1");
        REQUIRE(c);
        const auto choices = footprintChoices(*c);
        CHECK(choices.size() >= 2);
        std::set<std::string> looks;
        for (const auto& choice : choices) {
            CAPTURE(choice.footprint);
            const auto f = makeFootprint(choice.footprint);
            REQUIRE(f);
            const auto numbers = f->padNumbers();
            CHECK(int(choice.pins.size()) == c->pinCount());
            for (const auto& [pin, pads] : choice.pins) {
                CHECK(c->pinIndex(pin) >= 0);
                CHECK(std::find(numbers.begin(), numbers.end(), pads.substr(0, pads.find(','))) != numbers.end());
            }
            CHECK(BoardWords::footprint(choice.footprint).toStdString() != choice.footprint); // it has a name for people
            looks.insert(choice.footprint);
        }
        CHECK(looks.size() >= 2);
        ++kinds;
    }
    CHECK(kinds == 30);
}

TEST_CASE("The package is chosen in the 3D gallery", "[3d][gallery]") {
    Screen s("blink");
    auto packageOf = [&](const char* ref) {
        Board b = s.board();
        return b.partByReference(ref)->footprint;
    };
    const std::string before = packageOf("R1");
    CHECK(before == "R-AXIAL");
    bool seen = false;
    auto answer = [&](const char* wanted, bool accept) {
        QTimer::singleShot(0, [&, wanted, accept] {
            auto* g = qobject_cast<FootprintGallery*>(QApplication::activeModalWidget());
            REQUIRE(g);
            CHECK(QTest::qWaitFor([&] { return g->ready(); }, 20000));
            CHECK(g->list()->count() == int(footprintChoices(*ComponentFactory::create("resistor", "R1")).size()));
            for (int i = 0; i < g->list()->count(); ++i)
                if (g->list()->item(i)->text().contains(wanted)) g->list()->setCurrentRow(i);
            CHECK(g->view()->scene().mesh.size() > 12);
            seen = true;
            accept ? g->accept() : g->reject();
        });
    };
    answer("SMD 1206", false);
    s.page().chooseIn3D("R1");
    CHECK(seen);
    CHECK(packageOf("R1") == before);
    seen = false;
    answer("SMD 1206", true);
    s.page().chooseIn3D("R1");
    CHECK(seen);
    CHECK(packageOf("R1") == "R-1206");
    s.w.document()->boardStack()->undo();
    CHECK(packageOf("R1") == before);
}

TEST_CASE("Pictures of the gallery", "[.pictures]") {
    const QString folder = qEnvironmentVariable("SIMC_SHOTS");
    REQUIRE(!folder.isEmpty());
    for (const char* kind : {"resistor", "capacitor", "ecap", "inductor", "transformer", "diode", "led", "npn", "nmos", "bridge", "opamp", "regulator", "button", "switch", "battery", "conn-header", "conn-screw"}) {
        const auto c = ComponentFactory::create(kind, "X1");
        BoardPart p = partWith(footprintChoices(*c).front().footprint);
        p.kind = kind;
        MainWindow w;
        FootprintGallery g(p, {c->parameter("value").value_or(100e-6), 0, ""}, footprintChoices(*c), 0, &w);
        g.show();
        CHECK(QTest::qWaitFor([&] { return g.ready(); }, 20000));
        g.list()->setCurrentRow(std::min(2, g.list()->count() - 1));
        QTest::qWait(350);
        g.grab().save(folder + "/galeria-" + kind + ".png");
    }
}

TEST_CASE("Pictures of choosing the package", "[.pictures]") {
    const QString folder = qEnvironmentVariable("SIMC_SHOTS");
    REQUIRE(!folder.isEmpty());
    {
        const auto c = std::make_unique<BoxPart>("U1", chipDefinition("atmega328p"));
        BoardPart p = partWith("DIP-28");
        p.kind = c->kindId();
        MainWindow w;
        FootprintGallery g(p, {0, 0, "ATMEGA328P"}, footprintChoices(*c), 0, &w);
        g.show();
        CHECK(QTest::qWaitFor([&] { return g.ready(); }, 20000));
        g.list()->setCurrentRow(1);
        QTest::qWait(350);
        g.grab().save(folder + "/galeria-atmega.png");
    }
    {
        MainWindow w;
        w.resize(1366, 768);
        w.openExample("serial");
        w.show();
        QTest::qWait(50);
        for (const auto& part : w.document()->schematic().parts())
            if (part.component->kindId() == "led") w.schematicView()->setSelection({ItemRef{ItemType::Part, part.id}});
        QTest::qWait(300);
        w.grab().save(folder + "/variante-esquema.png");
    }
    Screen s("serial");
    const auto shot = [&](QWidget& w, const char* name) {
        QTest::qWait(300);
        w.grab().save(folder + '/' + name + ".png");
    };
    BoardRef led;
    for (const auto& p : s.board().parts)
        if (p.kind == "led") led = {BoardItem::Part, p.id};
    s.page().view()->select({led});
    shot(s.w, "variante-placa");
    shot(s.open(1100, 700), "variante-antes");
    const std::map<std::string, const char*> wanted{{"led", "LED-10"}, {"resistor", "R-1206"}, {"potentiometer", "POT-9"}};
    s.w.document()->editBoard("troca", [&](Board& b) {
        for (const auto& part : s.w.document()->schematic().parts()) {
            const Component& c = *part.component;
            const auto it = c.boxDefinition() ? wanted.end() : wanted.find(c.kindId());
            const std::string id = c.boxDefinition() ? "TQFP-32" : it == wanted.end() ? "" : it->second;
            for (const auto& choice : footprintChoices(c))
                if (choice.footprint == id) setFootprint(b, b.partByReference(c.reference())->id, choice);
        }
        return true;
    });
    s.page().makeBoard();
    QSignalSpy done(&s.page(), &BoardPage::workFinished);
    if (s.page().isWorking()) REQUIRE(done.wait(60000));
    shot(s.open(1100, 700), "variante-depois");
}

TEST_CASE("Pictures of the potentiometers", "[.pictures]") {
    const QString folder = qEnvironmentVariable("SIMC_SHOTS");
    REQUIRE(!folder.isEmpty());
    auto show = [&](std::vector<const char*> ids, double value, double width, const char* name) {
        EditorDocument doc;
        Board b;
        b.started = true;
        double x = 3, y = 3, row = 0;
        int n = 0;
        for (const char* id : ids) {
            BoardPart p = partWith(id);
            p.id = ++n;
            const Box c = footprintOf(p).courtyard;
            if (x + toMm(c.width()) > width) x = 3, y += row + 3, row = 0;
            p.pos = {mm(x) - c.x0, mm(y) - c.y0};
            x += toMm(c.width()) + 4, row = std::max(row, toMm(c.height()));
            b.parts.push_back(p);
        }
        b.outline = {0, 0, mm(width), mm(y + row + 1)};
        doc.setBoard(b);
        Scene3D scene = Board3DWindow::buildScene(doc, "green", false);
        ModelOptions with;
        with.look = [&](const BoardPart&) { return PartLook{value, 0, ""}; };
        scene.mesh = boardModel(b, with);
        const auto heights = modelHeights(scene.mesh);
        scene.middle.z = float(heights.above / 2);
        for (const Triangle3& t : scene.mesh)
            for (const Vec3& q : t.p) scene.radius = std::max(scene.radius, (q - scene.middle).length());
        for (double turn : {30.0, 205.0}) {
            Renderer3D r;
            r.render(scene, {turn, 34, 1.25, {}}, {1500, 950}, QColor(0x2a2f36), QColor(0x171a1e), true).save(folder + '/' + name + (turn < 90 ? "-1.png" : "-2.png"));
        }
    };
    show({"POT-16", "POT-9", "TRIM-3386", "TRIM-6", "POT-3296", "POT-SLIDE", "POT-16H"}, 10000, 68, "pots");
    show({"POT-16"}, 10000, 23, "pot16");
    show({"POT-16H"}, 10000, 23, "pot16h");
    for (const char* id : {"POT-16", "POT-16H"}) {
        Screen s("serial");
        if (QString(id) == "POT-16H") {
            Board b = s.board();
            REQUIRE(b.partByReference("RV1"));
            b.partByReference("RV1")->footprint = id;
            s.w.document()->setBoard(b);
            QSignalSpy done(&s.page(), &BoardPage::workFinished);
            s.page().makeBoard();
            if (s.page().isWorking()) REQUIRE(done.wait(60000));
        }
        auto& w = s.open(1280, 720);
        w.view()->look(-28, 36);
        QTest::qWait(400);
        w.grab().save(folder + "/placa-" + id + ".png");
    }
    show({"BUTTON-6", "BUTTON-12", "SLIDE", "TOGGLE", "C-DISC", "C-FILM"}, 100e-9, 42, "outras");
    show({"HC49", "HC49-S"}, 16e6, 30, "cristais");
}

TEST_CASE("Pictures of the 3D view", "[.pictures]") {
    const QString folder = qEnvironmentVariable("SIMC_SHOTS");
    REQUIRE(!folder.isEmpty());
    auto shot = [&](QWidget& w, const char* name) {
        QTest::qWait(250);
        w.grab().save(folder + '/' + name + ".png");
    };
    {
        // Every footprint on one board.
        EditorDocument doc;
        Board b;
        b.started = true;
        double x = 4, y = 4, row = 0;
        int n = 0;
        const char* const kinds[] = {"capacitor", "resistor"};
        for (const auto& id : allFootprints()) {
            BoardPart p = partWith(id);
            p.id = ++n;
            p.reference = "X" + std::to_string(n);
            p.kind = kinds[n % 2];
            const Box c = footprintOf(p).courtyard;
            if (x + toMm(c.width()) > 176) x = 4, y += row + 4, row = 0;
            p.pos = {mm(x) - c.x0, mm(y) - c.y0};
            x += toMm(c.width()) + 4, row = std::max(row, toMm(c.height()));
            b.parts.push_back(p);
        }
        b.outline = {0, 0, mm(180), mm(y + row + 4)};
        doc.setBoard(b);
        Board3DWindow w(&doc, nullptr);
        w.resize(1600, 1000);
        w.show();
        shot(w, "todas-inclinada");
        w.view()->look(0, 90);
        shot(w, "todas-cima");
        w.view()->look(35, 30);
        shot(w, "todas-lado");
        w.view()->look(200, -45);
        shot(w, "todas-baixo");
    }
    {
        // Wires over a one-sided board, close.
        EditorDocument doc;
        Board b;
        b.started = true;
        b.rules = Rules::homeMade();
        b.outline = {0, 0, mm(30), mm(20)};
        b.addVia({mm(5), mm(5)}, "n1");
        b.addVia({mm(22), mm(12)}, "n1");
        b.addTrack(Side::Top, {mm(5), mm(5)}, {mm(15), mm(5)}, 800, "n1");
        b.addTrack(Side::Top, {mm(15), mm(5)}, {mm(22), mm(12)}, 800, "n1");
        b.addTrack(Side::Bottom, {mm(5), mm(5)}, {mm(5), mm(15)}, 800, "n1");
        doc.setBoard(b);
        Board3DWindow w(&doc, nullptr);
        w.show();
        shot(w, "fio-por-cima");
    }
    for (const char* example : {"lcd", "blink", "counter"}) {
        Screen s(example);
        auto& w = s.open(1300, 720);
        const std::string name = example;
        shot(w, (name + "-1").c_str());
        w.view()->look(0, 90);
        shot(w, (name + "-2-cima").c_str());
        w.view()->look(180, -90);
        shot(w, (name + "-3-baixo").c_str());
        s.w.document()->editBoard("casa", [](Board& b) {
            b.rules = Rules::homeMade();
            return true;
        });
        s.page().makeBoard();
        QSignalSpy done(&s.page(), &BoardPage::workFinished);
        if (s.page().isWorking()) done.wait(60000);
        w.view()->look(-28, 42);
        shot(w, (name + "-4-casa").c_str());
        w.view()->look(200, -45);
        shot(w, (name + "-5-casa-baixo").c_str());
        shot(s.w, (name + "-6-tela").c_str());
    }
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// The page of the schematic: geometry, title block, file, screen and PDF.

#include "EditorDocument.h"
#include "Examples.h"
#include "MainWindow.h"
#include "NewProjectDialog.h"
#include "SchematicFile.h"
#include "SchematicPrint.h"
#include "SchematicView.h"
#include "SheetDialog.h"
#include "SheetPainter.h"
#include "Theme.h"

#include "simc/core/ComponentFactory.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QSignalSpy>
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
using Catch::Approx;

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

// SIMC_SHOTS=folder keeps the pictures, to look at them.
QString shots() { return qEnvironmentVariable("SIMC_SHOTS"); }

QString logoFile(const QString& folder) {
    QImage logo(1600, 800, QImage::Format_ARGB32);
    logo.fill(Qt::transparent);
    QPainter p(&logo);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(200, 30, 30));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPoint(400, 400), 350, 350);
    p.drawRect(850, 200, 700, 400);
    p.end();
    const QString path = folder + "/logo.png";
    logo.save(path);
    return path;
}

Schematic onSheet(Schematic s, const QString& folder) {
    DrawingSheet sheet = SheetDialog::suggested(s, QString::fromUtf8("Fonte ajustável"));
    sheet.company = "Oficina Exemplo";
    sheet.author = "Fulano";
    sheet.number = "ESQ-001";
    sheet.revision = "B";
    sheet.date = "2026-12-28";
    sheet.logo = SheetPainter::readLogo(logoFile(folder), nullptr);
    s.setSheet(sheet);
    return s;
}

QString textOf(const QString& pdf, QSizeF* mm = nullptr, int* pages = nullptr) {
    const auto doc = Poppler::Document::load(pdf);
    if (!doc) return {};
    if (pages) *pages = doc->numPages();
    const auto page = doc->page(0);
    if (mm) *mm = page->pageSizeF() * 25.4 / 72;
    return page->text(QRectF());
}

// Answers the next modal dialog of type D.
template <class D>
void whenOpen(std::function<void(D*)> fn) {
    QTimer::singleShot(0, [fn] {
        auto* d = qobject_cast<D*>(QApplication::activeModalWidget());
        REQUIRE(d);
        fn(d);
    });
}

} // namespace

TEST_CASE("sheet: sizes, frame and title block", "[sheet]") {
    DrawingSheet s;
    CHECK(s.size().w == 297);
    CHECK(s.size().h == 210);
    for (int i = 0; i < DrawingSheet::kPapers; ++i)
        for (bool landscape : {true, false}) {
            s.paper = DrawingSheet::Paper(i);
            s.landscape = landscape;
            const auto f = s.frame(), t = s.titleBlock();
            CHECK(f.x > 0);
            CHECK(f.right() < s.size().w);
            CHECK(f.bottom() < s.size().h);
            CHECK(t.x >= f.x);
            CHECK(t.right() == Approx(f.right()));
            CHECK(t.bottom() == Approx(f.bottom()));
            CHECK(t.w == Approx(180));
        }
    DrawingSheet::Paper p;
    CHECK(DrawingSheet::readPaper("A0", p));
    CHECK(p == DrawingSheet::Paper::A0);
    CHECK_FALSE(DrawingSheet::readPaper("A9", p));
}

TEST_CASE("sheet: the paper grows with the drawing, which ends in the middle", "[sheet]") {
    DrawingSheet s;
    CHECK(s.smallestPaper(20, 20) == DrawingSheet::Paper::A4);
    CHECK(s.smallestPaper(150, 60) == DrawingSheet::Paper::A3);
    CHECK(s.smallestPaper(5000, 60) == DrawingSheet::Paper::A0);
    s.centreOn(100, -50, 40, 20);
    const auto f = s.frame();
    // The middle of the frame above the title block, in grid units.
    CHECK(s.x + (f.x + f.w / 2) / s.step == Approx(120).margin(0.51));
    CHECK(s.y + (f.y + (f.h - s.titleBlock().h) / 2) / s.step == Approx(-40).margin(0.51));
}

TEST_CASE("sheet: does not change the circuit, and is kept in the file", "[sheet]") {
    QTemporaryDir folder;
    const Schematic plain = Examples::rc(), s = onSheet(plain, folder.path());
    CHECK(s.connectivity().unconnectedPins == plain.connectivity().unconnectedPins);
    CHECK(s.buildCircuit().partToComponent == plain.buildCircuit().partToComponent);
    CHECK_FALSE(SchematicFile::toJson(plain).contains("folha"));

    Schematic back;
    QString error;
    REQUIRE(SchematicFile::fromJson(SchematicFile::toJson(s), back, &error));
    const DrawingSheet &a = s.sheet(), &b = back.sheet();
    CHECK(b.shown);
    CHECK(b.paper == a.paper);
    CHECK(b.landscape == a.landscape);
    CHECK(b.step == a.step);
    CHECK((b.x == a.x && b.y == a.y));
    CHECK(b.title == a.title);
    CHECK(b.company == a.company);
    CHECK(b.author == a.author);
    CHECK(b.number == a.number);
    CHECK(b.revision == a.revision);
    CHECK(b.date == a.date);
    REQUIRE(b.logo);
    CHECK(*b.logo == *a.logo);

    // Strange values in the file do not break anything.
    QByteArray json = SchematicFile::toJson(s);
    json.replace("\"A4\"", "\"B7\"").replace("\"mm_por_passo\": 2.5", "\"mm_por_passo\": 0");
    REQUIRE(SchematicFile::fromJson(json, back, &error));
    CHECK(back.sheet().paper == DrawingSheet::Paper::A4);
    CHECK(back.sheet().step >= 0.5);
}

TEST_CASE("sheet: a logo is reduced, and a file that is no image is refused", "[sheet]") {
    QTemporaryDir folder;
    QString error;
    DrawingSheet s;
    s.logo = SheetPainter::readLogo(logoFile(folder.path()), &error);
    REQUIRE(s.logo);
    CHECK(SheetPainter::logo(s).size() == QSize(1000, 500));
    QFile other(folder.filePath("x.png"));
    REQUIRE(other.open(QIODevice::WriteOnly));
    other.write("not a picture");
    other.close();
    CHECK_FALSE(SheetPainter::readLogo(other.fileName(), &error));
    CHECK(error.contains("x.png"));
}

TEST_CASE("sheet: says what is out of the frame", "[sheet]") {
    QTemporaryDir folder;
    Schematic s = onSheet(Examples::rc(), folder.path());
    CHECK(SchematicView::outOfSheet(s).isEmpty());
    const DrawingSheet& sheet = s.sheet();
    auto add = [&](const char* name, double mmX, double mmY) {
        s.addPart(ComponentFactory::create("resistor", name), {{sheet.x + int(mmX / sheet.step), sheet.y + int(mmY / sheet.step)}});
    };
    add("R90", 2, 100);
    add("R91", sheet.titleBlock().x + 40, sheet.titleBlock().y + 20);
    add("R92", 60, 60);
    CHECK(SchematicView::outOfSheet(s) == QStringList{"R90", "R91"});
    s.setSheet({});
    CHECK(SchematicView::outOfSheet(s).isEmpty());
}

TEST_CASE("sheet: PDF at the exact size of every paper", "[sheet]") {
    QTemporaryDir folder;
    const Schematic s = onSheet(Examples::rc(), folder.path());
    for (int i = 0; i < DrawingSheet::kPapers; ++i) {
        const auto paper = DrawingSheet::Paper(i);
        const QString path = folder.filePath(QString("%1.pdf").arg(DrawingSheet::paperName(paper)));
        QString error;
        REQUIRE(SchematicPrint::pdf(s, paper, i % 2 == 0, "x", path, &error));
        QSizeF mm;
        int pages = 0;
        const QString text = textOf(path, &mm, &pages);
        INFO(path.toStdString());
        CHECK(pages == 1);
        CHECK(mm.width() == Approx(DrawingSheet::paperSize(paper, true).w).margin(0.5));
        CHECK(mm.height() == Approx(DrawingSheet::paperSize(paper, true).h).margin(0.5));
        // Real text, not a picture: the title block and the parts.
        CHECK(text.contains(DrawingSheet::paperName(paper)));
        for (const char* word : {"Fonte", "Oficina", "Fulano", "001", "2026", "R1", "C1"}) {
            INFO(word);
            CHECK(text.contains(word));
        }
        CHECK_FALSE(text.contains("CH1"));
        if (!shots().isEmpty()) QFile::copy(path, shots() + "/" + QFileInfo(path).fileName());
    }
    QString error;
    CHECK_FALSE(SchematicPrint::pdf(s, DrawingSheet::Paper::A4, true, "x", folder.filePath("no/x.pdf"), &error));
    CHECK_FALSE(error.isEmpty());
}

// A drawing with a chip, labels and a display, to look at in every theme.
TEST_CASE("sheet: pictures", "[.shots]") {
    REQUIRE_FALSE(shots().isEmpty());
    QTemporaryDir folder;
    Schematic s = onSheet(Examples::lcdAllPins(""), folder.path());
    DrawingSheet named = s.sheet();
    named.title = "LCD 16x2 com ATmega328P";
    s.setSheet(named);
    REQUIRE(SchematicPrint::pdf(s, s.sheet().paper, true, "x", shots() + "/lcd.pdf", nullptr));
    REQUIRE(SchematicPrint::pdf(s, s.sheet().paper, false, "x", shots() + "/lcd-pb.pdf", nullptr));
    for (const auto& t : Theme::all()) {
        Theme::setCurrent(t.id);
        EditorDocument doc;
        doc.reset(s);
        SchematicView view(&doc);
        view.resize(1100, 780);
        view.fitToView();
        view.grab().save(shots() + "/tema-" + t.id + ".png");
    }
    Theme::setCurrent("escuro");
}

TEST_CASE("sheet: the drawing lands on the paper where the page says", "[sheet]") {
    // One wire along a known line of the page.
    Schematic s;
    s.addWire({{40, 30}, {60, 30}});
    DrawingSheet sheet;
    sheet.shown = true;
    sheet.x = 10;
    sheet.y = 5;
    s.setSheet(sheet);
    const QImage page = SchematicPrint::preview(s, {2970, 2100}, 1, DrawingSheet::Paper::A4, false); // 10 pixels per mm
    REQUIRE(page.size() == QSize(2970, 2100));
    const auto dark = [&](double xMm, double yMm) { return qGray(page.pixel(int(xMm * 10), int(yMm * 10))) < 100; };
    CHECK(dark((50 - 10) * 2, (30 - 5) * 2));
    CHECK(dark((41 - 10) * 2, (30 - 5) * 2));
    CHECK_FALSE(dark((62 - 10) * 2, (30 - 5) * 2));
    CHECK_FALSE(dark((50 - 10) * 2, (31 - 5) * 2));
}

TEST_CASE("sheet: black and white has only greys, and the theme comes back", "[sheet]") {
    QTemporaryDir folder;
    const Schematic s = onSheet(Examples::lcdAllPins(""), folder.path());
    Theme::setCurrent("violeta");
    auto coloured = [&](bool colour) {
        const QImage page = SchematicPrint::preview(s, {900, 700}, 1, DrawingSheet::Paper::A4, colour);
        int n = 0;
        for (int y = 0; y < page.height(); ++y)
            for (int x = 0; x < page.width(); ++x) {
                const QRgb c = page.pixel(x, y);
                n += std::max({qRed(c), qGreen(c), qBlue(c)}) - std::min({qRed(c), qGreen(c), qBlue(c)}) > 24;
            }
        return n;
    };
    CHECK(coloured(true) > 100);
    CHECK(coloured(false) == 0);
    CHECK(Theme::current() == "violeta");
    CHECK(themed(0x10151f) != QColor(Qt::white));
    Theme::setCurrent("escuro");
}

TEST_CASE("sheet: from the menu to the PDF", "[sheet][window]") {
    QTemporaryDir folder;
    MainWindow w;
    w.resize(1366, 768);
    w.show();
    REQUIRE(QTest::qWaitForWindowExposed(&w));
    w.openExample("rc");
    QCoreApplication::processEvents();
    const auto before = w.document()->undoStack()->count();
    const QString logo = logoFile(folder.path());

    // The PDF asks for the sheet first.
    const QString pdf = folder.filePath("saida.pdf");
    int seen = 0;
    whenOpen<SheetDialog>([&](SheetDialog* d) {
        ++seen;
        CHECK_FALSE(d->findChild<QLineEdit*>("sheetTitle")->text().isEmpty());
        d->findChild<QLineEdit*>("sheetTitle")->setText("Filtro RC");
        d->findChild<QLineEdit*>("sheetCompany")->setText("Oficina Exemplo");
        d->useLogo(logo);
        d->findChild<QComboBox*>("sheetPaper")->setCurrentIndex(1); // A3
        QTest::qWait(100);
        if (!shots().isEmpty()) d->grab().save(shots() + "/dialogo-folha.png");
        whenOpen<PrintDialog>([&](PrintDialog* print) {
            ++seen;
            CHECK(print->paper() == DrawingSheet::Paper::A3);
            print->findChild<QComboBox*>("sheetPaper")->setCurrentIndex(3); // A1
            if (!shots().isEmpty()) print->grab().save(shots() + "/dialogo-pdf.png");
            whenOpen<QFileDialog>([&](QFileDialog* f) {
                ++seen;
                f->selectFile(pdf);
                f->findChild<QLineEdit*>()->setText(pdf);
                QTest::keyClick(f->findChild<QLineEdit*>(), Qt::Key_Return);
            });
            QTest::mouseClick(print->findChild<QPushButton*>("primaryButton"), Qt::LeftButton);
        });
        QTest::mouseClick(d->findChild<QPushButton*>("primaryButton"), Qt::LeftButton);
    });
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    w.findChild<QAction*>("exportSchematic")->trigger();
    CHECK(seen == 3);
    QSizeF mm;
    CHECK(textOf(pdf, &mm).contains("Filtro RC"));
    CHECK(mm.width() == Approx(841).margin(0.5));

    // One step in the history, and it can be undone.
    REQUIRE(w.document()->undoStack()->count() == before + 1);
    CHECK(w.document()->schematic().sheet().paper == DrawingSheet::Paper::A3);
    w.document()->undoStack()->undo();
    CHECK_FALSE(w.document()->schematic().sheet().shown);
    w.document()->undoStack()->redo();

    // Two clicks on the title block open it again; the drawing stays put.
    const DrawingSheet sheet = w.document()->schematic().sheet();
    auto* view = w.schematicView();
    QCoreApplication::processEvents();
    if (!shots().isEmpty()) w.grab().save(shots() + "/editor.png");
    const auto t = sheet.titleBlock();
    const QPoint at = view->toScreen({sheet.x + int((t.x + t.w / 2) / sheet.step), sheet.y + int((t.y + t.h / 2) / sheet.step)}).toPoint();
    REQUIRE(view->rect().contains(at)); // the whole page is on the screen
    whenOpen<SheetDialog>([&](SheetDialog* d) {
        ++seen;
        CHECK_FALSE(d->findChild<QCheckBox*>("sheetCentre")->isChecked());
        d->findChild<QLineEdit*>("sheetRevision")->setText("C");
        QTest::mouseClick(d->findChild<QPushButton*>("primaryButton"), Qt::LeftButton);
    });
    QTest::mouseDClick(view, Qt::LeftButton, {}, at);
    CHECK(seen == 4);
    CHECK(w.document()->schematic().sheet().revision == "C");
    CHECK((w.document()->schematic().sheet().x == sheet.x && w.document()->schematic().sheet().y == sheet.y));

    // The next circuit starts with the same company and logo.
    const DrawingSheet next = SheetDialog::suggested(Schematic(), "Outro");
    CHECK(next.company == "Oficina Exemplo");
    CHECK(next.logo);
    CHECK(next.title == "Outro");

    // And the sheet can be taken away.
    whenOpen<SheetDialog>([&](SheetDialog* d) {
        d->findChild<QCheckBox*>("sheetShown")->setChecked(false);
        QTest::mouseClick(d->findChild<QPushButton*>("primaryButton"), Qt::LeftButton);
    });
    w.findChild<QAction*>("editSheet")->trigger();
    CHECK_FALSE(w.document()->schematic().sheet().shown);
    w.document()->markSaved();
}

TEST_CASE("sheet: a new project can start on one", "[sheet][window]") {
    NewProjectDialog d(QVector<ExampleInfo>{});
    d.findChild<QLineEdit*>("projectName")->setText("Alarme");
    CHECK_FALSE(d.startingCircuit().sheet().shown);
    d.findChild<QCheckBox*>("projectSheet")->setChecked(true);
    const Schematic s = d.startingCircuit();
    CHECK(s.sheet().shown);
    CHECK(s.sheet().title == "Alarme");
    CHECK(s.sheet().paper == DrawingSheet::Paper::A4);
}

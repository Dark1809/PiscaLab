// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Themes and languages of the interface: every text translated, every colour
// readable, and nothing of the drawing lost when one of them changes.

#include "Brand.h"
#include "BugReportDialog.h"
#include "ComponentCreator.h"
#include "DatasheetDialog.h"
#include "EditorDocument.h"
#include "ExampleCatalog.h"
#include "Examples.h"
#include "GeneratorDialog.h"
#include "ImportDialog.h"
#include "Language.h"
#include "LibraryDialog.h"
#include "LibraryPanel.h"
#include "LibraryPicker.h"
#include "MainWindow.h"
#include "NewProjectDialog.h"
#include "SheetDialog.h"
#include "SchematicView.h"
#include "SemiconductorEditor.h"
#include "StartPage.h"
#include "Theme.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QAbstractButton>
#include <QMenu>
#include <QPointer>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamReader>

#include <catch2/catch_session.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/catch_test_macros.hpp>

#include <clocale>
#include <cmath>
#include <set>

using namespace simc;
using namespace simc::ui;

namespace {

struct Message {
    QString context, source;
    QStringList translations;
    bool unfinished = false, plural = false;
};

QVector<Message> messages(const QString& code) {
    QFile f(QStringLiteral(SIMC_SOURCE_DIR "/data/idiomas/piscalab_%1.ts").arg(code));
    REQUIRE(f.open(QIODevice::ReadOnly));
    QXmlStreamReader x(&f);
    QVector<Message> out;
    QString context;
    Message m;
    while (!x.atEnd()) {
        x.readNext();
        if (x.isStartElement()) {
            if (x.name() == QLatin1String("name")) context = x.readElementText();
            else if (x.name() == QLatin1String("message")) {
                m = {context, {}, {}, false, x.attributes().value(QLatin1String("numerus")) == QLatin1String("yes")};
            } else if (x.name() == QLatin1String("source")) m.source = x.readElementText();
            else if (x.name() == QLatin1String("translation")) {
                m.unfinished = x.attributes().hasAttribute(QLatin1String("type"));
                if (!m.plural) m.translations << x.readElementText();
            } else if (x.name() == QLatin1String("numerusform")) m.translations << x.readElementText();
        } else if (x.isEndElement() && x.name() == QLatin1String("message")) out << m;
    }
    REQUIRE_FALSE(x.hasError());
    return out;
}

// What the program fills in or Qt interprets: %1, %n, <b>, line breaks.
QStringList marks(const QString& text) {
    static const QRegularExpression re(QStringLiteral("%\\d|%n|</?[a-z]+>|\\n"));
    QStringList out;
    for (auto it = re.globalMatch(text); it.hasNext();) out << it.next().captured();
    out.sort();
    out.removeDuplicates();
    return out;
}

double contrast(const QColor& a, const QColor& b) {
    auto light = [](const QColor& c) {
        auto part = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF());
    };
    const double x = light(a), y = light(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

void collect(QAbstractItemModel* m, const QModelIndex& parent, QStringList& out, int depth = 0) {
    if (!m || depth > 3) return;
    for (int r = 0; r < std::min(m->rowCount(parent), 300); ++r)
        for (int c = 0; c < m->columnCount(parent); ++c) {
            const auto i = m->index(r, c, parent);
            out << i.data().toString() << i.data(Qt::ToolTipRole).toString();
            if (c == 0) collect(m, i, out, depth + 1);
        }
    if (!parent.isValid())
        for (int c = 0; c < m->columnCount(); ++c) out << m->headerData(c, Qt::Horizontal).toString();
}

QStringList textsOf(QWidget& root) {
    QStringList out;
    QList<QWidget*> all = root.findChildren<QWidget*>();
    all << &root;
    for (auto* w : all) {
        out << w->toolTip() << w->windowTitle();
        if (auto* l = qobject_cast<QLabel*>(w)) out << l->text();
        if (auto* b = qobject_cast<QAbstractButton*>(w)) out << b->text();
        if (auto* g = qobject_cast<QGroupBox*>(w)) out << g->title();
        if (auto* e = qobject_cast<QLineEdit*>(w)) out << e->placeholderText();
        if (auto* c = qobject_cast<QComboBox*>(w)) collect(c->model(), {}, out);
        if (auto* v = qobject_cast<QAbstractItemView*>(w)) collect(v->model(), {}, out);
    }
    for (auto* a : root.findChildren<QAction*>()) out << a->text() << a->toolTip();
    out.removeAll(QString());
    return out;
}

struct Restore {
    ~Restore() {
        Language::apply(QStringLiteral("pt_BR"));
        Theme::setCurrent(QStringLiteral("escuro"));
        Theme::applyPalette();
    }
};

void shot(QWidget& w, const QString& name) {
    const QString dir = qEnvironmentVariable("SIMC_SHOTS");
    if (dir.isEmpty()) return;
    w.show();
    QTest::qWait(50);
    w.grab().save(dir + QLatin1Char('/') + name);
}

MainWindow* visibleWindow() {
    for (auto* w : QApplication::topLevelWidgets())
        if (auto* m = qobject_cast<MainWindow*>(w); m && m->isVisible()) return m;
    return nullptr;
}

} // namespace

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

TEST_CASE("Every text is translated and keeps its marks", "[language]") {
    const QString code = GENERATE(QStringLiteral("en"), QStringLiteral("zh_TW"));
    const auto all = messages(code);
    CHECK(all.size() > 1500);
    for (const auto& m : all) {
        INFO(code.toStdString() << " | " << m.context.toStdString() << " | " << m.source.toStdString());
        CHECK_FALSE(m.unfinished);
        CHECK(m.translations.size() == (m.plural && code == QLatin1String("en") ? 2 : 1));
        for (const auto& t : m.translations) {
            CHECK_FALSE(t.trimmed().isEmpty());
            CHECK(marks(t) == marks(m.source));
        }
    }
}

TEST_CASE("No screen keeps a Portuguese text in another language", "[language]") {
    Restore restore;
    const QString code = GENERATE(QStringLiteral("en"), QStringLiteral("zh_TW"));
    // Portuguese texts that must not appear: those that change in the
    // translation and are not also the translation of something else.
    std::set<QString> portuguese, foreign;
    for (const auto& m : messages(code)) {
        if (!m.translations.contains(m.source)) portuguese.insert(m.source);
        for (const auto& t : m.translations) foreign.insert(t);
    }
    for (const auto& t : foreign) portuguese.erase(t);

    Language::apply(code);
    CHECK(Language::decimalPoint() == QLatin1Char('.'));
    auto check = [&](QWidget& w, const char* where) {
        for (const auto& t : textsOf(w)) {
            INFO(where << ": " << t.toStdString());
            CHECK(portuguese.count(t) == 0);
        }
    };
    MainWindow window;
    window.resize(1366, 768);
    window.showStartPage();
    check(window, "start");
    auto* libs = window.libraries();
    window.document()->reset(Examples::counter());
    window.document()->reset(Examples::rc());
    check(window, "editor");
    check(*window.findChild<LibraryPanel*>()->picker(), "picker");
    NewProjectDialog project(exampleCatalog(libs->paths().basicLibrary), &window);
    check(project, "new project");
    SheetDialog sheet(window.document()->schematic(), QStringLiteral("RC"), &window);
    check(sheet, "sheet");
    Schematic onSheet = window.document()->schematic();
    onSheet.setSheet(sheet.sheet());
    PrintDialog print(onSheet, -1, &window);
    check(print, "print");
    BugReportDialog report(&window.document()->schematic(), QStringLiteral("log"), QStringLiteral("net"), &window);
    check(report, "bug report");
    LibraryDialog library(libs, &window);
    check(library, "libraries");
    ComponentCreator creator(libs, &window.document()->schematic(), &window);
    check(creator, "creator");
    SemiconductorEditor semi(libs, nullptr, &window);
    check(semi, "semiconductor");
    ImportDialog import(libs, &window);
    check(import, "import");
    GeneratorDialog generator(libs, QStringLiteral("1N4148"), true, &window);
    check(generator, "generator");
    DatasheetDialog datasheet(DatasheetDialog::Purpose::NewComponent, "diode", libs, &window);
    check(datasheet, "datasheet");

    int n = 0;
    for (QWidget* w : {static_cast<QWidget*>(&project), static_cast<QWidget*>(&library), static_cast<QWidget*>(&creator),
                       static_cast<QWidget*>(&semi), static_cast<QWidget*>(&import), static_cast<QWidget*>(&generator),
                       static_cast<QWidget*>(&datasheet), static_cast<QWidget*>(&report), static_cast<QWidget*>(window.findChild<LibraryPanel*>()->picker())})
        shot(*w, QStringLiteral("dlg-%1-%2.png").arg(code).arg(++n));
}

TEST_CASE("Main text is readable in every theme", "[theme]") {
    Restore restore;
    REQUIRE(Theme::all().size() == 5);
    for (const auto& t : Theme::all()) {
        INFO(t.id.toStdString());
        Theme::setCurrent(t.id);
        CHECK(Theme::current() == t.id);
        for (QRgb back : {0x0b0f17u, 0x0d1119u, 0x10151fu, 0x111621u, 0x151b27u, 0x1a2130u, 0x1e2a40u}) {
            CHECK(contrast(themed(0xe6eaf2), themed(back)) > 7.0);
            CHECK(contrast(themed(0x9aa4b5), themed(back)) > 3.8);
        }
        // Wires, curves and warnings over the drawing area.
        for (QRgb colour : {0x2fd27au, 0x4c8dffu, 0xf2c94cu, 0xff6b6bu, 0x4cc9f0u})
            CHECK(contrast(themed(colour), themed(0x10151f)) > 3.4);
    }
    // The dark theme is the reference: its colours do not change.
    Theme::setCurrent(QStringLiteral("escuro"));
    CHECK(themed(0x2fd27a) == QColor(QRgb(0xff2fd27a)));
    CHECK(themedCss(QStringLiteral("color: #e6eaf2;")).contains(QLatin1String("#e6eaf2")));
    Theme::setCurrent(QStringLiteral("nao-existe"));
    CHECK(Theme::current() == QLatin1String("escuro"));
}

TEST_CASE("Changing theme and language keeps the drawing, the undo list and the page", "[theme][language]") {
    Restore restore;
    auto* first = new MainWindow;
    first->setAttribute(Qt::WA_DeleteOnClose);
    first->resize(1366, 768);
    first->show();
    REQUIRE(QTest::qWaitForWindowExposed(first));
    first->document()->reset(Examples::rc(), QStringLiteral("/tmp/teste-tema.simc"));
    const auto parts = first->document()->schematic().parts().size();
    first->document()->edit(QStringLiteral("apagar"), [](Schematic& s) { s = Schematic(); return true; });
    REQUIRE(first->document()->isModified());
    EditorDocument* doc = first->document();

    QPointer<MainWindow> old = first;
    first->chooseTheme(QStringLiteral("claro"));
    REQUIRE(QTest::qWaitFor([&] { return old.isNull(); }, 3000));
    MainWindow* second = visibleWindow();
    REQUIRE(second);
    CHECK(Theme::isLight());
    CHECK(second->document() == doc);
    CHECK(doc->isModified());
    CHECK(doc->filePath() == QLatin1String("/tmp/teste-tema.simc"));
    CHECK_FALSE(second->onStartPage());

    old = second;
    second->chooseLanguage(QStringLiteral("en"));
    REQUIRE(QTest::qWaitFor([&] { return old.isNull(); }, 3000));
    MainWindow* third = visibleWindow();
    REQUIRE(third);
    CHECK(third->runAction()->text() == QLatin1String("Run (F5)"));
    third->document()->undoStack()->undo();
    CHECK(third->document()->schematic().parts().size() == parts);
    CHECK_FALSE(third->document()->isModified());

    // The choice is read when the program opens again.
    CHECK(Language::preferred() == QLatin1String("en"));
    CHECK(appSettings().value(QStringLiteral("aparencia/tema")).toString() == QLatin1String("claro"));

    // The start screen stays on the start screen.
    third->showStartPage();
    old = third;
    third->startPage()->findChild<QComboBox*>(QStringLiteral("startLanguage"))->setCurrentIndex(2);
    emit third->startPage()->languageChosen(QStringLiteral("zh_TW"));
    REQUIRE(QTest::qWaitFor([&] { return old.isNull(); }, 3000));
    MainWindow* fourth = visibleWindow();
    REQUIRE(fourth);
    CHECK(fourth->onStartPage());
    CHECK(Language::current() == QLatin1String("zh_TW"));
    delete fourth;
}

TEST_CASE("Texts of the basic library are translated; the user's own are not", "[language]") {
    Restore restore;
    Language::apply(QStringLiteral("en"));
    CHECK(Language::libraryText("Resistor ideal.") == QLatin1String("Ideal resistor."));
    CHECK(Language::libraryText("Minha placa do robô") == QStringLiteral("Minha placa do robô"));
    Language::apply(QStringLiteral("pt_BR"));
    CHECK(Language::libraryText("Resistor ideal.") == QLatin1String("Resistor ideal."));
    CHECK(Language::decimalPoint() == QLatin1Char(','));
}

TEST_CASE("The manual opens in the language of the interface", "[language]") {
    Restore restore;
    for (const auto& [code, name] : {std::pair{"pt_BR", "PiscaLab-manual-pt.pdf"}, {"en", "PiscaLab-manual-en.pdf"}, {"zh_TW", "PiscaLab-manual-zh-TW.pdf"}}) {
        Language::apply(QString::fromLatin1(code));
        QFile file(Language::manualFile());
        CHECK(file.fileName().endsWith(QString::fromLatin1(name)));
        REQUIRE(file.open(QIODevice::ReadOnly));
        CHECK(file.read(5) == "%PDF-");
        MainWindow window;
        CHECK(window.findChild<QAction*>("openManual"));
    }
}

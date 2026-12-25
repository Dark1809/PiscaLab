// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
//
// Reading a datasheet in PDF. The PDFs are drawn here, with our own text,
// in the table layouts manufacturers use: no datasheet of anyone is in the
// repository.
#include "DatasheetDialog.h"
#include "GeneratorDialog.h"
#include "MainWindow.h"
#include "PdfView.h"
#include "SemiconductorEditor.h"

#include "simc/core/Component.h"
#include "simc/modelgen/DatasheetText.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPdfWriter>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <clocale>
#include <cmath>

using namespace simc;
using namespace simc::ui;
using Catch::Approx;

namespace {

// A page in points (1/72 in), A4.
class Sheet {
public:
    explicit Sheet(const QString& path) : writer_(path) {
        writer_.setPageSize(QPageSize(QPageSize::A4));
        writer_.setPageMargins(QMarginsF(0, 0, 0, 0));
        writer_.setResolution(720);
        p_.begin(&writer_);
        p_.scale(10, 10);
        font(9);
    }
    void newPage() { writer_.newPage(); }
    void font(double size, bool bold = false) {
        size_ = size;
        QFont f(QStringLiteral("DejaVu Sans"));
        f.setPixelSize(int(size * 10)); // scaled back below: pixel sizes are whole numbers
        f.setBold(bold);
        p_.setFont(f);
    }
    double width(const QString& s) const { return QFontMetricsF(p_.font()).horizontalAdvance(s) / 10; }
    void text(double x, double y, const QString& s) {
        p_.save();
        p_.translate(x, y);
        p_.scale(0.1, 0.1);
        p_.drawText(QPointF(0, 0), s);
        p_.restore();
    }
    void centre(double x, double y, const QString& s) { text(x - width(s) / 2, y, s); }
    // "V|RRM": a letter with a subscript.
    void symbol(double x, double y, const QString& s) {
        const QStringList parts = s.split(QLatin1Char('|'));
        const double big = size_;
        text(x, y, parts[0]);
        if (parts.size() < 2) return;
        const double after = x + width(parts[0]);
        font(big * 0.65);
        text(after + 0.2, y + 2, parts[1]);
        font(big);
    }
    QPainter& painter() { return p_; }

private:
    QPdfWriter writer_;
    QPainter p_;
    double size_ = 9;
};

struct Pdfs {
    QTemporaryDir dir;
    QString path(const char* name) const { return dir.filePath(QString::fromLatin1(name)); }
};

// Curve of the acceptance test of phase 6: N = 1,746, Is = 2,42 nA, Rs = 0,58 ohm.
constexpr double kN = 1.746, kIs = 2.42e-9, kRs = 0.58, kVt = 0.0256926; // 25 °C
double forward(double i) { return kN * kVt * std::log(i / kIs + 1) + i * kRs; }
// The graph on the page: V from 0,2 to 1,0 on X; 0,1 to 100 mA (log) on Y.
QPointF graphPoint(double i, double v) {
    return {150 + (v - 0.2) / 0.8 * 300, 600 - (std::log10(i * 1e3) + 1) / 3 * 300};
}

// Symbol | Parameter | Conditions | Min | Typ | Max | Unit, one symbol for
// several conditions, dashes in the empty cells. Page 2: the graph.
void drawDiode(const QString& path) {
    Sheet s(path);
    s.font(18, true);
    s.text(50, 60, QStringLiteral("1N4148W"));
    s.font(9);
    s.text(50, 80, QStringLiteral("High-speed switching diode"));
    s.text(50, 95, QStringLiteral("Rev. 5 — 12 March 2021      Nexperia (layout only, test data)"));
    const double x[] = {50, 110, 260, 390, 430, 470, 520};
    auto header = [&](double y) {
        const char* const h[] = {"Symbol", "Parameter", "Conditions", "Min", "Typ", "Max", "Unit"};
        s.font(9, true);
        for (int i = 0; i < 7; ++i) i >= 3 ? s.centre(x[i], y, QString::fromLatin1(h[i])) : s.text(x[i], y, QString::fromLatin1(h[i]));
        s.font(9);
    };
    auto row = [&](double y, const QString& sym, const QString& name, const QString& condSym, const QString& cond, const QString& mn,
                   const QString& ty, const QString& mx, const QString& unit) {
        if (!sym.isEmpty()) s.symbol(x[0], y, sym);
        s.text(x[1], y, name);
        if (!condSym.isEmpty()) {
            s.symbol(x[2], y, condSym);
            s.text(x[2] + 14, y, cond);
        }
        s.centre(x[3], y, mn);
        s.centre(x[4], y, ty);
        s.centre(x[5], y, mx);
        s.centre(x[6], y, unit);
    };
    const QString d = QStringLiteral("-");
    s.font(12, true);
    s.text(50, 130, QStringLiteral("Limiting values"));
    header(150);
    row(168, "V|RRM", "repetitive peak reverse voltage", {}, {}, d, d, "100", "V");
    row(184, "V|R", "reverse voltage", {}, {}, d, d, "75", "V");
    row(200, "I|F(AV)", "average forward current", {}, {}, d, d, "150", "mA");
    row(216, "I|FSM", "non-repetitive peak forward current", {}, {}, d, d, "4", "A");
    row(232, "P|tot", "total power dissipation", "T|amb", QStringLiteral("  = 25 °C"), d, d, "350", "mW");
    row(248, "T|stg", "storage temperature", {}, {}, QStringLiteral("−65"), d, "+150", QStringLiteral("°C"));
    row(264, "T|j", "junction temperature", {}, {}, d, d, "150", QStringLiteral("°C"));
    s.font(12, true);
    s.text(50, 300, QStringLiteral("Characteristics"));
    header(320);
    row(338, "V|F", "forward voltage", "I|F", "= 1 mA", d, "0.62", "0.715", "V");
    row(354, {}, {}, "I|F", "= 10 mA", d, "0.74", "0.855", "V");
    row(370, {}, {}, "I|F", "= 150 mA", d, d, "1.25", "V");
    row(386, "I|R", "reverse current", "V|R", "= 75 V", d, d, "1", QStringLiteral("µA"));
    row(402, "C|d", "diode capacitance", "V|R", "= 0 V; f = 1 MHz", d, "1.3", "2", "pF");
    row(418, "t|rr", "reverse recovery time", "I|F", "= 10 mA", d, d, "4", "ns");

    s.newPage();
    s.font(9);
    QPainter& p = s.painter();
    p.setPen(QPen(Qt::black, 0.5));
    for (int k = 0; k <= 4; ++k) {
        const double v = 0.2 + 0.2 * k;
        const QPointF a = graphPoint(0.1e-3, v), b = graphPoint(100e-3, v);
        p.drawLine(a, b);
        s.centre(a.x(), a.y() + 14, QString::number(v, 'f', 1));
    }
    for (int dec = 0; dec <= 3; ++dec) {
        const double i = 0.1e-3 * std::pow(10, dec);
        const QPointF a = graphPoint(i, 0.2), b = graphPoint(i, 1.0);
        p.drawLine(a, b);
        // "10" with a raised exponent, as log axes print.
        s.text(a.x() - 26, a.y() + 3, QStringLiteral("10"));
        s.font(6);
        s.text(a.x() - 14.2, a.y() - 1.5, QString::number(dec - 1));
        s.font(9);
    }
    s.centre(300, 640, QStringLiteral("Forward voltage VF (V)"));
    QPolygonF curve;
    for (double e = -4; e <= -1.0001; e += 0.05) curve << graphPoint(std::pow(10, e), forward(std::pow(10, e)));
    p.setPen(QPen(Qt::black, 1.2));
    p.drawPolyline(curve);
}

// Parameter | Test condition | Symbol | Min. | Typ. | Max. | Unit: the
// symbol comes after the condition, and is written again on each line.
void drawSymbolLast(const QString& path) {
    Sheet s(path);
    s.text(50, 60, QStringLiteral("1N4148 Small signal fast switching diodes. Vishay Semiconductors. Rev. 1.4, 11-Aug-17"));
    const double c[] = {50, 200, 335, 390, 430, 470, 520};
    const char* const h[] = {"PARAMETER", "TEST CONDITION", "SYMBOL", "MIN.", "TYP.", "MAX.", "UNIT"};
    for (int i = 0; i < 7; ++i) i >= 2 ? s.centre(c[i], 100, h[i]) : s.text(c[i], 100, h[i]);
    auto row = [&](double y, const char* name, const QString& cs, const QString& cond, const QString& sym, const char* mn, const char* mx, const char* unit) {
        s.text(c[0], y, QString::fromLatin1(name));
        s.symbol(c[1], y, cs);
        s.text(c[1] + 13, y, cond);
        s.symbol(c[2] - 8, y, sym);
        s.centre(c[3], y, mn);
        s.centre(c[5], y, mx);
        s.centre(c[6], y, unit);
    };
    row(118, "Forward voltage", "I|F", "= 10 mA", "V|F", "", "1000", "mV");
    row(134, "Reverse current", "V|R", "= 20 V", "I|R", "", "25", "nA");
    row(150, "", "V|R", "= 75 V", "I|R", "", "5", "nA");
    row(166, "Breakdown voltage", "I|R", "= 5 mA", "V|(BR)", "100", "", "V");
    row(182, "Diode capacitance", "V|R", "= 0 V, f = 1 MHz", "C|D", "", "4", "pF");
    row(198, "Reverse recovery time", "I|F", "= 10 mA", "t|rr", "", "8", "ns");
    row(214, "", "I|F", "= 5 mA", "t|rr", "", "4", "ns");
}

// Rating | Symbol | one column per part number | Unit.
void drawRectifiers(const QString& path) {
    Sheet s(path);
    s.text(50, 60, QStringLiteral("1N4001 thru 1N4004 General purpose rectifiers. Vishay"));
    const double x[] = {50, 230, 290, 345, 400, 455, 510};
    s.text(x[0], 100, "Parameter");
    s.text(x[1], 100, "Symbol");
    for (int i = 0; i < 4; ++i) s.centre(x[2 + i], 100, QStringLiteral("1N400%1").arg(i + 1));
    s.centre(x[6], 100, "Unit");
    s.text(x[0], 118, "Maximum repetitive peak reverse voltage");
    s.symbol(x[1] + 20, 118, "V|RRM");
    const char* const v[] = {"50", "100", "200", "400"};
    for (int i = 0; i < 4; ++i) s.centre(x[2 + i], 118, v[i]);
    s.centre(x[6], 118, "V");
    s.text(x[0], 136, "Maximum average forward current");
    s.symbol(x[1] + 20, 136, "I|F(AV)");
    s.centre(372, 136, "1.0");
    s.centre(x[6], 136, "A");
}

// Symbol | Parameter | Value | Units with a line per part number, then a
// table with only Min and Max for hFE.
void drawTransistor(const QString& path) {
    Sheet s(path);
    s.text(50, 60, QStringLiteral("BC546/547/548 NPN Epitaxial Silicon Transistor - Fairchild Semiconductor Rev. A2, August 2002"));
    const double x[] = {50, 110, 420, 490};
    s.text(x[0], 100, "Symbol");
    s.text(x[1], 100, "Parameter");
    s.centre(x[2], 100, "Value");
    s.centre(x[3], 100, "Units");
    auto row = [&](double y, const QString& sym, const QString& name, const QString& v, const QString& u) {
        if (!sym.isEmpty()) s.symbol(x[0], y, sym);
        s.text(x[1], y, name);
        s.centre(x[2], y, v);
        s.centre(x[3], y, u);
    };
    row(118, "V|CBO", "Collector-Base Voltage : BC546", "80", "V");
    row(134, "V|CEO", "Collector-Emitter Voltage : BC546", "65", "V");
    row(150, {}, "                         : BC547", "45", "V");
    row(166, {}, "                         : BC548", "30", "V");
    row(182, "I|C", "Collector Current (DC)", "100", "mA");
    row(198, "P|C", "Collector Power Dissipation", "500", "mW");
    row(214, "T|J", "Junction Temperature", "150", QStringLiteral("°C"));
    row(230, "T|STG", "Storage Temperature", "-65 ~ 150", QStringLiteral("°C"));
    const double c[] = {50, 110, 260, 400, 440, 480, 525};
    const char* const h[] = {"Symbol", "Parameter", "Test Condition", "Min.", "Typ.", "Max.", "Units"};
    for (int i = 0; i < 7; ++i) i >= 3 ? s.centre(c[i], 280, h[i]) : s.text(c[i], 280, h[i]);
    s.symbol(c[0], 298, "I|CBO");
    s.text(c[1], 298, "Collector Cut-off Current");
    s.centre(c[5], 298, "15");
    s.centre(c[6], 298, "nA");
    s.symbol(c[0], 314, "h|FE");
    s.text(c[1], 314, "DC Current Gain");
    s.symbol(c[2], 314, "V|CE");
    s.text(c[2] + 16, 314, "=5V, I");
    s.font(6);
    s.text(c[2] + 45, 316, "C");
    s.font(9);
    s.text(c[2] + 50, 314, "=2mA");
    s.centre(c[3], 314, "110");
    s.centre(c[5], 314, "800");
}

// Rating | Symbol | Value | Unit with "Vdc"/"mAdc", and FET characteristics.
void drawMosfet(const QString& path) {
    Sheet s(path);
    s.text(50, 60, QStringLiteral("2N7002 N-Channel Enhancement Mode MOSFET. onsemi. N-Channel"));
    const double x[] = {50, 300, 400, 480};
    const char* const h[] = {"Rating", "Symbol", "Value", "Unit"};
    for (int i = 0; i < 4; ++i) s.centre(x[i] + 15, 100, h[i]);
    auto row = [&](double y, const QString& name, const QString& sym, const QString& v, const QString& u) {
        s.text(x[0], y, name);
        s.symbol(x[1] + 5, y, sym);
        s.centre(x[2] + 15, y, v);
        s.centre(x[3] + 15, y, u);
    };
    row(118, "Drain-Source Voltage", "V|DSS", "60", "Vdc");
    row(134, "Drain Current - Continuous", "I|D", "115", "mAdc");
    row(150, "Drain Current - Pulsed", "I|DM", "800", "mAdc");
    row(166, "Operating and Storage Junction Temperature Range", "T|J", "-55 to +150", QStringLiteral("°C"));
    const double c[] = {50, 250, 400, 440, 480, 525};
    const char* const k[] = {"Characteristic", "Symbol", "Min", "Typ", "Max", "Unit"};
    for (int i = 0; i < 6; ++i) i >= 2 ? s.centre(c[i], 220, k[i]) : s.text(c[i], 220, k[i]);
    s.text(c[0], 238, QStringLiteral("Gate Threshold Voltage"));
    s.symbol(c[1], 238, "V|GS(th)");
    s.centre(c[2], 238, "1.0");
    s.centre(c[3], 238, "1.6");
    s.centre(c[4], 238, "2.5");
    s.centre(c[5], 238, "V");
    s.text(c[0], 254, QStringLiteral("On-Resistance (VGS = 10 V, ID = 0.5 A)"));
    s.symbol(c[1], 254, "R|DS(on)");
    s.centre(c[3], 254, "2.0");
    s.centre(c[4], 254, "7.5");
    s.centre(c[5], 254, QStringLiteral("Ω"));
}

std::vector<modelgen::Suggestion> of(const std::vector<modelgen::Suggestion>& all, const std::string& key) {
    std::vector<modelgen::Suggestion> out;
    for (const auto& s : all)
        if (s.key == key) out.push_back(s);
    return out;
}

int rowOf(DatasheetDialog& d, const QString& name) {
    for (int r = 0; r < d.valueTable()->rowCount(); ++r)
        if (d.valueTable()->item(r, 1)->text() == name) return r;
    return -1;
}

QByteArray hashOf(const QString& path) {
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
}

// SIMC_SHOTS=<folder> saves the screens, to look at them.
void shot(QWidget& w, const char* name) {
    const QString dir = qEnvironmentVariable("SIMC_SHOTS");
    if (dir.isEmpty()) return;
    QApplication::processEvents();
    w.grab().save(dir + QLatin1Char('/') + QString::fromLatin1(name));
}

} // namespace

int main(int argc, char** argv) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", (home.path() + "/share").toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    QApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    return Catch::Session().run(argc, argv);
}

TEST_CASE("PDF tables: diode with Min/Typ/Max columns, subscripts and several conditions", "[pdf]") {
    Pdfs f;
    drawDiode(f.path("d.pdf"));
    DatasheetDialog d(DatasheetDialog::Purpose::NewComponent, "diode", nullptr);
    QString err;
    REQUIRE(d.openFile(f.path("d.pdf"), &err));
    const auto& s = d.suggestions();

    REQUIRE(of(s, "vmax").size() == 2);
    CHECK(of(s, "vmax")[0].max.value() == Approx(100)); // VRRM before VR
    CHECK(of(s, "vmax")[1].max.value() == Approx(75));
    REQUIRE(of(s, "imax").size() == 1); // not the surge current
    CHECK(of(s, "imax")[0].max.value() == Approx(0.15));
    REQUIRE(of(s, "pmax").size() == 1);
    CHECK(of(s, "pmax")[0].max.value() == Approx(0.35));
    REQUIRE(of(s, "tjmax").size() == 1);
    CHECK(of(s, "tjmax")[0].max.value() == Approx(150));
    REQUIRE(of(s, "cjo").size() == 1);
    CHECK(of(s, "cjo")[0].typ.value() == Approx(1.3e-12));
    CHECK(of(s, "cjo")[0].max.value() == Approx(2e-12));
    CHECK(of(s, "cjo")[0].atVoltage.value() == Approx(0));
    REQUIRE(of(s, "trr").size() == 1);
    CHECK(of(s, "trr")[0].max.value() == Approx(4e-9));
    CHECK_FALSE(of(s, "trr")[0].typ);
    const auto vf = of(s, "vf");
    REQUIRE(vf.size() == 3);
    CHECK(vf[0].atCurrent.value() == Approx(1e-3));
    CHECK(vf[0].typ.value() == Approx(0.62));
    CHECK(vf[1].atCurrent.value() == Approx(10e-3));
    CHECK(vf[1].max.value() == Approx(0.855));
    CHECK(vf[2].atCurrent.value() == Approx(0.15));
    CHECK_FALSE(vf[2].typ);
    // The page found out what it is, the maker, the revision and the code.
    CHECK(d.base() == "diode");
    CHECK(d.partNumber() == QStringLiteral("1N4148W"));
}

TEST_CASE("PDF tables: the symbol column after the conditions", "[pdf]") {
    Pdfs f;
    drawSymbolLast(f.path("v.pdf"));
    DatasheetDialog d(DatasheetDialog::Purpose::NewComponent, "diode", nullptr);
    REQUIRE(d.openFile(f.path("v.pdf")));
    const auto& s = d.suggestions();
    REQUIRE(of(s, "vf").size() == 1);
    CHECK(of(s, "vf")[0].max.value() == Approx(1.0));
    CHECK(of(s, "vf")[0].atCurrent.value() == Approx(10e-3));
    CHECK(of(s, "vmax").empty()); // breakdown and "VR = 20 V" are not the rating
    REQUIRE(of(s, "cjo").size() == 1);
    CHECK(of(s, "cjo")[0].max.value() == Approx(4e-12));
    REQUIRE(of(s, "trr").size() == 2);
    CHECK(of(s, "trr")[1].max.value() == Approx(4e-9));
    CHECK(s.size() == 4);
}

TEST_CASE("PDF tables: what real datasheets taught", "[pdf]") {
    // Words placed as the makers do; the numbers are ours.
    std::vector<modelgen::TextWord> words;
    auto put = [&](double x, double y, const char* text, double h = 9) {
        words.push_back({text, x, y - h / 2, x + 4.5 * double(std::string(text).size()), y + h / 2});
    };
    auto header = [&](double y) {
        put(50, y, "Parameter"), put(200, y, "Conditions"), put(330, y, "Symbol"), put(400, y, "Min"), put(440, y, "Typ"), put(480, y, "Max"), put(520, y, "Unit");
    };
    SECTION("the symbol and the unit on one line, the numbers below; coefficients are skipped") {
        header(100);
        put(50, 112, "Drain"), put(80, 112, "Current"), put(335, 112, "ID"), put(520, 112, "mA");
        put(60, 124, "Steady"), put(90, 124, "State"), put(480, 124, "260");
        put(50, 136, "Power"), put(80, 136, "Dissipation"), put(335, 136, "PD");
        put(60, 148, "at"), put(75, 148, "25"), put(480, 148, "300"), put(520, 148, "mW");
        put(60, 160, "Derate"), put(95, 160, "above"), put(480, 160, "5.0"), put(520, 160, "mW/\xC2\xB0" "C");
        put(50, 172, "Threshold"), put(100, 172, "Temperature"), put(335, 172, "VGS(TH)/TJ"), put(440, 172, "4.4"), put(520, 172, "mV/\xC2\xB0" "C");
        put(50, 184, "Drain-Source"), put(110, 184, "Breakdown"), put(160, 184, "Voltage"), put(335, 184, "V(BR)DSS"), put(400, 184, "60"), put(520, 184, "V");
        const auto s = modelgen::findDatasheetValues(words, modelgen::DeviceKind::Mosfet);
        REQUIRE(s.size() == 2);
        CHECK(s[0].key == "imax");
        CHECK(s[0].max.value() == Approx(0.26));
        CHECK(s[1].key == "pmax");
        CHECK(s[1].max.value() == Approx(0.3));
    }
    SECTION("tall boxes of the Symbol font, a percentage after the capacitance, the non-repetitive voltage") {
        header(100);
        put(50, 112, "Repetitive"), put(100, 112, "reverse"), put(140, 112, "voltage"), put(335, 112, "VRRM"), put(480, 112, "100"), put(520, 112, "V");
        put(50, 124, "Non-Repetitive"), put(120, 124, "reverse"), put(160, 124, "voltage"), put(335, 124, "VRSM"), put(480, 124, "120"), put(520, 124, "V");
        put(50, 136, "Diode"), put(80, 136, "capacitance"), put(335, 136, "CD"), put(480, 136, "4"), put(520, 136, "pF");
        put(50, 148, "Rectification"), put(120, 148, "efficiency"), put(335, 147, "h", 21), put(400, 148, "45"), put(520, 148, "%");
        const auto s = modelgen::findDatasheetValues(words, modelgen::DeviceKind::Diode);
        REQUIRE(s.size() == 2);
        CHECK(s[0].max.value() == Approx(100));
        CHECK(s[1].key == "cjo");
        CHECK(s[1].max.value() == Approx(4e-12));
    }
    SECTION("a symbol right before the condition") {
        put(330, 100, "MIN"), put(380, 100, "TYP"), put(430, 100, "MAX"), put(480, 100, "UNIT");
        put(50, 112, "RDSON"), put(120, 112, "VGS"), put(140, 112, "="), put(150, 112, "5V"), put(332, 112, "1.2"), put(432, 112, "3"), put(482, 112, "\xCE\xA9");
        const auto s = modelgen::findDatasheetValues(words, modelgen::DeviceKind::Mosfet);
        REQUIRE(s.size() == 1);
        CHECK(s[0].key == "rdson");
        CHECK(s[0].atVoltage.value() == Approx(5));
        CHECK_FALSE(s[0].value()); // only a range
    }
    SECTION("the labels of a graph are not values") {
        put(50, 100, "94"), put(65, 100, "9098"), put(100, 100, "VR"), put(120, 100, "Reverse"), put(160, 100, "Voltage"), put(200, 100, "("), put(210, 100, "V"), put(220, 100, ")");
        CHECK(modelgen::findDatasheetValues(words, modelgen::DeviceKind::Diode).empty());
    }
    CHECK(modelgen::partCoverage("BC546/547B", "BC546") == 2);
    CHECK(modelgen::partCoverage("BC546B/547B", "BC547") == 1);
    CHECK(modelgen::partCoverage("BC546/BC548", "BC547") == 0);
    CHECK(modelgen::partCoverage("1N4148", "1N4148W") == 2);
}

TEST_CASE("PDF tables: a column per part number, each code with its own number", "[pdf]") {
    Pdfs f;
    drawRectifiers(f.path("r.pdf"));
    DatasheetDialog d(DatasheetDialog::Purpose::NewComponent, "diode", nullptr);
    REQUIRE(d.openFile(f.path("r.pdf")));
    REQUIRE(of(d.suggestions(), "vmax").size() == 4);
    for (const auto& [part, volts] : {std::pair{"1N4001", 50.0}, {"1N4002", 100.0}, {"1N4004", 400.0}}) {
        d.setPart(QString::fromLatin1(part));
        library::Variant v;
        d.applyTo(v);
        CHECK(v.limits.at("vmax") == Approx(volts));
        CHECK(v.limits.at("imax") == Approx(1.0)); // one number for every code
        CHECK(v.partNumber == part);
    }
}

TEST_CASE("PDF tables: a line per part number, and a range without a typical value", "[pdf]") {
    Pdfs f;
    drawTransistor(f.path("BC547.pdf"));
    DatasheetDialog d(DatasheetDialog::Purpose::NewComponent, "diode", nullptr);
    REQUIRE(d.openFile(f.path("BC547.pdf")));
    CHECK(d.base() == "npn");
    REQUIRE(of(d.suggestions(), "vmax").size() == 3);
    CHECK(d.partNumber() == QStringLiteral("BC547")); // from the name of the file
    const int row = rowOf(d, QStringLiteral("Ganho (hFE)"));
    REQUIRE(row >= 0);
    CHECK(d.valueTable()->item(row, 2)->text().isEmpty()); // no made-up middle value
    library::Variant v;
    v.parameters = {{"bf", 200.0}};
    d.applyTo(v);
    CHECK(v.limits.at("vmax") == Approx(45));
    CHECK(v.limits.at("imax") == Approx(0.1));
    CHECK(v.limits.at("pmax") == Approx(0.5));
    CHECK(v.limits.at("tjmax") == Approx(150));
    CHECK(v.parameter("bf").value() == Approx(200)); // unchanged
    CHECK(v.details.at("bf").min.value() == Approx(110));
    CHECK(v.details.at("bf").max.value() == Approx(800));
    CHECK(v.manufacturer == "Fairchild");
    // The user types the value to use.
    d.setValueText(row, QStringLiteral("290"));
    d.applyTo(v);
    CHECK(v.parameter("bf").value() == Approx(290));
}

TEST_CASE("PDF tables: MOSFET threshold and on-resistance give Vto and Kp", "[pdf]") {
    Pdfs f;
    drawMosfet(f.path("m.pdf"));
    DatasheetDialog d(DatasheetDialog::Purpose::NewComponent, "diode", nullptr);
    REQUIRE(d.openFile(f.path("m.pdf")));
    CHECK(d.base() == "nmos");
    library::Variant v;
    d.applyTo(v);
    CHECK(v.limits.at("vmax") == Approx(60));
    CHECK(v.limits.at("imax") == Approx(0.115));
    CHECK(v.limits.at("tjmax") == Approx(150));
    CHECK(v.parameter("vto").value() == Approx(1.6));
    CHECK(v.details.at("vto").min.value() == Approx(1.0));
    CHECK(v.parameter("kp").value() == Approx(1.0 / (2.0 * (10 - 1.6))));
    // Not found in the PDF is said, never invented; a P-channel part is negative in SPICE.
    d.setBase("pmos");
    library::Variant p;
    d.applyTo(p);
    CHECK(p.parameter("vto").value() == Approx(-1.6));
}

TEST_CASE("PDF graph: axes read from the page, clicks on the curve, the fit of phase 6", "[pdf][acceptance]") {
    Pdfs f;
    const QString path = f.path("d.pdf");
    drawDiode(path);
    const QByteArray before = hashOf(path);
    DatasheetDialog d(DatasheetDialog::Purpose::Points, "diode", nullptr);
    REQUIRE(d.openFile(path));
    d.show();
    REQUIRE(QTest::qWaitForWindowExposed(&d));
    PdfView* view = d.view();
    view->showPage(2);
    // Real mouse clicks, at the zoom of the screen.
    auto click = [&](const QPointF& at) {
        view->setHighlight(QRectF(at, QSizeF(1, 1))); // scrolls there
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, view->toViewport(at));
    };
    CHECK(d.step() == DatasheetDialog::X1);
    click(graphPoint(0.1e-3, 0.2));
    // The corner is near two labels; the user can correct what was read.
    d.setAxisValue(DatasheetDialog::X1, QStringLiteral("0,2"));
    click(graphPoint(0.1e-3, 1.0));
    CHECK(d.step() == DatasheetDialog::Y1);
    click(graphPoint(1e-3, 0.2));
    click(graphPoint(100e-3, 0.2));
    CHECK(d.step() == DatasheetDialog::Points);
    for (double i : {0.2e-3, 1e-3, 10e-3, 90e-3}) click(graphPoint(i, forward(i)));
    const auto pts = d.points();
    REQUIRE(pts.size() == 4);
    // The labels 1,0 V, 10^0 and 10^2 came from the page.
    CHECK(pts[2].first == Approx(10e-3).epsilon(0.03));
    CHECK(pts[2].second == Approx(forward(10e-3)).margin(0.006));
    REQUIRE(d.fit().ok);
    CHECK(d.fit().n == Approx(kN).epsilon(0.04));
    CHECK(d.fit().rs == Approx(kRs).epsilon(0.15));
    // The magnifier follows the mouse and goes away with it.
    const QPoint over = view->toViewport(graphPoint(10e-3, 0.5));
    QMouseEvent move(QEvent::MouseMove, QPointF(over), view->viewport()->mapToGlobal(QPointF(over)), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(view->viewport(), &leave);
    const QImage without = view->viewport()->grab().toImage();
    QApplication::sendEvent(view->viewport(), &move);
    CHECK(view->viewport()->grab().toImage() != without);
    QApplication::sendEvent(view->viewport(), &leave);
    CHECK(view->viewport()->grab().toImage() == without);
    // The right button takes a point off.
    QTest::mouseClick(view->viewport(), Qt::RightButton, Qt::NoModifier, view->toViewport(graphPoint(90e-3, forward(90e-3))));
    CHECK(d.points().size() == 3);
    // Zero on a log axis is explained, not used.
    d.setAxisValue(DatasheetDialog::Y1, QStringLiteral("0"));
    CHECK(d.points().empty());
    CHECK(hashOf(path) == before); // the PDF is only read
}

TEST_CASE("PDF to a component of the user's library, and it comes back the same", "[pdf][acceptance]") {
    Pdfs f;
    drawDiode(f.path("d.pdf"));
    MainWindow window;
    DatasheetDialog d(DatasheetDialog::Purpose::NewComponent, "diode", window.libraries());
    REQUIRE(d.openFile(f.path("d.pdf")));
    // Without the graph the curve is "não informado".
    CHECK_FALSE(d.makeComponent(QStringLiteral("x")).variants[0].informed("is"));
    d.view()->showPage(2);
    d.pick(graphPoint(0.1e-3, 0.4));
    d.pick(graphPoint(0.1e-3, 1.0));
    d.pick(graphPoint(1e-3, 0.2));
    d.pick(graphPoint(100e-3, 0.2));
    for (double i : {0.1e-3, 1e-3, 10e-3, 100e-3}) d.pick(graphPoint(i, forward(i)));
    REQUIRE(d.fit().ok);
    if (qEnvironmentVariableIsSet("SIMC_SHOTS")) {
        d.setParent(&window, Qt::Dialog);
        d.resize(1336, 728);
        d.show();
        shot(d, "pdf-valores.png");
        d.valueTable()->selectRow(6);
        shot(d, "pdf-valores-linha.png");
        auto* tabs = d.findChild<QTabWidget*>();
        tabs->setCurrentIndex(1);
        d.view()->showPage(2);
        shot(d, "pdf-grafico.png");
    }
    // The method takes N from two points that already carry a little Rs drop.
    CHECK(d.fit().n == Approx(kN).epsilon(0.01));
    CHECK(d.fit().is == Approx(kIs).epsilon(0.08));
    CHECK(d.fit().rs == Approx(kRs).epsilon(0.05));
    CHECK(d.fit().maxError < 1.5e-3);
    REQUIRE(window.libraries()->saveToUserLibrary(d.makeComponent(QStringLiteral("Diodo do PDF"))));
    const auto r = window.libraries()->find("diodo-do-pdf");
    REQUIRE(r);
    const auto* v = r->def->variant("");
    CHECK(r->def->origin.type == "usuario");
    CHECK(v->parameter("cjo").value() == Approx(1.3e-12));
    CHECK(v->parameter("tt").value() == Approx(4e-9));
    CHECK(v->limits.at("vmax") == Approx(100));
    CHECK(v->manufacturer == "Nexperia");
    CHECK(v->datasheetRevision.rfind("Rev. 5", 0) == 0);
    CHECK(v->details.at("cjo").source.find("pág. 1") != std::string::npos);
    CHECK(v->details.at("is").source.find("pág. 2") != std::string::npos);
    CHECK(library::instantiate(*r->def, "", "D1")->parameter("n").value() == Approx(d.fit().n));
}

TEST_CASE("PDF of another part: a new variant is offered, never mixed silently", "[pdf]") {
    Pdfs f;
    drawDiode(f.path("d.pdf"));
    DatasheetDialog d(DatasheetDialog::Purpose::Variant, "diode", nullptr);
    d.setVariantInfo(QStringLiteral("Vishay"), QStringLiteral("1N4148"));
    REQUIRE(d.openFile(f.path("d.pdf")));
    CHECK(d.wantsNewVariant());
    DatasheetDialog same(DatasheetDialog::Purpose::Variant, "diode", nullptr);
    same.setVariantInfo(QStringLiteral("Nexperia"), QStringLiteral("1N4148W"));
    REQUIRE(same.openFile(f.path("d.pdf")));
    CHECK_FALSE(same.wantsNewVariant());
}

TEST_CASE("PDF from the model editor: the button, the new variant and the curve", "[pdf][acceptance]") {
    Pdfs f;
    drawDiode(f.path("d.pdf"));
    MainWindow window;
    SemiconductorEditor editor(window.libraries(), nullptr, &window);
    for (int r = 0; r < editor.list()->count(); ++r)
        if (editor.current().base != "diode") editor.list()->setCurrentRow(r);
    REQUIRE(editor.current().base == "diode");
    const auto before = editor.current().variants.size();
    const auto first = editor.current().variants.front();
    editor.resize(1336, 728);
    editor.show();
    shot(editor, "editor-modelo.png");
    int seen = 0;
    // Drives the two screens that open one after the other.
    QTimer driver;
    QObject::connect(&driver, &QTimer::timeout, [&] {
        QWidget* top = QApplication::activeModalWidget();
        if (auto* d = qobject_cast<DatasheetDialog*>(top); d && seen == 0) {
            seen = 1;
            CHECK(d->openFile(f.path("d.pdf")));
            d->findChild<QTabWidget*>()->setCurrentIndex(1);
            d->view()->showPage(2);
            for (const QPointF& p : {graphPoint(0.1e-3, 0.4), graphPoint(0.1e-3, 1.0), graphPoint(1e-3, 0.2), graphPoint(100e-3, 0.2)}) d->pick(p);
            for (double i : {0.1e-3, 1e-3, 10e-3, 100e-3}) d->pick(graphPoint(i, forward(i)));
            for (auto* b : d->findChildren<QCheckBox*>())
                if (b->text().contains(QStringLiteral("variante nova"))) b->setChecked(true);
            for (auto* b : d->findChildren<QPushButton*>())
                if (b->text() == QStringLiteral("Usar no modelo")) return b->click();
        } else if (auto* g = qobject_cast<GeneratorDialog*>(top); g && seen == 1) {
            seen = 2;
            CHECK(g->fit().ok);
            g->accept();
        } else if (seen > 2 && top) {
            top->close();
        }
    });
    driver.start(20);
    for (auto* b : editor.findChildren<QPushButton*>())
        if (b->text() == QStringLiteral("Ler datasheet em PDF…")) {
            b->click();
            break;
        }
    driver.stop();
    CHECK(seen == 2);
    REQUIRE(editor.current().variants.size() == before + 1);
    const auto& v = editor.current().variants.back();
    CHECK(v.partNumber == "1N4148W");
    CHECK(v.parameter("n").value() == Approx(kN).epsilon(0.01));
    CHECK(v.parameter("cjo").value() == Approx(1.3e-12));
    CHECK(v.limits.at("vmax") == Approx(100));
    // The first one is untouched.
    CHECK(editor.current().variants.front().parameters == first.parameters);
    CHECK(editor.current().variants.front().datasheet == first.datasheet);
}

TEST_CASE("PDFs that cannot be read are explained", "[pdf]") {
    Pdfs f;
    DatasheetDialog d(DatasheetDialog::Purpose::NewComponent, "diode", nullptr);
    QString err;
    CHECK_FALSE(d.openFile(f.path("nao-existe.pdf"), &err));
    CHECK(err.contains(QStringLiteral("Não consegui abrir")));
    QFile html(f.path("pagina.pdf"));
    REQUIRE(html.open(QIODevice::WriteOnly));
    html.write("<html>download page</html>");
    html.close();
    CHECK_FALSE(d.openFile(f.path("pagina.pdf"), &err));
    CHECK(err.contains(QStringLiteral("baixe de novo")));
    // A scanned page: no text, but the graph still works.
    {
        QImage scan(400, 560, QImage::Format_RGB32);
        scan.fill(Qt::white);
        Sheet s(f.path("scan.pdf"));
        s.painter().drawImage(QRectF(0, 0, 595, 842), scan);
    }
    REQUIRE(d.openFile(f.path("scan.pdf"), &err));
    CHECK(d.suggestions().empty());
    bool told = false;
    for (auto* l : d.findChildren<QLabel*>()) told |= l->text().contains(QStringLiteral("imagem escaneada"));
    CHECK(told);
    const QPointF at[] = {{100, 700}, {500, 700}, {100, 700}, {100, 100}};
    for (const auto& p : at) d.pick(p);
    const char* const values[] = {"0", "1", "0,1", "100"};
    for (int i = 0; i < 4; ++i) d.setAxisValue(DatasheetDialog::Step(i), QString::fromLatin1(values[i]));
    d.pick({300, 500});
    REQUIRE(d.points().size() == 1);
    CHECK(d.points()[0].second == Approx(0.5));
    CHECK(d.points()[0].first == Approx(1e-3));
}

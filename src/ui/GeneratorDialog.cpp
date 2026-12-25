// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "GeneratorDialog.h"
#include "Language.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "DatasheetDialog.h"
#include "UiText.h"

#include "simc/core/Units.h"

#include <QCoreApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace simc::ui {

namespace {
QString num(double v, int digits = 4) {
    return QString::number(v, 'g', digits).replace(QLatin1Char('.'), Language::decimalPoint());
}
std::optional<double> parse(const QString& text, double plainFactor = 1.0) {
    return parseValue(text.toStdString(), plainFactor);
}
QString mv(double volts) {
    const double m = volts * 1e3;
    return (m >= 0 ? QStringLiteral("+") : QString()) + num(std::round(m * 10) / 10, 3) + QStringLiteral(" mV");
}
} // namespace

// The fitted curve on a log current axis, with the typed points.
class FitCurveView : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(simc::ui::FitCurveView)
public:
    explicit FitCurveView(QWidget* parent = nullptr) : QWidget(parent) { setMinimumSize(300, 220); }
    void setFit(const modelgen::DiodeFit* f) {
        fit_ = f;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), themed(0x101520));
        QFont small = font();
        small.setPixelSize(10);
        small.setFamily(QStringLiteral("monospace"));
        p.setFont(small);
        const QRectF r(48, 22, width() - 62, height() - 52);
        if (!fit_ || fit_->points.empty()) {
            p.setPen(themed(0x9aa4b5));
            p.drawText(rect(), Qt::AlignCenter, tr("Digite os pontos da curva Vf × If do datasheet."));
            return;
        }
        // Ranges: one decade beyond the points, voltages rounded to 0,1 V.
        double iLo = 1e300, iHi = 0, vLo = 1e300, vHi = 0;
        for (const auto& pt : fit_->points) {
            iLo = std::min(iLo, pt.current);
            iHi = std::max(iHi, pt.current);
            vLo = std::min(vLo, pt.voltage);
            vHi = std::max(vHi, pt.voltage);
        }
        const double dLo = std::floor(std::log10(iLo)) - (std::log10(iLo) - std::floor(std::log10(iLo)) < 0.3 ? 1 : 0);
        const double dHi = std::ceil(std::log10(iHi * 1.0001));
        const double x0 = std::floor(vLo * 10 - 0.5) / 10, x1 = std::ceil(vHi * 10 + 0.5) / 10;
        auto sx = [&](double v) { return r.left() + (v - x0) / (x1 - x0) * r.width(); };
        auto sy = [&](double i) { return r.bottom() - (std::log10(i) - dLo) / (dHi - dLo) * r.height(); };
        for (double d = dLo; d <= dHi + 1e-9; d += 1) {
            const double y = sy(std::pow(10.0, d));
            p.setPen(QPen(themed(0x263042), 1));
            p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            p.setPen(themed(0x9aa4b5));
            p.drawText(QRectF(0, y - 7, r.left() - 5, 14), Qt::AlignRight | Qt::AlignVCenter, [&] {
                const double ma = std::pow(10.0, d) * 1e3;
                return ma >= 1 ? QString::number(ma, 'f', 0) : num(ma, 3);
            }());
        }
        for (double v = x0; v <= x1 + 1e-9; v += 0.1) {
            const double x = sx(v);
            p.setPen(QPen(themed(0x263042), 1));
            p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            p.setPen(themed(0x9aa4b5));
            p.drawText(QRectF(x - 20, r.bottom() + 3, 40, 14), Qt::AlignHCenter, num(v, 2));
        }
        p.drawText(QRectF(r.left(), 4, 120, 14), Qt::AlignLeft, tr("If (mA)"));
        p.drawText(QRectF(r.left(), height() - 16, r.width(), 14), Qt::AlignHCenter, tr("tensão Vf (V)"));

        p.save();
        p.setClipRect(r);
        if (fit_->ok) {
            QPainterPath path;
            bool first = true;
            for (int k = 0; k <= 200; ++k) {
                const double i = std::pow(10.0, dLo + (dHi - dLo) * k / 200.0);
                const double v = modelgen::diodeVoltage(*fit_, i);
                const QPointF pt(sx(v), sy(i));
                if (first) path.moveTo(pt), first = false;
                else path.lineTo(pt);
            }
            p.setPen(QPen(themed(0x2fd27a), 2));
            p.drawPath(path);
        }
        p.restore();
        for (std::size_t k = 0; k < fit_->points.size(); ++k) {
            const auto& pt = fit_->points[k];
            const QPointF s(sx(pt.voltage), sy(pt.current));
            p.setPen(QPen(themed(0x101520), 1.5));
            p.setBrush(themed(0xf2f4f8));
            p.drawEllipse(s, 4.5, 4.5);
            p.setPen(themed(0xe6eaf2));
            p.drawText(QPointF(s.x() + 7, s.y() + 14), QStringLiteral("P%1").arg(k + 1));
        }
        // Legend.
        p.setBrush(themed(0xf2f4f8));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(r.right() - 220, 11), 4, 4);
        p.setPen(themed(0xcfd6e4));
        p.drawText(QPointF(r.right() - 211, 15), tr("pontos digitados"));
        p.setPen(QPen(themed(0x2fd27a), 2));
        p.drawLine(QPointF(r.right() - 104, 11), QPointF(r.right() - 88, 11));
        p.setPen(themed(0xcfd6e4));
        p.drawText(QPointF(r.right() - 84, 15), tr("modelo ajustado"));
    }

private:
    const modelgen::DiodeFit* fit_ = nullptr;
};

GeneratorDialog::GeneratorDialog(library::LibraryManager* libs, const QString& title, bool canApply, QWidget* parent)
    : QDialog(parent), libs_(libs) {
    setWindowTitle(tr("Gerar modelo a partir do datasheet · %1").arg(title));

    // --- 1 · datasheet data
    auto* data = new QGroupBox(tr("1 · Dados do datasheet"));
    auto* dv = new QVBoxLayout(data);
    dv->addWidget(new QLabel(tr("De onde vieram os dados (fabricante, código, revisão, figura)")));
    source_ = new QLineEdit;
    source_->setPlaceholderText(tr("ex.: datasheet do fabricante, rev. 7, fig. 2"));
    dv->addWidget(source_);
    auto* tRow = new QHBoxLayout;
    tRow->addWidget(new QLabel(tr("Temperatura dos pontos")));
    temperature_ = new QSpinBox;
    temperature_->setRange(-55, 200);
    temperature_->setValue(27);
    temperature_->setSuffix(QStringLiteral(" °C"));
    temperature_->setToolTip(tr("A temperatura da curva do datasheet (quase sempre 25 °C ou 27 °C)."));
    tRow->addWidget(temperature_);
    tRow->addStretch(1);
    dv->addLayout(tRow);
    dv->addWidget(new QLabel(tr("Curva Vf × If (use a curva típica)")));
    points_ = new QTableWidget(0, 4);
    points_->setHorizontalHeaderLabels({tr("Ponto"), tr("If (mA)"), tr("Vf (V)"), tr("Usado para")});
    points_->verticalHeader()->hide();
    points_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    points_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    points_->setToolTip(tr("Leia no gráfico Vf × If do datasheet: pelo menos 2 pontos de corrente baixa e 1 de corrente alta.") + QLatin1Char('\n') +
                        tr("If sem letra é em mA: 10 = 10 mA. Com letra vale o que está escrito: 100u = 100 µA, 1 A = 1 A."));
    dv->addWidget(points_, 1);
    auto* rowButtons = new QHBoxLayout;
    auto* add = new QPushButton(tr("+ Adicionar ponto"));
    auto* del = new QPushButton(tr("Remover ponto"));
    rowButtons->addWidget(add);
    rowButtons->addWidget(del);
    auto* pdf = new QPushButton(tr("Pegar do PDF…"));
    pdf->setToolTip(tr("Abre o datasheet em PDF: você clica nos pontos do gráfico e o app lê os valores."));
    connect(pdf, &QPushButton::clicked, this, &GeneratorDialog::fromPdf);
    rowButtons->addWidget(pdf);
    rowButtons->addStretch(1);
    dv->addLayout(rowButtons);
    dv->addWidget(new QLabel(tr("Outros dados (opcional)")));
    auto* opt = new QGridLayout;
    cjoEdit_ = new QLineEdit;
    trrEdit_ = new QLineEdit;
    vrEdit_ = new QLineEdit;
    cjoEdit_->setPlaceholderText(tr("não informado"));
    trrEdit_->setPlaceholderText(tr("não informado"));
    vrEdit_->setPlaceholderText(tr("não informado"));
    opt->addWidget(new QLabel(tr("Capacitância a 0 V")), 0, 0);
    opt->addWidget(new QLabel(tr("Recuperação (trr)")), 0, 1);
    opt->addWidget(new QLabel(tr("Vr máx.")), 0, 2);
    opt->addWidget(cjoEdit_, 1, 0);
    opt->addWidget(trrEdit_, 1, 1);
    opt->addWidget(vrEdit_, 1, 2);
    dv->addLayout(opt);
    auto* exNote = new QLabel(tr("Digite só os números lidos do datasheet. Campo vazio = não informado (o modelo usa o padrão do SPICE)."));
    exNote->setObjectName("help");
    exNote->setWordWrap(true);
    dv->addWidget(exNote);

    // --- 2 · fitted curve
    auto* curveBox = new QGroupBox(tr("2 · Curva ajustada"));
    auto* cv = new QVBoxLayout(curveBox);
    curve_ = new FitCurveView;
    cv->addWidget(curve_, 1);
    note_ = new QLabel;
    note_->setWordWrap(true);
    note_->setTextFormat(Qt::RichText);
    note_->setStyleSheet(themedCss(QStringLiteral("QLabel { border: 1px solid #6b5521; border-radius: 8px; background: #2a2210; "
                                        "color: #f2c46d; padding: 8px; }")));
    cv->addWidget(note_);

    // --- 3 · result
    auto* res = new QGroupBox(tr("3 · Resultado"));
    auto* rv = new QVBoxLayout(res);
    result_ = new QTableWidget(0, 3);
    result_->setHorizontalHeaderLabels({tr("Parâmetro"), tr("Valor"), tr("Como foi obtido")});
    result_->verticalHeader()->hide();
    result_->horizontalHeader()->setStretchLastSection(true);
    result_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    result_->setSelectionMode(QAbstractItemView::NoSelection);
    rv->addWidget(result_, 3);
    rv->addWidget(new QLabel(tr("Erro do modelo em cada ponto")));
    errors_ = new QTableWidget(0, 4);
    errors_->setHorizontalHeaderLabels({tr("Ponto"), tr("Datasheet"), tr("Modelo"), tr("Erro")});
    errors_->verticalHeader()->hide();
    errors_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    errors_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    errors_->setSelectionMode(QAbstractItemView::NoSelection);
    rv->addWidget(errors_, 3);
    model_ = new QPlainTextEdit;
    model_->setReadOnly(true);
    model_->setMaximumHeight(52);
    model_->setStyleSheet(QStringLiteral("font-family: monospace; font-size: 11px;"));
    rv->addWidget(model_);
    auto* licRow = new QHBoxLayout;
    licRow->addWidget(new QLabel(tr("Licença do modelo gerado")));
    license_ = new QComboBox;
    license_->addItem(tr("CC0 (livre, sem restrições)"), QStringLiteral("CC0-1.0"));
    license_->addItem(tr("CC-BY-SA 4.0 (livre, citando você)"), QStringLiteral("CC-BY-SA-4.0"));
    license_->setToolTip(tr("Números de datasheet são fatos: o modelo que você gera é seu e pode ter licença livre."));
    licRow->addWidget(license_, 1);
    rv->addLayout(licRow);
    auto* buttons = new QDialogButtonBox;
    buttons->addButton(tr("Cancelar"), QDialogButtonBox::RejectRole);
    if (canApply) {
        applyButton_ = buttons->addButton(tr("Usar no editor"), QDialogButtonBox::AcceptRole);
        applyButton_->setToolTip(tr("Põe Is, N, Rs (e o que você digitou) na variante aberta no editor."));
    }
    saveButton_ = buttons->addButton(tr("Salvar como modelo genérico"), QDialogButtonBox::ActionRole);
    saveButton_->setToolTip(tr("Cria um componente novo na Minha biblioteca com este modelo."));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(saveButton_, &QPushButton::clicked, this, &GeneratorDialog::saveGeneric);
    rv->addWidget(buttons);

    auto* root = new QHBoxLayout(this);
    root->addWidget(data, 4);
    root->addWidget(curveBox, 5);
    root->addWidget(res, 5);

    for (int i = 0; i < 4; ++i) addRow();
    connect(add, &QPushButton::clicked, this, [this] { addRow(); });
    connect(del, &QPushButton::clicked, this, [this] {
        const int r = points_->currentRow() >= 0 ? points_->currentRow() : points_->rowCount() - 1;
        if (points_->rowCount() > 3 && r >= 0) points_->removeRow(r);
        refit();
    });
    connect(points_, &QTableWidget::itemChanged, this, [this] {
        if (!filling_) refit();
    });
    connect(temperature_, &QSpinBox::valueChanged, this, &GeneratorDialog::refit);
    for (QLineEdit* e : {cjoEdit_, trrEdit_, vrEdit_, source_}) connect(e, &QLineEdit::editingFinished, this, &GeneratorDialog::refit);
    // The short form when the user leaves the field: 0,000000004 becomes 4 nF.
    for (const auto& [e, unit] : {std::pair{cjoEdit_, "F"}, std::pair{trrEdit_, "s"}, std::pair{vrEdit_, "V"}})
        connect(e, &QLineEdit::editingFinished, this, [e = e, unit = unit] {
            if (const auto v = parse(e->text())) e->setText(UiText::format(*v, unit, 6));
        });
    refit();

    resizeToScreen(this, {1300, 720});
}

void GeneratorDialog::addRow(const QString& current, const QString& voltage) {
    filling_ = true;
    const int r = points_->rowCount();
    points_->insertRow(r);
    auto* name = new QTableWidgetItem(QStringLiteral("P%1").arg(r + 1));
    name->setFlags(name->flags() & ~Qt::ItemIsEditable);
    auto* used = new QTableWidgetItem;
    used->setFlags(used->flags() & ~Qt::ItemIsEditable);
    points_->setItem(r, 0, name);
    points_->setItem(r, 1, new QTableWidgetItem(current));
    points_->setItem(r, 2, new QTableWidgetItem(voltage));
    points_->setItem(r, 3, used);
    filling_ = false;
}

void GeneratorDialog::setPoints(const std::vector<std::pair<double, double>>& pts) {
    filling_ = true;
    points_->setRowCount(0);
    filling_ = false;
    for (const auto& [i, v] : pts) addRow(num(i * 1e3), num(v));
    while (points_->rowCount() < 3) addRow();
    refit();
}

void GeneratorDialog::setOptional(std::optional<double> cjo, std::optional<double> trr, std::optional<double> vr) {
    cjoEdit_->setText(cjo ? UiText::format(*cjo, "F", 3) : QString());
    trrEdit_->setText(trr ? UiText::format(*trr, "s", 3) : QString());
    vrEdit_->setText(vr ? UiText::format(*vr, "V", 3) : QString());
    refit();
}

void GeneratorDialog::setSource(const QString& text) {
    source_->setText(text);
    refit();
}

void GeneratorDialog::setTemperature(int celsius) { temperature_->setValue(celsius); }

void GeneratorDialog::fromPdf() {
    DatasheetDialog dlg(DatasheetDialog::Purpose::Points, "diode", libs_, this);
    if (dlg.exec() != QDialog::Accepted) return;
    setTemperature(dlg.graphTemperature());
    setSource(dlg.graphSource());
    setPoints(dlg.points());
}

void GeneratorDialog::refit() {
    // Points: If in mA unless it says otherwise ("100u", "0,1 A"), Vf in V.
    // Rows left empty are ignored.
    std::vector<modelgen::DiodePoint> pts;
    std::vector<int> rows;
    QStringList bad;
    for (int r = 0; r < points_->rowCount(); ++r) {
        const QString ti = points_->item(r, 1)->text().trimmed(), tv = points_->item(r, 2)->text().trimmed();
        if (ti.isEmpty() && tv.isEmpty()) continue;
        const auto i = parse(ti, 1e-3), v = parse(tv);
        if (!i || !v) {
            bad << QStringLiteral("P%1").arg(r + 1);
            continue;
        }
        pts.push_back({*i, *v, source_->text().trimmed().toStdString()});
        rows.push_back(r);
    }
    cjo_ = parse(cjoEdit_->text());
    trr_ = parse(trrEdit_->text());
    vr_ = parse(vrEdit_->text());
    if (!cjo_ && !cjoEdit_->text().trimmed().isEmpty()) bad << tr("Capacitância a 0 V");
    if (!trr_ && !trrEdit_->text().trimmed().isEmpty()) bad << tr("Recuperação (trr)");
    if (!vr_ && !vrEdit_->text().trimmed().isEmpty()) bad << tr("Vr máx.");
    fit_ = modelgen::fitDiode(pts, temperature_->value());

    // "Usado para" next to each typed point.
    filling_ = true;
    for (int r = 0; r < points_->rowCount(); ++r) points_->item(r, 3)->setText({});
    if (fit_.ok) {
        // fit_.points are sorted by current: map back to the rows.
        for (std::size_t k = 0; k < fit_.points.size(); ++k)
            for (std::size_t j = 0; j < pts.size(); ++j)
                if (pts[j].current == fit_.points[k].current && pts[j].voltage == fit_.points[k].voltage) {
                    const int idx = int(k);
                    points_->item(rows[j], 3)->setText(idx == fit_.lowA || idx == fit_.lowB ? tr("N e Is")
                                                       : idx == fit_.high                   ? tr("Rs")
                                                                                            : tr("conferência"));
                }
    }
    filling_ = false;
    curve_->setFit(&fit_);

    // Result table.
    result_->setRowCount(0);
    auto row = [&](const QString& p, const QString& v, const QString& how) {
        const int r = result_->rowCount();
        result_->insertRow(r);
        auto* pi = new QTableWidgetItem(p);
        pi->setFont(QFont(QStringLiteral("monospace")));
        result_->setItem(r, 0, pi);
        result_->setItem(r, 1, new QTableWidgetItem(v));
        result_->setItem(r, 2, new QTableWidgetItem(how));
    };
    errors_->setRowCount(0);
    QStringList notes;
    if (fit_.ok) {
        const QString pa = QStringLiteral("P%1").arg(rows[0] + 1);
        auto label = [&](int idx) {
            for (std::size_t j = 0; j < pts.size(); ++j)
                if (pts[j].current == fit_.points[std::size_t(idx)].current) return QStringLiteral("P%1").arg(rows[j] + 1);
            return QString();
        };
        Q_UNUSED(pa);
        const QString low = tr("calculado (%1 e %2)").arg(label(fit_.lowA), label(fit_.lowB));
        row(QStringLiteral("Is"), UiText::format(fit_.is, "A", 3), low);
        row(QStringLiteral("N"), num(fit_.n, 4), low);
        row(QStringLiteral("Rs"), UiText::format(fit_.rs, "\xCE\xA9", 3), tr("calculado (%1)").arg(label(fit_.high)));
        if (cjo_) row(QStringLiteral("Cjo"), UiText::format(*cjo_, "F", 3), tr("digitado"));
        if (trr_) row(QStringLiteral("Tt"), UiText::format(*trr_, "s", 3), tr("estimado do trr (Tt ≈ trr)"));
        if (vr_) row(QStringLiteral("Bv"), UiText::format(*vr_, "V", 3), tr("digitado (Vr máx.)"));
        for (std::size_t k = 0; k < fit_.points.size(); ++k) {
            const int r = errors_->rowCount();
            errors_->insertRow(r);
            errors_->setItem(r, 0, new QTableWidgetItem(label(int(k))));
            errors_->setItem(r, 1, new QTableWidgetItem(num(fit_.points[k].voltage, 3) + QStringLiteral(" V")));
            errors_->setItem(r, 2, new QTableWidgetItem(num(fit_.modelVoltage[k], 3) + QStringLiteral(" V")));
            auto* e = new QTableWidgetItem(mv(fit_.error[k]));
            if (std::fabs(fit_.error[k]) > 10e-3) e->setForeground(themed(0xf5a623));
            errors_->setItem(r, 3, e);
        }
        notes << tr("<b>Modelo aproximado.</b> Vale entre %1 e %2, a %3 °C. Fora dessa faixa o erro cresce. "
                    "O modelo não traz variação com a temperatura nem a tolerância entre peças.")
                     .arg(UiText::format(fit_.minCurrent, "A", 3), UiText::format(fit_.maxCurrent, "A", 3))
                     .arg(temperature_->value());
        for (const auto& w : fit_.warnings) notes << QString::fromStdString(w);
    } else {
        notes << QString::fromStdString(fit_.problem);
    }
    if (!bad.isEmpty()) notes << tr("Valor que não entendi em %1. Exemplos: 0,1  100u  0,694  4p.").arg(bad.join(QStringLiteral(", ")));
    note_->setText(notes.join(QStringLiteral("<br>")));
    result_->resizeColumnsToContents();
    result_->horizontalHeader()->setStretchLastSection(true);
    model_->setPlainText(modelText());
    if (applyButton_) applyButton_->setEnabled(fit_.ok);
    saveButton_->setEnabled(fit_.ok);
}

QString GeneratorDialog::modelText() const {
    if (!fit_.ok) return {};
    // Short numbers to read; the component keeps the full ones.
    auto n4 = [](double v) { return QString::number(v, 'g', 4); };
    QString s = QStringLiteral(".model DIODO D(Is=%1 Rs=%2 N=%3").arg(n4(fit_.is), n4(fit_.rs), n4(fit_.n));
    if (cjo_) s += QStringLiteral(" Cjo=") + n4(*cjo_);
    if (trr_) s += QStringLiteral(" Tt=") + n4(*trr_);
    if (vr_) s += QStringLiteral(" Bv=") + n4(*vr_);
    return s + QLatin1Char(')');
}

void GeneratorDialog::applyTo(library::Variant& v) const {
    if (!fit_.ok) return;
    auto set = [&](const std::string& key, double value) {
        auto it = std::find_if(v.parameters.begin(), v.parameters.end(), [&](const auto& p) { return p.first == key; });
        if (it != v.parameters.end()) it->second = value;
        else v.parameters.emplace_back(key, value);
        v.notInformed.erase(std::remove(v.notInformed.begin(), v.notInformed.end(), key), v.notInformed.end());
    };
    const std::string cond = std::to_string(int(fit_.tempC)) + " °C";
    std::string from = "curva Vf × If";
    if (!source_->text().trimmed().isEmpty()) from += ", " + source_->text().trimmed().toStdString();
    set("is", fit_.is);
    set("n", fit_.n);
    set("rs", fit_.rs);
    for (const char* k : {"is", "n", "rs"}) v.details[k] = {std::nullopt, std::nullopt, cond, tr("gerado de %1").arg(QString::fromStdString(from)).toStdString()};
    if (cjo_) set("cjo", *cjo_);
    if (trr_) {
        set("tt", *trr_);
        v.details["tt"] = {std::nullopt, std::nullopt, "", tr("estimado do trr").toStdString()};
    }
    if (vr_) {
        set("bv", *vr_);
        v.limits["vmax"] = *vr_;
    }
}

library::ComponentDef GeneratorDialog::makeComponent(const QString& name) const {
    library::ComponentDef d;
    d.name = name.toStdString();
    d.base = "diode";
    d.category = "Meus componentes";
    d.description = tr("Modelo genérico gerado de pontos do datasheet (aproximado).").toStdString();
    d.license = license_->currentData().toString().toStdString();
    d.levels = {"basico", "intermediario"};
    d.origin.type = "generico";
    d.origin.url.clear();
    library::Variant v;
    v.id = "padrao";
    v.isDefault = true;
    v.datasheet = source_->text().trimmed().toStdString();
    applyTo(v);
    d.variants = {v};
    return d;
}

void GeneratorDialog::saveGeneric() {
    if (!fit_.ok || !libs_) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Salvar como modelo genérico"),
                                               tr("Nome do componente (é como ele vai aparecer na lista):"),
                                               QLineEdit::Normal, tr("Diodo gerado do datasheet"), &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) return;
    std::string err;
    if (!libs_->saveToUserLibrary(makeComponent(name), &err)) {
        note_->setText(tr("Não consegui salvar: %1").arg(QString::fromStdString(err)));
        return;
    }
    note_->setText(tr("\"%1\" salvo na Minha biblioteca.").arg(name));
    emit librarySaved();
}

} // namespace simc::ui

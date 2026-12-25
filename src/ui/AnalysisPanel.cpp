// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "AnalysisPanel.h"
#include "Language.h"
#include "Theme.h"

#include "simc/core/Units.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRegularExpression>
#include <QSpinBox>

#include <cmath>
#include <QStackedWidget>

namespace simc::ui {

namespace {
QString fmt(double v, const char* unit) {
    return QString::fromStdString(formatValue(v, unit, 4, Language::decimalPoint().toLatin1()));
}

QSpinBox* makeCount(int min, int max, int value) {
    auto* s = new CountEdit;
    s->setRange(min, max);
    s->setValue(value);
    s->setMinimumWidth(110);
    return s;
}
} // namespace

ValueEdit::ValueEdit(double value, QString unit, QWidget* parent)
    : QLineEdit(parent), unit_(std::move(unit)) {
    setValue(value);
    setMaximumWidth(110);
    connect(this, &QLineEdit::textEdited, this, [this] {
        setStyleSheet(themedCss(this->value() ? QString() : QStringLiteral("border: 1px solid #e5484d;")));
        emit valueEdited();
    });
    connect(this, &QLineEdit::editingFinished, this, [this] {
        if (const auto v = this->value()) setValue(*v);
    });
}

std::optional<double> ValueEdit::value() const {
    if (text() == shown_) return exact_;
    return parseValue(text().toStdString());
}

void ValueEdit::setValue(double v) {
    shown_ = QString::fromStdString(formatValue(v, unit_.toStdString(), 6, Language::decimalPoint().toLatin1()));
    exact_ = v;
    setText(shown_);
    setStyleSheet({});
}

namespace {
std::optional<int> parseCount(const QString& text) {
    // Whole numbers: in "10.000" the point can only separate thousands.
    static const QRegularExpression grouped(QStringLiteral("^\\s*\\d{1,3}([., ]\\d{3})+\\s*$"));
    QString t = text;
    if (grouped.match(t).hasMatch()) t.remove(QRegularExpression(QStringLiteral("[., ]")));
    const auto v = parseValue(t.toStdString());
    if (!v || std::fabs(*v) > 2e9) return std::nullopt;
    return int(std::lround(*v));
}
} // namespace

CountEdit::CountEdit(QWidget* parent) : QSpinBox(parent) {}

QValidator::State CountEdit::validate(QString& text, int&) const {
    const auto v = parseCount(text);
    return v && *v >= minimum() && *v <= maximum() ? QValidator::Acceptable : QValidator::Intermediate;
}

int CountEdit::valueFromText(const QString& text) const { return parseCount(text).value_or(value()); }

QString CountEdit::textFromValue(int value) const {
    return QString::fromStdString(formatValue(value, {}, 10, Language::decimalPoint().toLatin1()));
}

AnalysisPanel::AnalysisPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("analysisBar"));
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);

    kindBox_ = new QComboBox;
    kindBox_->addItem(tr("Transitório"));
    kindBox_->addItem(tr("Ponto de operação"));
    kindBox_->addItem(tr("Resposta em frequência (AC)"));
    kindBox_->addItem(tr("Varredura DC"));
    row->addWidget(new QLabel(tr("Análise:")));
    row->addWidget(kindBox_);

    pages_ = new QStackedWidget;
    pages_->setObjectName(QStringLiteral("analysisPage"));
    row->addWidget(pages_, 1);

    auto page = [this](std::initializer_list<QWidget*> widgets) {
        auto* w = new QWidget;
        w->setObjectName(QStringLiteral("analysisPage"));
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(8, 0, 0, 0);
        for (QWidget* x : widgets) l->addWidget(x);
        l->addStretch(1);
        pages_->addWidget(w);
    };

    tranStop_ = new ValueEdit(100e-3, QStringLiteral("s"));
    tranSamples_ = makeCount(10, 10'000'000, 10'000);
    tranHint_ = new QLabel;
    tranStop_->setToolTip(tr("Quanto tempo de circuito simular. Ex.: 100m, 2 s, 500u, 1E-3."));
    tranSamples_->setToolTip(tr("Quantos pontos a forma de onda terá. Mais amostras: curva mais fiel, simulação mais lenta. Ex.: 10k, 1M, 1E5."));
    digitalBox_ = new QWidget;
    digitalBox_->setObjectName(QStringLiteral("analysisPage"));
    {
        auto* l = new QHBoxLayout(digitalBox_);
        l->setContentsMargins(12, 0, 0, 0);
        digitalMode_ = new QComboBox;
        digitalMode_->addItem(tr("Rápido"));
        digitalMode_->addItem(tr("Preciso"));
        digitalMode_->setToolTip(tr("Rápido: simula só a lógica (0, 1, Z, X), por eventos. Bom para circuitos digitais grandes.\n"
                                    "Preciso: tudo vira SPICE, com tensões reais e as partes analógicas juntas. Mais lento."));
        l->addWidget(new QLabel(tr("Digital:")));
        l->addWidget(digitalMode_);
    }
    digitalBox_->hide();
    page({new QLabel(tr("Tempo total")), tranStop_, new QLabel(tr("Amostras")), tranSamples_, tranHint_, digitalBox_});

    page({new QLabel(tr("Calcula tensões e correntes em regime DC."))});

    acStart_ = new ValueEdit(0.1, QStringLiteral("Hz"));
    acStop_ = new ValueEdit(10e3, QStringLiteral("Hz"));
    acPoints_ = makeCount(1, 10'000, 100);
    page({new QLabel(tr("De")), acStart_, new QLabel(tr("até")), acStop_,
          new QLabel(tr("Pontos por década")), acPoints_});

    dcSource_ = new QComboBox;
    dcSource_->setToolTip(tr("Fonte cujo valor vai variar."));
    dcStart_ = new ValueEdit(0, QStringLiteral("V"));
    dcStop_ = new ValueEdit(5, QStringLiteral("V"));
    dcPoints_ = makeCount(2, 1'000'000, 501);
    dcHint_ = new QLabel;
    page({new QLabel(tr("Fonte")), dcSource_, new QLabel(tr("de")), dcStart_, new QLabel(tr("até")), dcStop_,
          new QLabel(tr("Pontos")), dcPoints_, dcHint_});

    connect(kindBox_, &QComboBox::currentIndexChanged, pages_, &QStackedWidget::setCurrentIndex);
    // The row is as long as the page in use, not as the longest of them.
    auto fitPages = [this] {
        for (int i = 0; i < pages_->count(); ++i)
            pages_->widget(i)->setSizePolicy(i == pages_->currentIndex() ? QSizePolicy::Preferred : QSizePolicy::Ignored,
                                             QSizePolicy::Preferred);
        emit lengthChanged();
    };
    connect(pages_, &QStackedWidget::currentChanged, this, fitPages);
    fitPages();
    for (ValueEdit* e : {tranStop_, dcStart_, dcStop_})
        connect(e, &ValueEdit::valueEdited, this, &AnalysisPanel::updateHints);
    for (QSpinBox* s : {tranSamples_, dcPoints_})
        connect(s, &QSpinBox::valueChanged, this, &AnalysisPanel::updateHints);
    for (QLabel* l : {tranHint_, dcHint_}) l->setStyleSheet(themedCss(QStringLiteral("color: #9aa4b5;")));
    updateHints();
}

void AnalysisPanel::updateHints() {
    if (auto stop = tranStop_->value(); stop && *stop > 0)
        tranHint_->setText(tr("passo de %1 (%2 amostras/s)")
                               .arg(fmt(*stop / tranSamples_->value(), "s"),
                                    fmt(tranSamples_->value() / *stop, "")));
    else
        tranHint_->setText(tr("tempo inválido"));
    auto a = dcStart_->value(), b = dcStop_->value();
    dcHint_->setText(a && b ? tr("passo de %1").arg(fmt((*b - *a) / (dcPoints_->value() - 1), "V"))
                            : tr("valor inválido"));
}

void AnalysisPanel::setSources(const QStringList& refs) {
    const QString current = dcSource_->currentText();
    dcSource_->clear();
    dcSource_->addItems(refs);
    if (refs.contains(current)) dcSource_->setCurrentText(current);
}

void AnalysisPanel::setTransient(double stop, int samples) {
    kindBox_->setCurrentIndex(0);
    tranStop_->setValue(stop);
    tranSamples_->setValue(samples);
    updateHints();
}

AnalysisPanel::State AnalysisPanel::state() const {
    State s;
    s.kind = kindBox_->currentIndex();
    s.digital = digitalMode_->currentIndex();
    s.tranStop = tranStop_->value().value_or(100e-3);
    s.tranSamples = tranSamples_->value();
    s.acStart = acStart_->value().value_or(0.1);
    s.acStop = acStop_->value().value_or(10e3);
    s.acPoints = acPoints_->value();
    s.dcSource = dcSource_->currentText();
    s.dcStart = dcStart_->value().value_or(0);
    s.dcStop = dcStop_->value().value_or(5);
    s.dcPoints = dcPoints_->value();
    return s;
}

void AnalysisPanel::setState(const State& s) {
    kindBox_->setCurrentIndex(s.kind);
    digitalMode_->setCurrentIndex(s.digital);
    tranStop_->setValue(s.tranStop);
    tranSamples_->setValue(s.tranSamples);
    acStart_->setValue(s.acStart);
    acStop_->setValue(s.acStop);
    acPoints_->setValue(s.acPoints);
    if (dcSource_->findText(s.dcSource) >= 0) dcSource_->setCurrentText(s.dcSource);
    dcStart_->setValue(s.dcStart);
    dcStop_->setValue(s.dcStop);
    dcPoints_->setValue(s.dcPoints);
    updateHints();
}

AnalysisKind AnalysisPanel::kind() const {
    // Same order as the items of kindBox_.
    static constexpr AnalysisKind order[] = {AnalysisKind::Tran, AnalysisKind::Op,
                                             AnalysisKind::Ac, AnalysisKind::DcSweep};
    return order[kindBox_->currentIndex()];
}

std::optional<Analysis> AnalysisPanel::analysis(QString* problem) const {
    auto fail = [problem](const QString& why) -> std::optional<Analysis> {
        if (problem) *problem = why;
        return std::nullopt;
    };
    switch (kind()) {
    case AnalysisKind::Op:
        return OpAnalysis{};
    case AnalysisKind::Tran: {
        auto stop = tranStop_->value();
        if (!stop || *stop <= 0)
            return fail(tr("O tempo total do transitório não é válido. Use, por exemplo, 100m ou 2 s."));
        return TranAnalysis::fromSamples(*stop, tranSamples_->value());
    }
    case AnalysisKind::Ac: {
        auto a = acStart_->value(), b = acStop_->value();
        if (!a || !b || *a <= 0 || *b <= *a)
            return fail(tr("A faixa de frequência não é válida. A inicial tem de ser maior que zero e menor que a final."));
        AcAnalysis ac;
        ac.fStart = *a;
        ac.fStop = *b;
        ac.points = acPoints_->value();
        return ac;
    }
    case AnalysisKind::DcSweep: {
        auto a = dcStart_->value(), b = dcStop_->value();
        if (!a || !b || *a == *b)
            return fail(tr("A faixa da varredura DC não é válida. Os valores inicial e final têm de ser diferentes."));
        if (dcSource_->currentText().isEmpty())
            return fail(tr("A varredura DC precisa de uma fonte de tensão ou corrente no circuito."));
        return DcSweepAnalysis{dcSource_->currentText().toStdString(), *a, *b,
                               (*b - *a) / (dcPoints_->value() - 1)};
    }
    }
    return OpAnalysis{};
}

AnalysisPanel::DigitalMode AnalysisPanel::digitalMode() const {
    return digitalMode_->currentIndex() == 1 ? DigitalMode::Accurate : DigitalMode::Fast;
}

void AnalysisPanel::setDigitalMode(DigitalMode m) { digitalMode_->setCurrentIndex(m == DigitalMode::Accurate ? 1 : 0); }

void AnalysisPanel::setHasDigital(bool has) { digitalBox_->setVisible(has); }

void AnalysisPanel::setHintsVisible(bool on) {
    for (QLabel* l : {tranHint_, dcHint_}) l->setVisible(on);
    // The new length is needed right now, not when Qt gets to the layouts.
    for (QWidget* w : {pages_->currentWidget(), static_cast<QWidget*>(pages_), static_cast<QWidget*>(this)}) {
        w->layout()->invalidate();
        w->updateGeometry();
    }
}

} // namespace simc::ui

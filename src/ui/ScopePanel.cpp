// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "ScopePanel.h"
#include "Language.h"
#include "Theme.h"

#include "Knob.h"
#include "UiText.h"

#include "simc/core/Units.h"
#include "simc/instruments/Scope.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace simc::ui {

namespace {
// Scales offered by the knobs (1-2-5).
const std::vector<double>& voltSteps() {
    static const auto s = instruments::stepsBetween(1e-3, 100.0);
    return s;
}
const std::vector<double>& ampSteps() {
    static const auto s = instruments::stepsBetween(1e-6, 10.0);
    return s;
}
const std::vector<double>& timeSteps() {
    static const auto s = instruments::stepsBetween(1e-7, 10.0);
    return s;
}
int closest(const std::vector<double>& steps, double v) {
    int best = 0;
    for (int i = 0; i < int(steps.size()); ++i)
        if (std::fabs(std::log(steps[std::size_t(i)] / v)) < std::fabs(std::log(steps[std::size_t(best)] / v))) best = i;
    return best;
}
// Position knobs: -4 .. +4 divisions in tenths.
constexpr int kPosSteps = 81;
constexpr int kPosCentre = 40;
// Trigger level knob: -8 .. +8 divisions of the trigger channel, in tenths.
constexpr int kLevelSteps = 161;
constexpr int kLevelCentre = 80;
// Horizontal position knob: -50 .. +50 divisions, in half divisions.
constexpr int kDelaySteps = 201;
constexpr int kDelayCentre = 100;

QString divText(double div) {
    QString t = QString::number(div, 'f', 1).replace(QLatin1Char('.'), Language::decimalPoint());
    if (div > 0) t.prepend(QLatin1Char('+'));
    return t + QObject::tr(" div");
}
} // namespace

ScopePanel::ScopePanel(QWidget* parent) : QWidget(parent) {
    settings_.enabled = true;
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(8, 6, 8, 6);
    v->setSpacing(6);

    auto* head = new QHBoxLayout;
    auto* title = new QLabel(tr("Osciloscópio"));
    title->setStyleSheet(QStringLiteral("font-weight: bold;"));
    head->addWidget(title);
    head->addStretch();
    autoset_ = new QPushButton(tr("Ajustar"));
    autoset_->setToolTip(tr("Escolhe V/div, posição, tempo/div e o nível do disparo a partir dos sinais."));
    head->addWidget(autoset_);
    mode_ = new QButtonGroup(this);
    for (int i = 0; i < 2; ++i) {
        auto* b = new QPushButton(i == 0 ? tr("Auto") : tr("Único"));
        b->setCheckable(true);
        b->setChecked(i == 0);
        b->setToolTip(i == 0 ? tr("Mostra a última varredura que dispara, como um osciloscópio rodando.")
                             : tr("Captura só o primeiro disparo depois do início, como o modo Single."));
        mode_->addButton(b, i);
        head->addWidget(b);
    }
    v->addLayout(head);
    connect(autoset_, &QPushButton::clicked, this, &ScopePanel::autosetRequested);
    connect(mode_, &QButtonGroup::idClicked, this, [this](int id) {
        settings_.single = id == 1;
        emit settingsChanged();
    });

    // One row of knobs per channel.
    rowsHost_ = new QWidget;
    rows_ = new QGridLayout(rowsHost_);
    rows_->setContentsMargins(0, 0, 0, 0);
    rows_->setHorizontalSpacing(6);
    rows_->setVerticalSpacing(2);
    v->addWidget(rowsHost_);

    auto* line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(themedCss(QStringLiteral("color: #2a3242;")));
    v->addWidget(line);

    // Time base and trigger.
    auto* base = new QHBoxLayout;
    base->setSpacing(6);
    timePerDiv_ = new Knob(tr("Tempo/div"));
    timePerDiv_->setCount(int(timeSteps().size()));
    timePerDiv_->setToolTip(tr("Tempo por divisão: a tela tem 10 divisões na horizontal. Gire arrastando, com a roda do mouse ou clicando nas metades."));
    base->addWidget(timePerDiv_);
    delay_ = new Knob(tr("Posição H"));
    delay_->setCount(kDelaySteps);
    delay_->setToolTip(tr("Posição horizontal: anda a tela no tempo, a partir do ponto do disparo. "
                          "Também dá para arrastar a tela com o mouse; Home volta ao disparo."));
    base->addWidget(delay_);
    trigLevel_ = new Knob(tr("Nível"));
    trigLevel_->setCount(kLevelSteps);
    trigLevel_->setAccent(themed(0xf5a524));
    trigLevel_->setToolTip(tr("Nível do disparo (a marca \u25C2T à direita da tela)."));
    base->addWidget(trigLevel_);
    auto* trig = new QVBoxLayout;
    trig->setSpacing(3);
    trig->addWidget(new QLabel(tr("Disparo")));
    trigSource_ = new QComboBox;
    trigSource_->setToolTip(tr("Canal que dispara a varredura. Livre = mostra desde o início."));
    trig->addWidget(trigSource_);
    trigEdge_ = new QPushButton(tr("\u2191 subida"));
    trigEdge_->setCheckable(true);
    trigEdge_->setToolTip(tr("Borda: subida (\u2191) ou descida (\u2193)."));
    trig->addWidget(trigEdge_);
    trig->addStretch();
    base->addLayout(trig, 1);
    v->addLayout(base);

    connect(timePerDiv_, &Knob::indexChanged, this, [this](int i) {
        settings_.timePerDiv = timeSteps()[std::size_t(i)];
        sync();
        emit settingsChanged();
    });
    connect(delay_, &Knob::indexChanged, this, [this](int i) {
        settings_.delay = (i - kDelayCentre) * 0.5 * settings_.timePerDiv;
        sync();
        emit settingsChanged();
    });
    connect(trigLevel_, &Knob::indexChanged, this, [this](int i) {
        settings_.triggerLevel = (i - kLevelCentre) * levelStep();
        sync();
        emit settingsChanged();
    });
    connect(trigSource_, &QComboBox::activated, this, [this](int i) {
        settings_.triggerSource = i == trigSource_->count() - 1 ? -1 : i;
        sync();
        emit settingsChanged();
    });
    connect(trigEdge_, &QPushButton::toggled, this, [this](bool falling) {
        trigEdge_->setText(falling ? tr("\u2193 descida") : tr("\u2191 subida"));
        if (updating_) return;
        settings_.triggerRising = !falling;
        emit settingsChanged();
    });

    auto* line2 = new QFrame;
    line2->setFrameShape(QFrame::HLine);
    line2->setStyleSheet(themedCss(QStringLiteral("color: #2a3242;")));
    v->addWidget(line2);

    // Measuring lines (cursors).
    auto* cur = new QHBoxLayout;
    cur->addWidget(new QLabel(tr("Linhas:")));
    timeCursors_ = new QPushButton(tr("Tempo"));
    timeCursors_->setCheckable(true);
    timeCursors_->setToolTip(tr("Duas linhas verticais (A e B): mostram o tempo, Δt, a frequência 1/Δt e o valor de cada canal. "
                                "Arraste as linhas na tela."));
    levelCursors_ = new QPushButton(tr("Tensão/corrente"));
    levelCursors_->setCheckable(true);
    levelCursors_->setToolTip(tr("Duas linhas horizontais (Y1 e Y2) no canal escolhido: mostram os níveis e a diferença ΔY. "
                                 "Arraste as linhas na tela."));
    levelChannel_ = new QComboBox;
    levelChannel_->setToolTip(tr("Canal das linhas horizontais: a escala delas é a deste canal."));
    cur->addWidget(timeCursors_);
    cur->addWidget(levelCursors_);
    cur->addWidget(levelChannel_, 1);
    v->addLayout(cur);
    connect(timeCursors_, &QPushButton::toggled, this, [this](bool on) {
        if (!updating_) emit timeCursorsToggled(on);
    });
    connect(levelCursors_, &QPushButton::toggled, this, [this](bool on) {
        if (!updating_) emit levelCursorsChanged(on, std::max(0, levelChannel_->currentIndex()));
    });
    connect(levelChannel_, &QComboBox::activated, this, [this](int i) {
        if (!levelCursors_->isChecked()) levelCursors_->setChecked(true);
        else emit levelCursorsChanged(true, i);
    });
    rebuild();
}

void ScopePanel::setChannels(const QStringList& names, const QStringList& units, const QVector<QColor>& colors) {
    names_ = names;
    units_ = units;
    colors_ = colors;
    settings_.channels.resize(names.size());
    rebuild();
}

void ScopePanel::setSettings(const WaveformView::ScopeSettings& s) {
    settings_ = s;
    settings_.enabled = true;
    settings_.channels.resize(names_.size());
    sync();
}

void ScopePanel::setTimeCursorsChecked(bool on) {
    updating_ = true;
    timeCursors_->setChecked(on);
    updating_ = false;
}

void ScopePanel::setLevelCursorsChecked(bool on) {
    updating_ = true;
    levelCursors_->setChecked(on);
    updating_ = false;
}

// Units of one tenth of a division of the trigger channel.
double ScopePanel::levelStep() const {
    const int src = settings_.triggerSource;
    if (src < 0 || src >= settings_.channels.size()) return 0.1;
    return settings_.channels[src].perDiv / 10.0;
}

void ScopePanel::rebuild() {
    while (auto* item = rows_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    perDiv_.clear();
    position_.clear();
    coupling_.clear();
    for (int i = 0; i < names_.size(); ++i) {
        const QColor color = colors_.value(i, Qt::white);
        const bool amps = units_.value(i) == QLatin1String("A");
        auto* nameBox = new QVBoxLayout;
        auto* name = new QLabel(QStringLiteral("\u25CF ") + names_[i]);
        name->setStyleSheet(QStringLiteral("color: %1; font-weight: bold;").arg(color.name()));
        name->setWordWrap(true);
        auto* ac = new QPushButton(tr("DC"));
        ac->setCheckable(true);
        ac->setFixedWidth(48);
        ac->setToolTip(tr("Acoplamento: DC mostra o sinal inteiro; AC tira o valor médio."));
        auto* host = new QWidget;
        nameBox->setContentsMargins(0, 0, 0, 0);
        nameBox->addWidget(name);
        nameBox->addWidget(ac);
        nameBox->addStretch();
        host->setLayout(nameBox);
        auto* scale = new Knob(amps ? tr("A/div") : tr("V/div"));
        scale->setCount(int((amps ? ampSteps() : voltSteps()).size()));
        scale->setAccent(color);
        scale->setToolTip(tr("Escala vertical: quanto vale cada divisão (a tela tem 8)."));
        auto* pos = new Knob(tr("Posição"));
        pos->setCount(kPosSteps);
        pos->setAccent(color);
        pos->setToolTip(tr("Posição: em que altura fica o 0 deste canal (marca %1\u25B8 à esquerda).").arg(i + 1));
        rows_->addWidget(host, i, 0);
        rows_->addWidget(scale, i, 1);
        rows_->addWidget(pos, i, 2);
        perDiv_ << scale;
        position_ << pos;
        coupling_ << ac;
        connect(scale, &Knob::indexChanged, this, [this, i, amps](int k) {
            settings_.channels[i].perDiv = (amps ? ampSteps() : voltSteps())[std::size_t(k)];
            sync();
            emit settingsChanged();
        });
        connect(pos, &Knob::indexChanged, this, [this, i](int k) {
            settings_.channels[i].position = (k - kPosCentre) / 10.0;
            sync();
            emit settingsChanged();
        });
        connect(ac, &QPushButton::toggled, this, [this, i, ac](bool on) {
            ac->setText(on ? tr("AC") : tr("DC"));
            if (updating_) return;
            settings_.channels[i].ac = on;
            emit settingsChanged();
        });
    }
    rows_->setColumnStretch(0, 1);
    trigSource_->clear();
    levelChannel_->clear();
    for (const auto& n : names_) {
        trigSource_->addItem(n.section(' ', 0, 0));
        levelChannel_->addItem(n.section(' ', 0, 0));
    }
    trigSource_->addItem(tr("Livre"));
    levelCursors_->setEnabled(!names_.isEmpty());
    sync();
}

void ScopePanel::sync() {
    updating_ = true;
    for (int i = 0; i < perDiv_.size() && i < settings_.channels.size(); ++i) {
        const auto& c = settings_.channels[i];
        const bool amps = units_.value(i) == QLatin1String("A");
        const auto& steps = amps ? ampSteps() : voltSteps();
        perDiv_[i]->setIndex(closest(steps, c.perDiv));
        perDiv_[i]->setValueText(UiText::format(c.perDiv, amps ? "A" : "V", 3));
        position_[i]->setIndex(kPosCentre + int(std::lround(c.position * 10.0)));
        position_[i]->setValueText(divText(c.position));
        coupling_[i]->setChecked(c.ac);
    }
    timePerDiv_->setIndex(closest(timeSteps(), settings_.timePerDiv));
    timePerDiv_->setValueText(UiText::format(settings_.timePerDiv, "s", 3));
    delay_->setIndex(kDelayCentre + int(std::lround(settings_.delay / (0.5 * settings_.timePerDiv))));
    {
        QString t = UiText::format(settings_.delay, "s", 3);
        if (settings_.delay > 0) t.prepend(QLatin1Char('+'));
        delay_->setValueText(std::fabs(settings_.delay) < 1e-15 ? QStringLiteral("0 s") : t);
    }
    const int src = settings_.triggerSource;
    trigSource_->setCurrentIndex(src >= 0 && src < names_.size() ? src : trigSource_->count() - 1);
    trigEdge_->setChecked(!settings_.triggerRising);
    const bool free = src < 0 || src >= names_.size();
    trigLevel_->setEnabled(!free);
    trigLevel_->setIndex(kLevelCentre + int(std::lround(settings_.triggerLevel / levelStep())));
    const std::string unit = !free && src < units_.size() ? units_[src].toStdString() : "V";
    trigLevel_->setValueText(free ? tr("livre") : UiText::format(settings_.triggerLevel, unit, 3));
    if (!free) trigLevel_->setAccent(colors_.value(src, themed(0xf5a524)));
    if (auto* b = mode_->button(settings_.single ? 1 : 0)) b->setChecked(true);
    updating_ = false;
}

} // namespace simc::ui

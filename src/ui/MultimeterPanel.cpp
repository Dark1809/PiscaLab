// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "MultimeterPanel.h"
#include "Theme.h"

#include "UiText.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace simc::ui {

using instruments::DmmDisplay;
using instruments::DmmMode;
using instruments::DmmState;

MultimeterPanel::MultimeterPanel(QWidget* parent) : QWidget(parent) {
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(10, 8, 10, 8);
    v->setSpacing(6);

    auto* head = new QHBoxLayout;
    auto* title = new QLabel(tr("Multímetro"));
    title->setStyleSheet(QStringLiteral("font-weight: bold;"));
    head->addWidget(title);
    head->addStretch();
    range_ = new QComboBox;
    range_->setToolTip(tr("Faixa do medidor. Em Auto ele escolhe sozinho; numa faixa fixa, valores acima dela mostram OL."));
    head->addWidget(range_);
    v->addLayout(head);

    // The display: greenish LCD with big digits.
    auto* lcd = new QFrame;
    lcd->setObjectName(QStringLiteral("dmmLcd"));
    lcd->setStyleSheet(QStringLiteral("#dmmLcd { background: #c9d6b8; border-radius: 6px; }"));
    lcd->setFixedHeight(64);
    auto* lh = new QHBoxLayout(lcd);
    lh->setContentsMargins(10, 4, 10, 4);
    digits_ = new QLabel(QStringLiteral("----"));
    digits_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    digits_->setStyleSheet(QStringLiteral("background: transparent; color: #1b2316; font-family: monospace; font-size: 34px; font-weight: bold;"));
    unit_ = new QLabel(QStringLiteral("V"));
    unit_->setAlignment(Qt::AlignLeft | Qt::AlignBottom);
    unit_->setStyleSheet(QStringLiteral("background: transparent; color: #1b2316; font-family: monospace; font-size: 16px; font-weight: bold;"));
    lh->addWidget(digits_, 1);
    lh->addWidget(unit_);
    v->addWidget(lcd);

    // Modes.
    modes_ = new QButtonGroup(this);
    modes_->setExclusive(true);
    auto* grid = new QGridLayout;
    grid->setSpacing(4);
    const std::pair<DmmMode, QString> defs[] = {{DmmMode::VoltsDc, tr("V DC")}, {DmmMode::VoltsAc, tr("V AC")},
                                                {DmmMode::Ohms, tr("Ω")},       {DmmMode::AmpsDc, tr("A DC")},
                                                {DmmMode::AmpsAc, tr("A AC")}, {DmmMode::Diode, tr("Diodo")}};
    int i = 0;
    for (const auto& [m, text] : defs) {
        auto* b = new QPushButton(text);
        b->setCheckable(true);
        b->setChecked(m == mode_);
        modes_->addButton(b, int(m));
        grid->addWidget(b, i / 3, i % 3);
        ++i;
    }
    v->addLayout(grid);
    connect(modes_, &QButtonGroup::idClicked, this, [this](int id) {
        mode_ = DmmMode(id);
        fillRanges();
        emit settingsChanged();
    });
    connect(range_, &QComboBox::activated, this, [this] { emit settingsChanged(); });

    // Leads.
    auto* leads = new QGridLayout;
    leads->setSpacing(4);
    auto* placeRed = new QPushButton(tr("Ponta +"));
    placeRed->setToolTip(tr("Coloca a ponta vermelha: clique depois no ponto do circuito."));
    placeRed->setStyleSheet(themedCss(QStringLiteral("color: #f05a5a;")));
    auto* placeBlack = new QPushButton(tr("Ponta −"));
    placeBlack->setToolTip(tr("Coloca a ponta preta: clique depois na referência, normalmente o terra."));
    red_ = new QLabel;
    black_ = new QLabel;
    leads->addWidget(placeRed, 0, 0);
    leads->addWidget(red_, 0, 1);
    leads->addWidget(placeBlack, 1, 0);
    leads->addWidget(black_, 1, 1);
    leads->setColumnStretch(1, 1);
    v->addLayout(leads);
    connect(placeRed, &QPushButton::clicked, this, &MultimeterPanel::placeRedLead);
    connect(placeBlack, &QPushButton::clicked, this, &MultimeterPanel::placeBlackLead);

    note_ = new QLabel;
    note_->setWordWrap(true);
    v->addWidget(note_);
    v->addStretch(1);

    fillRanges();
    setLeads({}, {});
    setNote(tr("Com as pontas o medidor não interfere no circuito. Para medir como na bancada, ligue o "
               "voltímetro ou o amperímetro no circuito."));
}

void MultimeterPanel::fillRanges() {
    range_->clear();
    range_->addItem(tr("Auto-faixa"));
    for (double r : instruments::dmmRanges(mode_))
        range_->addItem(UiText::format(r, instruments::dmmUnit(mode_)));
    range_->setCurrentIndex(0); // a new mode starts in auto range
    range_->setEnabled(mode_ != DmmMode::Diode);
}

void MultimeterPanel::setMode(DmmMode m) {
    if (m == mode_) return;
    mode_ = m;
    if (auto* b = modes_->button(int(m))) b->setChecked(true);
    fillRanges();
    emit settingsChanged();
}

int MultimeterPanel::rangeIndex() const { return std::max(0, range_->currentIndex()); }

QPushButton* MultimeterPanel::modeButton(DmmMode m) const { return qobject_cast<QPushButton*>(modes_->button(int(m))); }

void MultimeterPanel::setDisplay(const DmmDisplay& d) {
    digits_->setText(QString::fromStdString(d.digits));
    unit_->setText(d.state == DmmState::Reading || d.state == DmmState::Overload ? QString::fromStdString(d.unit)
                                                                                 : QString());
}

QString MultimeterPanel::displayText() const {
    return unit_->text().isEmpty() ? digits_->text() : digits_->text() + QLatin1Char(' ') + unit_->text();
}

void MultimeterPanel::setLeads(const QString& red, const QString& black) {
    auto line = [](const QString& v) { return v.isEmpty() ? tr("não colocada") : v; };
    red_->setText(line(red));
    black_->setText(line(black));
    red_->setStyleSheet(themedCss(red.isEmpty() ? QStringLiteral("color: #9aa4b5;") : QString()));
    black_->setStyleSheet(themedCss(black.isEmpty() ? QStringLiteral("color: #9aa4b5;") : QString()));
}

void MultimeterPanel::setNote(const QString& text, bool warning) {
    note_->setText(text);
    note_->setStyleSheet(themedCss(warning ? QStringLiteral("color: #e0b050;") : QStringLiteral("color: #9aa4b5;")));
}

} // namespace simc::ui

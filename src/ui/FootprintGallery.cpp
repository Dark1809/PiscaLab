// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "FootprintGallery.h"

#include "BoardText.h"
#include "ScreenFit.h"
#include "Theme.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace simc::ui {

using namespace pcb;

namespace {
constexpr QSize kPicture(168, 118), kCard(190, 184);
}

FootprintGallery::FootprintGallery(const BoardPart& part, const PartLook& look, std::vector<FootprintChoice> choices, int current, QWidget* parent)
    : QDialog(parent), part_(part), look_(look), choices_(std::move(choices)), scenes_(choices_.size()), list_(new QListWidget), view_(new Board3DView),
      name_(new QLabel), facts_(new QLabel), work_(new QTimer(this)) {
    setWindowTitle(tr("Escolher em 3D: %1").arg(QString::fromStdString(part.value.empty() ? part.reference : part.reference + " · " + part.value)));
    auto* page = new QVBoxLayout(this);
    page->setSpacing(10);
    auto* help = new QLabel(tr("Escolha a que se parece com a peça que você tem. Dois cliques já usam. Arraste a figura grande para girar."));
    help->setObjectName("help");
    help->setWordWrap(true);
    page->addWidget(help);

    auto* row = new QHBoxLayout;
    row->setSpacing(12);
    list_->setObjectName("galleryList");
    list_->setViewMode(QListView::IconMode);
    list_->setResizeMode(QListView::Adjust);
    list_->setMovement(QListView::Static);
    list_->setIconSize(kPicture);
    list_->setGridSize(kCard);
    list_->setWordWrap(true);
    list_->setUniformItemSizes(true);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    // Three cards side by side.
    list_->setMinimumWidth(kCard.width() * 2 + 30);
    for (std::size_t i = 0; i < choices_.size(); ++i) {
        QPixmap blank(kPicture);
        blank.fill(themed(0x171b22));
        auto* item = new QListWidgetItem(QIcon(blank), BoardWords::choice(choices_[i]));
        item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
        item->setSizeHint(kCard);
        item->setToolTip(item->text());
        list_->addItem(item);
    }
    row->addWidget(list_, 3);

    auto* side = new QVBoxLayout;
    view_->setMinimumSize(300, 240);
    side->addWidget(view_, 1);
    name_->setObjectName("panelTitle");
    name_->setWordWrap(true);
    side->addWidget(name_);
    facts_->setObjectName("help");
    facts_->setWordWrap(true);
    side->addWidget(facts_);
    row->addLayout(side, 2);
    page->addLayout(row, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* use = buttons->addButton(tr("Usar esta"), QDialogButtonBox::AcceptRole);
    use->setObjectName("primaryButton");
    use->setDefault(true);
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    page->addWidget(buttons);

    connect(list_, &QListWidget::currentRowChanged, this, &FootprintGallery::showChoice);
    connect(list_, &QListWidget::itemActivated, this, &QDialog::accept);
    resizeToScreen(this, {1080, 660});
    list_->setCurrentRow(std::max(0, current));

    // One picture at a time, so that the window opens at once.
    connect(work_, &QTimer::timeout, this, &FootprintGallery::drawNext);
    work_->start(0);
}

void FootprintGallery::build(int i) {
    if (!scenes_[i].mesh.empty()) return;
    // Printed with the name of a part that is made that way.
    PartLook look = look_;
    const std::string& names = choices_[i].examples;
    if (look.mark.empty()) look.mark = names.substr(0, names.find(','));
    scenes_[i] = Board3DWindow::partScene(part_, choices_[i].footprint, look);
}

int FootprintGallery::chosen() const { return list_->currentRow(); }

void FootprintGallery::drawNext() {
    if (ready()) return work_->stop();
    const int i = next_++;
    build(i);
    const double dpr = devicePixelRatioF();
    const QSize size = kPicture * dpr;
    Camera3D camera{-28, 34, 1, {}};
    camera.zoom = Renderer3D::fit(scenes_[i], camera, size);
    QPixmap picture = QPixmap::fromImage(renderer_.render(scenes_[i], camera, size, themed(0x2a3346), themed(0x12161d), true));
    picture.setDevicePixelRatio(dpr);
    QIcon icon;
    // Choosing it must not tint the colours of the part.
    for (auto mode : {QIcon::Normal, QIcon::Selected}) icon.addPixmap(picture, mode);
    list_->item(i)->setIcon(icon);
}

void FootprintGallery::showChoice(int i) {
    if (i < 0) return;
    const FootprintChoice& c = choices_[i];
    build(i);
    view_->setScene(scenes_[i]);
    view_->look(-28, 34);
    name_->setText(BoardWords::footprint(c.footprint));
    QStringList facts;
    const auto f = makeFootprint(c.footprint);
    if (!f) return facts_->clear();
    facts << (f->surfaceMount() ? tr("SMD: soldada por cima da placa, sem furo.") : tr("Com pernas: passa pelos furos da placa."));
    if (!c.examples.empty()) facts << (part_.kind == "resistor" ? tr("Potência: %1") : tr("Exemplos: %1")).arg(QString::fromStdString(c.examples));
    if (!c.order.empty()) facts << tr("Ordem dos pinos (1, 2, 3): %1").arg(QString::fromStdString(c.order));
    facts << tr("Espaço na placa: %1 × %2. Altura de uns %3 mm.")
                 .arg(BoardWords::millimetres(f->courtyard.width(), 1), BoardWords::millimetres(f->courtyard.height(), 1))
                 .arg(int(std::ceil(modelHeights(scenes_[i].mesh).above)));
    facts_->setText(facts.join(QLatin1Char('\n')));
}

} // namespace simc::ui

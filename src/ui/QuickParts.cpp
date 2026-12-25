// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "QuickParts.h"

#include "SchematicView.h"
#include "SymbolPainter.h"
#include "Theme.h"
#include "UiText.h"

#include "simc/core/ComponentFactory.h"
#include "simc/library/Library.h"

#include <QEvent>
#include <QGridLayout>
#include <QIcon>
#include <QPainter>
#include <QToolButton>

#include <algorithm>

namespace simc::ui {

namespace {

constexpr QSize kIconSize(38, 30);

// The symbol as it is drawn on the schematic, fitted to the button.
QIcon symbolIcon(const std::string& kind) {
    constexpr double kScale = 3; // sharp on screens of any density
    const SymbolShape s = symbolShape(kind);
    double x0 = s.bodyMin.x, x1 = s.bodyMax.x, y0 = s.bodyMin.y, y1 = s.bodyMax.y;
    for (const auto& pin : s.pins) {
        x0 = std::min<double>(x0, pin.x);
        x1 = std::max<double>(x1, pin.x);
        y0 = std::min<double>(y0, pin.y);
        y1 = std::max<double>(y1, pin.y);
    }
    const double w = kIconSize.width() - 4, h = kIconSize.height() - 4;
    const double u = std::min({9.0, w / std::max(1.0, x1 - x0), h / std::max(1.0, y1 - y0)});
    QPixmap pm(kIconSize * kScale);
    pm.setDevicePixelRatio(kScale);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(kIconSize.width() / 2.0 - u * (x0 + x1) / 2, kIconSize.height() / 2.0 - u * (y0 + y1) / 2);
    p.setPen(QPen(themed(0x7fa8f5), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    SymbolPainter::draw(p, kind, u);
    return QIcon(pm);
}

} // namespace

QuickParts::QuickParts(library::LibraryManager* libs, SchematicView* view, QWidget* toolBox)
    : FloatingBox(QStringLiteral("quickparts"), false, view), libs_(libs), view_(view), tools_(toolBox) {
    box_ = new QGridLayout(this);
    box_->setContentsMargins(4, 4, 4, 4);
    box_->setSpacing(2);
    setStyleSheet(styleSheet() + QStringLiteral("#quickparts QToolButton { font-size: 10px; }"));
    const struct {
        const char* id;
        const char* kind;
        QString label;
    } parts[] = {
        {"fonte-tensao-dc", "vdc", tr("Tensão")},   {"gerador-dc", "vgen", tr("Gerador")},
        {"terra", "ground", tr("Terra")},           {"resistor", "resistor", tr("Resistor")},
        {"capacitor", "capacitor", tr("Capacitor")}, {"indutor", "inductor", tr("Indutor")},
    };
    for (const auto& part : parts) {
        auto* b = new QToolButton;
        b->setObjectName(QStringLiteral("quick-") + QLatin1String(part.kind));
        b->setCheckable(true);
        b->setFocusPolicy(Qt::NoFocus); // the keys stay with the drawing
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setIcon(symbolIcon(part.kind));
        b->setIconSize(kIconSize);
        b->setText(part.label);
        b->setToolTip(tr("%1: cada clique no desenho põe uma cópia; Esc termina.").arg(UiText::kindName(part.kind)));
        const int i = int(items_.size());
        items_.push_back({QLatin1String(part.id), QLatin1String(part.kind), UiText::kindName(part.kind), b});
        connect(b, &QToolButton::clicked, this, [this, i] { place(items_[i]); });
    }
    connect(view_, &SchematicView::toolChanged, this, [this] {
        // Another tool, or another part: place() presses its own button after.
        for (const Item& item : items_) item.button->setChecked(false);
    });
    // All of the same width, the one of the longest name.
    int widest = 0;
    ensurePolished();
    for (const Item& item : items_) {
        item.button->setParent(this);
        item.button->ensurePolished();
        widest = std::max(widest, item.button->sizeHint().width());
    }
    for (const Item& item : items_) item.button->setFixedWidth(widest);
    tools_->installEventFilter(this);
    relayout();
    placeBesideTools();
    show();
}

QToolButton* QuickParts::button(const QString& kind) const {
    for (const Item& item : items_)
        if (item.kind == kind) return item.button;
    return nullptr;
}

void QuickParts::setWanted(bool on) {
    wanted_ = on;
    setVisible(wanted_ && !simulating_);
}

void QuickParts::setSimulating(bool on) {
    simulating_ = on;
    setVisible(wanted_ && !simulating_);
}

void QuickParts::arrange(int lanes) {
    while (QLayoutItem* item = box_->takeAt(0)) delete item;
    auto put = [this](QWidget* w, int along, int lane, int span) {
        if (vertical()) box_->addWidget(w, along, lane, 1, span, Qt::AlignCenter);
        else box_->addWidget(w, lane, along, span, 1, Qt::AlignCenter);
    };
    put(grip(), 0, 0, lanes);
    for (int i = 0; i < int(items_.size()); ++i) put(items_[i].button, 1 + i / lanes, i % lanes, 1);
    put(flip(), 1 + (int(items_.size()) + lanes - 1) / lanes, 0, lanes);
    box_->activate();
    adjustSize();
}

bool QuickParts::eventFilter(QObject* watched, QEvent* e) {
    if (watched == tools_ && (e->type() == QEvent::Resize || e->type() == QEvent::Move)) placeBesideTools();
    return FloatingBox::eventFilter(watched, e);
}

void QuickParts::placeBesideTools() {
    if (placedByUser()) return;
    QPoint p(tools_->geometry().right() + 9, tools_->y());
    if (p.x() + width() > view_->width()) p = {10, tools_->geometry().bottom() + 9}; // no room there: below
    setHome(p);
}

void QuickParts::place(const Item& item) {
    // A second click on the pressed button puts the part down.
    if (!item.button->isChecked()) {
        view_->setTool(SchematicView::Tool::Select);
        return;
    }
    std::unique_ptr<Component> part;
    if (libs_)
        if (const auto r = libs_->find(item.libraryId.toStdString())) part = library::instantiate(*r->def, std::string(), "X");
    if (!part) part = ComponentFactory::create(item.kind.toStdString(), "X");
    view_->startPlacingComponent(std::move(part), item.name);
    item.button->setChecked(true);
}

} // namespace simc::ui

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "ProjectCard.h"
#include "Theme.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace simc::ui {

ProjectCard::ProjectCard(const QString& title, const QString& subtitle, QWidget* parent)
    : QAbstractButton(parent), subtitle_(subtitle) {
    setText(title);
    setAccessibleName(title);
    setAccessibleDescription(subtitle);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
}

void ProjectCard::setPicture(const QPixmap& picture, const QString& note) {
    picture_ = picture;
    note_ = note;
    update();
}

QRect ProjectCard::removeArea() const { return QRect(width() - 32, 8, 24, 24); }

void ProjectCard::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const bool hot = underMouse() || hasFocus();
    const QRectF frame = QRectF(rect()).adjusted(1, 1, -1, -1);
    QPainterPath shape;
    shape.addRoundedRect(frame, 10, 10);
    p.fillPath(shape, isDown() ? themed(0x1e2a40) : hot ? themed(0x1a2335) : themed(0x151b27));

    p.save();
    p.setClipPath(shape);
    const QRectF pic(frame.left(), frame.top(), frame.width(), height() - kTextHeight);
    p.fillRect(pic, themed(0x10151f));
    if (!picture_.isNull()) {
        const QSizeF size = QSizeF(picture_.deviceIndependentSize()).scaled(pic.size(), Qt::KeepAspectRatio);
        QRectF target(QPointF(), size);
        target.moveCenter(pic.center());
        p.drawPixmap(target, picture_, QRectF(picture_.rect()));
    } else {
        p.setPen(themed(0xf5a623));
        p.drawText(pic.adjusted(16, 8, -16, -8), Qt::AlignCenter | Qt::TextWordWrap, note_);
    }
    p.restore();

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(hot ? themed(0x4f7cd6) : themed(0x2a3344), hot ? 2 : 1));
    p.drawPath(shape);

    const QRectF label(frame.left() + 12, pic.bottom() + 8, frame.width() - 24, 20);
    QFont f = font();
    f.setPixelSize(14);
    f.setBold(true);
    p.setFont(f);
    p.setPen(themed(0xe6eaf2));
    p.drawText(label, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(text(), Qt::ElideRight, int(label.width())));
    f.setBold(false);
    f.setPixelSize(12);
    p.setFont(f);
    p.setPen(themed(0x9aa4b5));
    p.drawText(label.translated(0, 20), Qt::AlignLeft | Qt::AlignVCenter,
               p.fontMetrics().elidedText(subtitle_, Qt::ElideRight, int(label.width())));

    if (removable_ && hot) {
        const QRectF r = removeArea();
        const bool over = removeArea().contains(mapFromGlobal(QCursor::pos()));
        p.setPen(Qt::NoPen);
        p.setBrush(over ? themed(0x3a445a) : themed(0x1a2130, 230));
        p.drawEllipse(r);
        p.setPen(QPen(themed(0xe6eaf2), 1.6, Qt::SolidLine, Qt::RoundCap));
        const QPointF c = r.center();
        p.drawLine(c - QPointF(4, 4), c + QPointF(4, 4));
        p.drawLine(c - QPointF(4, -4), c + QPointF(4, -4));
    }
}

void ProjectCard::mouseMoveEvent(QMouseEvent* e) {
    if (removable_) {
        const bool over = removeArea().contains(e->position().toPoint());
        setToolTip(over ? tr("Tirar da lista (não apaga o arquivo)") : statusTip());
        update();
    }
    QAbstractButton::mouseMoveEvent(e);
}

void ProjectCard::mousePressEvent(QMouseEvent* e) {
    if (removable_ && e->button() == Qt::LeftButton && removeArea().contains(e->position().toPoint())) {
        emit removeRequested();
        return;
    }
    QAbstractButton::mousePressEvent(e);
}

void ProjectCard::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) click();
    else if (removable_ && e->key() == Qt::Key_Delete) emit removeRequested();
    else QAbstractButton::keyPressEvent(e);
}

CardGrid::CardGrid(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void CardGrid::setCards(QVector<ProjectCard*> cards) {
    for (auto* c : cards_) {
        c->hide();
        c->deleteLater(); // may be the card whose signal brought us here
    }
    cards_ = std::move(cards);
    for (auto* c : cards_) {
        c->setParent(this);
        c->show();
    }
    arrange();
}

void CardGrid::arrange() {
    constexpr int gap = 14;
    // Up to about seven columns the cards keep their size; after that they grow.
    const int minWidth = std::clamp(width() / 7, 225, 330);
    const int columns = std::max(1, (width() + gap) / (minWidth + gap));
    const int w = (width() - gap * (columns - 1)) / columns;
    // With few columns the screen is small: keep the cards short.
    const int h = ProjectCard::heightFor(columns > 3 ? w : 0);
    for (int i = 0; i < cards_.size(); ++i)
        cards_[i]->setGeometry((i % columns) * (w + gap), (i / columns) * (h + gap), w, h);
    const int rows = (int(cards_.size()) + columns - 1) / columns;
    setFixedHeight(rows ? rows * (h + gap) - gap : 0);
}

} // namespace simc::ui

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#pragma once

#include <QAbstractButton>
#include <QPixmap>
#include <QVector>

#include <algorithm>

namespace simc::ui {

// A clickable card with a picture of the circuit, a title and a second line.
class ProjectCard : public QAbstractButton {
    Q_OBJECT
public:
    // Wider cards (large monitors) get a taller picture.
    static int heightFor(int width) { return std::max(118, width * 9 / 20) + kTextHeight; }

    ProjectCard(const QString& title, const QString& subtitle, QWidget* parent = nullptr);

    // A null picture shows `note` in its place (missing or damaged file).
    void setPicture(const QPixmap& picture, const QString& note = {});
    bool hasPicture() const { return !picture_.isNull(); }
    QString subtitle() const { return subtitle_; }
    // Shows the "×" in the corner while the mouse is over the card.
    void setRemovable(bool on) { removable_ = on; }
    QRect removeArea() const;

    QSize sizeHint() const override { return {240, heightFor(240)}; }

signals:
    void removeRequested();

protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    static constexpr int kTextHeight = 56;
    QString subtitle_;
    QPixmap picture_;
    QString note_;
    bool removable_ = false;
};

// Lays the cards out in as many equal columns as fit the width.
class CardGrid : public QWidget {
    Q_OBJECT
public:
    explicit CardGrid(QWidget* parent = nullptr);
    void setCards(QVector<ProjectCard*> cards);
    const QVector<ProjectCard*>& cards() const { return cards_; }

protected:
    void resizeEvent(QResizeEvent*) override { arrange(); }

private:
    void arrange();
    QVector<ProjectCard*> cards_;
};

} // namespace simc::ui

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

#include "OrientationCube.h"
#include "Render3D.h"

#include "simc/pcb/Board.h"

#include <QPointer>
#include <QWidget>

class QAction;
class QComboBox;
class QLabel;
class QTimer;
class QVariantAnimation;

namespace simc::ui {

class EditorDocument;

// The board as it will look when it is ready, turned with the mouse.
class Board3DView : public QWidget {
    Q_OBJECT
public:
    explicit Board3DView(QWidget* parent = nullptr);

    void setScene(Scene3D scene);
    const Scene3D& scene() const { return scene_; }
    const Camera3D& camera() const { return camera_; }
    void look(double yaw, double pitch); // and brings the whole board back
    void flyTo(double yaw, double pitch); // the same, turning until there
    bool flying() const;
    std::optional<int> partAt(QPointF at) const;
    // A sharp picture of what is seen.
    QImage picture(QSize size);

signals:
    void hovered(int part); // 0 = none
    void clicked(int part);
    void guide(const QString& text); // about the cube; empty = nothing

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void leaveEvent(QEvent*) override;
    void changeEvent(QEvent*) override;

private:
    void fit();   // the whole board, until the user zooms or moves it
    void moved(); // draws fast now and well when it stops
    void shift(QPointF pixels);
    void zoomAt(QPointF at, double factor);
    void turn(double yaw, double pitch);
    void point(OrientationCube::Spot spot); // the mouse is there

    Scene3D scene_;
    Camera3D camera_;
    Renderer3D renderer_;
    QImage image_;
    bool fine_ = true;
    bool fitted_ = true;
    QTimer* rest_;
    QPointF pressed_, last_;
    bool dragged_ = false;
    OrientationCube::Spot spot_; // of the cube, under the mouse
    bool onCube_ = false;        // where the button went down
    QVariantAnimation* flight_;
    Camera3D start_, end_;
};

class Board3DWindow : public QWidget {
    Q_OBJECT
public:
    explicit Board3DWindow(EditorDocument* doc, QWidget* parent);

    void setDocument(EditorDocument* doc);
    Board3DView* view() const { return view_; }
    void setPartsShown(bool on);
    bool saveImage(QString path = {}); // asks for it when empty

    struct Paint {
        QRgb mask, copper, ink; // copper: how a track looks under the mask
    };
    static Paint paint(const QString& colour);
    // One face as a picture: varnish, copper, pads and white ink, with the
    // holes cut out. Seen from above, the bottom one too.
    static QImage face(const pcb::Board& b, pcb::Side side, const Paint& paint, bool shadows);
    static Scene3D buildScene(const EditorDocument& doc, const QString& colour, bool parts);
    // One part alone, on a piece of board, in another package.
    static Scene3D partScene(const pcb::BoardPart& part, const std::string& footprint, const pcb::PartLook& look);
    // What the drawing says about the part: value, colour, name of the chip.
    static pcb::PartLook look(const EditorDocument& doc, const pcb::BoardPart& part);

signals:
    void partClicked(int part);

protected:
    void showEvent(QShowEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    static Scene3D sceneOf(const pcb::Board& b, const QString& colour, bool parts, std::function<pcb::PartLook(const pcb::BoardPart&)> look);
    void refreshSoon();
    void refresh();

    QPointer<EditorDocument> doc_;
    Board3DView* view_;
    QAction* parts_;
    QComboBox* colour_;
    QLabel *hint_, *size_;
    QTimer* due_;
    bool stale_ = true;
};

} // namespace simc::ui

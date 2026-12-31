// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "Board3DWindow.h"

#include "BoardText.h"
#include "EditorDocument.h"
#include "Project.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "simc/pcb/BoardShape.h"
#include "simc/pcb/CopperFill.h"
#include "simc/pcb/Gerber.h"

#include <QAction>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageWriter>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace simc::ui {

using namespace pcb;

namespace {

constexpr double kFastPixels = 1.1e6; // while it turns

QPolygonF polygon(const std::vector<Pt>& pts) {
    QPolygonF p;
    for (Pt q : pts) p << QPointF(q.x, q.y);
    return p;
}

QPointF at(Pt p) { return {double(p.x), double(p.y)}; }

PartLook lookOf(const EditorDocument& doc, const BoardPart& p) {
    PartLook look;
    for (const auto& part : doc.schematic().parts()) {
        const Component& c = *part.component;
        if (p.boardOnly || c.reference() != p.reference) continue;
        look.value = c.parameter(c.kindId() == "crystal" ? "frequency" : "value");
        look.colour = int(c.parameter("color").value_or(0));
        // A chip has its name printed; "ESP32 (placa de 30 pinos)" -> "ESP32".
        if (c.boxDefinition()) look.mark = p.value.substr(0, p.value.find(" ("));
        break;
    }
    return look;
}

} // namespace

// --- the picture that turns ---------------------------------------------------

Board3DView::Board3DView(QWidget* parent) : QWidget(parent), rest_(new QTimer(this)), flight_(new QVariantAnimation(this)) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(320, 240);
    setAttribute(Qt::WA_OpaquePaintEvent);
    rest_->setSingleShot(true);
    rest_->setInterval(140);
    connect(rest_, &QTimer::timeout, this, [this] {
        fine_ = true;
        image_ = {};
        update();
    });
    flight_->setStartValue(0.0);
    flight_->setEndValue(1.0);
    flight_->setDuration(260);
    flight_->setEasingCurve(QEasingCurve::InOutCubic);
    connect(flight_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        const double k = v.toDouble();
        camera_.yaw = std::remainder(start_.yaw + std::remainder(end_.yaw - start_.yaw, 360.0) * k, 360.0);
        camera_.pitch = start_.pitch + (end_.pitch - start_.pitch) * k;
        camera_.zoom = start_.zoom * std::pow(end_.zoom / start_.zoom, k);
        camera_.pan = start_.pan * float(1 - k);
        moved();
    });
    connect(flight_, &QVariantAnimation::finished, this, [this] { look(end_.yaw, end_.pitch); });
}

void Board3DView::setScene(Scene3D scene) {
    scene_ = std::move(scene);
    fit();
    image_ = {};
    update();
}

bool Board3DView::flying() const { return flight_->state() == QAbstractAnimation::Running; }

void Board3DView::flyTo(double yaw, double pitch) {
    flight_->stop();
    start_ = camera_;
    end_ = {yaw, pitch, 1, {}};
    end_.zoom = Renderer3D::fit(scene_, end_, size());
    flight_->start();
}

void Board3DView::look(double yaw, double pitch) {
    flight_->stop();
    camera_ = {yaw, pitch, 1, {}};
    fitted_ = true;
    fit();
    fine_ = true;
    image_ = {};
    update();
}

void Board3DView::fit() {
    if (fitted_) camera_.zoom = Renderer3D::fit(scene_, camera_, size());
}

std::optional<int> Board3DView::partAt(QPointF p) const { return Renderer3D::partAt(scene_, camera_, size(), p); }

QImage Board3DView::picture(QSize size) {
    return renderer_.render(scene_, camera_, size, themed(0x2a3447), themed(0x0f141d), true);
}

void Board3DView::moved() {
    fine_ = false;
    image_ = {};
    rest_->start();
    update();
}

void Board3DView::paintEvent(QPaintEvent*) {
    const double ratio = devicePixelRatioF();
    if (image_.isNull()) {
        QSize s = (QSizeF(size()) * ratio).toSize();
        const double pixels = double(s.width()) * s.height();
        if (!fine_ && pixels > kFastPixels) s *= std::sqrt(kFastPixels / pixels);
        // Four times the pixels of a very large screen would take too long,
        // and there they are too small to see.
        image_ = renderer_.render(scene_, camera_, s, themed(0x2a3447), themed(0x0f141d), fine_ && pixels < 5e6);
    }
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(rect(), image_);
    OrientationCube::paint(p, size(), camera_, spot_);
}

void Board3DView::resizeEvent(QResizeEvent*) {
    fit();
    moved();
}

void Board3DView::mousePressEvent(QMouseEvent* e) {
    pressed_ = last_ = e->position();
    dragged_ = false;
    flight_->stop();
    point(OrientationCube::spotAt(size(), camera_, pressed_));
    onCube_ = spot_ && e->button() == Qt::LeftButton;
}

// The wheel is also a button: twice shows the whole board.
void Board3DView::mouseDoubleClickEvent(QMouseEvent* e) {
    mousePressEvent(e);
    if (e->button() == Qt::MiddleButton) flyTo(camera_.yaw, camera_.pitch);
}

void Board3DView::point(OrientationCube::Spot spot) {
    if (spot == spot_) return;
    spot_ = spot;
    emit guide(OrientationCube::describe(spot));
    update();
}

void Board3DView::mouseMoveEvent(QMouseEvent* e) {
    if (!e->buttons()) {
        point(OrientationCube::spotAt(size(), camera_, e->position()));
        if (spot_) {
            setCursor(Qt::PointingHandCursor);
            return;
        }
        const int part = partAt(e->position()).value_or(0);
        setCursor(part ? Qt::PointingHandCursor : Qt::OpenHandCursor);
        emit hovered(part);
        return;
    }
    if (!dragged_ && (e->position() - pressed_).manhattanLength() < 4) return;
    dragged_ = true;
    setCursor(Qt::ClosedHandCursor);
    const QPointF d = e->position() - last_;
    last_ = e->position();
    // As in the programs for technical drawing: the wheel button moves, and
    // with Shift turns. The left button turns too, for who has no wheel.
    const bool shifted = e->modifiers() & Qt::ShiftModifier;
    if (onCube_ || (e->buttons() == Qt::LeftButton && !shifted) || (e->buttons() == Qt::MiddleButton && shifted)) turn(-d.x() * 0.45, d.y() * 0.45);
    else shift(d);
}

void Board3DView::mouseReleaseEvent(QMouseEvent* e) {
    setCursor(Qt::OpenHandCursor);
    const bool cube = std::exchange(onCube_, false);
    if (dragged_ || e->button() != Qt::LeftButton) return;
    if (cube) {
        const auto to = OrientationCube::viewOf(spot_, camera_);
        flyTo(to.yaw, to.pitch);
    } else if (const int part = partAt(e->position()).value_or(0)) {
        emit clicked(part);
    }
}

void Board3DView::leaveEvent(QEvent*) {
    point({});
    emit hovered(0);
}

void Board3DView::changeEvent(QEvent* e) {
    if (e->type() == QEvent::PaletteChange) image_ = {};
    QWidget::changeEvent(e);
}

void Board3DView::turn(double yaw, double pitch) {
    flight_->stop();
    camera_.yaw = std::remainder(camera_.yaw + yaw, 360.0);
    camera_.pitch = std::clamp(camera_.pitch + pitch, -90.0, 90.0);
    moved();
}

void Board3DView::shift(QPointF pixels) {
    const auto a = Renderer3D::axes(camera_);
    const float k = float(1 / Renderer3D::scale(scene_, camera_, size()));
    Vec3 pan = camera_.pan - a.right * float(pixels.x() * k) + a.up * float(pixels.y() * k);
    if (const float l = pan.length(); l > scene_.radius) pan = pan * (scene_.radius / l); // never out of sight
    camera_.pan = pan;
    fitted_ = false;
    moved();
}

// What is under the mouse stays there.
void Board3DView::zoomAt(QPointF p, double factor) {
    flight_->stop();
    const double zoom = std::clamp(camera_.zoom * factor, 0.4, 25.0);
    const QPointF off = QRectF(rect()).center() - p;
    const double change = zoom / camera_.zoom;
    camera_.zoom = zoom;
    shift(off * (change - 1));
}

void Board3DView::wheelEvent(QWheelEvent* e) { zoomAt(e->position(), std::pow(1.2, e->angleDelta().y() / 120.0)); }

void Board3DView::keyPressEvent(QKeyEvent* e) {
    switch (e->key()) {
    case Qt::Key_Left: return turn(10, 0);
    case Qt::Key_Right: return turn(-10, 0);
    case Qt::Key_Up: return turn(0, 10);
    case Qt::Key_Down: return turn(0, -10);
    case Qt::Key_Plus:
    case Qt::Key_Equal: return zoomAt(QRectF(rect()).center(), 1.2);
    case Qt::Key_Minus: return zoomAt(QRectF(rect()).center(), 1 / 1.2);
    case Qt::Key_Home: return flyTo(OrientationCube::kHome.yaw, OrientationCube::kHome.pitch);
    case Qt::Key_Z: return flyTo(camera_.yaw, camera_.pitch);
    default: QWidget::keyPressEvent(e);
    }
}

// --- the board as a scene -------------------------------------------------------

Board3DWindow::Paint Board3DWindow::paint(const QString& colour) {
    // Colours of real things: the same in every theme.
    if (colour == QLatin1String("blue")) return {0xff163f86, 0xff2a5fb4, 0xfff2f4f5};
    if (colour == QLatin1String("red")) return {0xff9c1c20, 0xffc23a38, 0xfff2f4f5};
    if (colour == QLatin1String("black")) return {0xff1b1d20, 0xff34383d, 0xfff2f4f5};
    if (colour == QLatin1String("white")) return {0xffe6e8e8, 0xfff8f8f4, 0xff202225};
    if (colour == QLatin1String("yellow")) return {0xffd1a21a, 0xffe4bd45, 0xfff8f8f4};
    return {0xff0f5a34, 0xff25834f, 0xfff2f4f5};
}

QImage Board3DWindow::face(const Board& b, Side side, const Paint& paint, bool shadows) {
    const Box& o = b.outline;
    const double w = std::max(1.0, toMm(o.width())), h = std::max(1.0, toMm(o.height()));
    const double k = std::clamp(std::sqrt(9e6 / (w * h)), 4.0, 48.0); // pixels per mm
    QImage image(std::max(1, int(std::lround(w * k))), std::max(1, int(std::lround(h * k))), QImage::Format_ARGB32_Premultiplied);
    const bool bare = b.rules.preset == Rules::Preset::HomeMade;
    const QColor laminate(0xc9, 0x9f, 0x66), copperColour(0xd0, 0x82, 0x4c), tin(0xcf, 0xd3, 0xd7), resin(0xa9, 0x9c, 0x5e);
    image.fill(bare ? laminate : QColor(paint.mask));

    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(image.width() / double(o.width()), image.height() / double(o.height()));
    p.translate(-o.x0, -o.y0);
    p.setPen(Qt::NoPen);
    const auto copper = b.copper();
    const QColor covered = bare ? copperColour : QColor(paint.copper);
    // On a board of one side, what is on the other side is wire and not copper.
    const bool metal = b.rules.hasCopper(side);
    auto draw = [&](const Shape& s, const QColor& c, Coord margin = 0) {
        p.setBrush(c);
        p.drawPolygon(polygon(s.polygon(margin)));
    };
    if (metal) {
        for (const auto& a : computeFill(b, copper)) {
            if (a.side != side) continue;
            for (const auto& island : a.islands) {
                QPainterPath path;
                path.addPolygon(polygon(island.outer));
                path.closeSubpath();
                for (const auto& hole : island.holes) {
                    path.addPolygon(polygon(hole));
                    path.closeSubpath();
                }
                p.fillPath(path, covered);
            }
        }
        for (const Copper& c : copper)
            if ((c.sides & maskOf(side)) && c.plated && c.kind != Copper::Kind::Pad) draw(c.shape, covered);
    }
    if (!bare)
        for (const SilkLine& l : silkLines(b, side)) {
            p.setPen(QPen(QColor(paint.ink), l.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(polygon(l.points));
        }
    p.setPen(Qt::NoPen);
    if (metal)
        for (const Copper& c : copper) {
            if (c.kind != Copper::Kind::Pad || !(c.sides & maskOf(side))) continue;
            if (!bare) draw(c.shape, resin, 50); // the opening is a little larger than the pad
            if (c.plated) draw(c.shape, bare ? copperColour : tin);
        }
    if (shadows)
        for (const BoardPart& part : b.parts) {
            const Footprint& f = footprintOf(part);
            if (part.side != side || part.footprint == "HOLE-3.2" || f.body.width() <= 0) continue;
            const Box body = part.toBoard(f.body);
            p.setBrush(QColor(0, 0, 0, 7));
            for (int i = 0; i < 24; ++i) {
                const Box s = body.grown(60 * i - 300);
                if (s.width() > 0 && s.height() > 0) p.drawRoundedRect(QRectF(at({s.x0, s.y0}), at({s.x1, s.y1})), 60 * i, 60 * i);
            }
        }
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    for (const Copper& c : copper)
        if (c.drill) draw(c.hole(), Qt::black);
    if (!b.corners.empty()) {
        QPainterPath outside; // the box less the board
        outside.addRect(QRectF(at({o.x0, o.y0}), at({o.x1, o.y1})).adjusted(-1000, -1000, 1000, 1000));
        outside.addPolygon(polygon(boardEdge(b)));
        outside.closeSubpath();
        p.fillPath(outside, Qt::black);
    }
    return image;
}

PartLook Board3DWindow::look(const EditorDocument& doc, const BoardPart& part) { return lookOf(doc, part); }

Scene3D Board3DWindow::partScene(const BoardPart& part, const std::string& footprint, const PartLook& look) {
    Board b;
    BoardPart p;
    p.id = 1;
    p.reference = part.reference;
    p.kind = part.kind;
    p.value = part.value;
    p.footprint = footprint;
    p.showReference = false;
    b.outline = footprintOf(p).courtyard.grown(mm(0.8));
    b.parts.push_back(p);
    Scene3D s = sceneOf(b, QStringLiteral("green"), true, [look](const BoardPart&) { return look; });
    // Centred on the part, which may be much taller than its piece of board.
    Vec3 low = s.middle, high = s.middle;
    for (const Triangle3& t : s.mesh)
        for (const Vec3& q : t.p) {
            low = {std::min(low.x, q.x), std::min(low.y, q.y), std::min(low.z, q.z)};
            high = {std::max(high.x, q.x), std::max(high.y, q.y), std::max(high.z, q.z)};
        }
    s.middle = (low + high) * 0.5f;
    s.radius = (high - low).length() / 2;
    return s;
}

Scene3D Board3DWindow::buildScene(const EditorDocument& doc, const QString& colour, bool parts) {
    return sceneOf(doc.board(), colour, parts, [&](const BoardPart& p) { return lookOf(doc, p); });
}

Scene3D Board3DWindow::sceneOf(const Board& b, const QString& colour, bool parts, std::function<PartLook(const BoardPart&)> look) {
    Scene3D s;
    ModelOptions options;
    options.parts = parts;
    options.look = std::move(look);
    s.mesh = boardModel(b, options);
    const QRectF area(toMm(b.outline.x0), toMm(b.outline.y0), toMm(b.outline.width()), toMm(b.outline.height()));
    const Paint colours = paint(colour);
    s.pictures.push_back(Picture3D::make(face(b, Side::Top, colours, parts), area, float(kBoardThickness), true));
    s.pictures.push_back(Picture3D::make(face(b, Side::Bottom, colours, parts), area, 0, false));

    s.middle = {float(area.center().x()), float(area.center().y()), float(kBoardThickness / 2)};
    s.radius = float(std::hypot(area.width(), area.height()) / 2);
    for (const Triangle3& t : s.mesh) // parts may be beside the board
        for (const Vec3& p : t.p) s.radius = std::max(s.radius, (p - s.middle).length());
    return s;
}

// --- the window -------------------------------------------------------------------

Board3DWindow::Board3DWindow(EditorDocument* doc, QWidget* parent) : QWidget(parent, Qt::Window), view_(new Board3DView), due_(new QTimer(this)) {
    setWindowTitle(tr("Placa em 3D"));
    auto* page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(0);

    auto* bar = new QToolBar;
    bar->setObjectName("boardBar");
    page->addWidget(bar);
    auto see = [&](const QString& text, const QString& tip, int key, double yaw, double pitch) {
        QAction* a = bar->addAction(text, this, [this, yaw, pitch] { view_->flyTo(yaw, pitch); });
        a->setShortcut(QKeySequence(key));
        a->setToolTip(QStringLiteral("%1 (%2)").arg(tip, a->shortcut().toString()));
    };
    see(tr("Inclinada"), tr("Ver a placa inteira, inclinada"), Qt::Key_1, -28, 42);
    see(tr("Por cima"), tr("Ver o lado das peças"), Qt::Key_2, 0, 90);
    see(tr("Por baixo"), tr("Ver o lado da solda, como se você virasse a placa"), Qt::Key_3, 180, -90);
    see(tr("De frente"), tr("Ver a altura das peças"), Qt::Key_4, 0, 0);
    bar->addSeparator();
    parts_ = bar->addAction(tr("Peças"));
    parts_->setToolTip(tr("Mostrar as peças, ou só a placa vazia como ela vem da fábrica (P)"));
    parts_->setShortcut(Qt::Key_P);
    parts_->setCheckable(true);
    parts_->setChecked(true);
    connect(parts_, &QAction::toggled, this, &Board3DWindow::refresh);
    colour_ = new QComboBox;
    colour_->setObjectName("boardColour");
    colour_->addItem(tr("Placa verde"), QStringLiteral("green"));
    colour_->addItem(tr("Placa azul"), QStringLiteral("blue"));
    colour_->addItem(tr("Placa vermelha"), QStringLiteral("red"));
    colour_->addItem(tr("Placa preta"), QStringLiteral("black"));
    colour_->addItem(tr("Placa branca"), QStringLiteral("white"));
    colour_->addItem(tr("Placa amarela"), QStringLiteral("yellow"));
    colour_->setCurrentIndex(std::max(0, colour_->findData(QSettings().value(QStringLiteral("board3d/colour")))));
    colour_->setFocusPolicy(Qt::ClickFocus);
    connect(colour_, &QComboBox::currentIndexChanged, this, [this] {
        QSettings().setValue(QStringLiteral("board3d/colour"), colour_->currentData());
        view_->setFocus();
        refresh();
    });
    bar->addWidget(colour_);
    bar->addSeparator();
    bar->addAction(tr("Salvar imagem…"), this, [this] { saveImage(); })->setToolTip(tr("Guardar o que está na tela como foto (.png)"));
    for (auto* b : bar->findChildren<QToolButton*>()) b->setFocusPolicy(Qt::NoFocus);

    page->addWidget(view_, 1);

    auto* foot = new QWidget;
    foot->setObjectName("boardStatus");
    auto* row = new QHBoxLayout(foot);
    row->setContentsMargins(10, 4, 10, 4);
    hint_ = new QLabel;
    hint_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    size_ = new QLabel;
    size_->setObjectName("boardLinks");
    row->addWidget(hint_, 1);
    row->addWidget(size_);
    page->addWidget(foot);

    auto tell = [this](int part) {
        const BoardPart* p = part && doc_ ? doc_->board().part(part) : nullptr;
        if (!p) return hint_->setText(tr("Arraste ou use o cubo para girar. Roda aproxima, botão do meio move, Shift + botão do meio gira."));
        QStringList words{QString::fromStdString(p->reference)};
        if (!p->value.empty()) words << QString::fromStdString(p->value);
        words << BoardWords::footprint(p->footprint);
        hint_->setText(words.join(QStringLiteral(" · ")));
    };
    connect(view_, &Board3DView::hovered, this, tell);
    connect(view_, &Board3DView::guide, this, [this, tell](const QString& text) {
        if (text.isEmpty()) tell(0);
        else hint_->setText(text);
    });
    connect(view_, &Board3DView::clicked, this, &Board3DWindow::partClicked);
    tell(0);

    due_->setSingleShot(true);
    due_->setInterval(150);
    connect(due_, &QTimer::timeout, this, [this] {
        if (isVisible()) refresh();
    });
    setDocument(doc);
    resizeToScreen(this, {1000, 680});
}

void Board3DWindow::setDocument(EditorDocument* doc) {
    if (doc == doc_) return;
    if (doc_) disconnect(doc_, nullptr, this, nullptr);
    doc_ = doc;
    connect(doc, &EditorDocument::boardChanged, this, &Board3DWindow::refreshSoon);
    connect(doc, &EditorDocument::changed, this, &Board3DWindow::refreshSoon); // values and colours
    refreshSoon();
}

void Board3DWindow::refreshSoon() {
    stale_ = true;
    due_->start();
}

void Board3DWindow::refresh() {
    if (!doc_) return;
    due_->stop();
    stale_ = false;
    const Board& b = doc_->board();
    const bool bare = b.rules.preset == Rules::Preset::HomeMade;
    colour_->setEnabled(!bare);
    colour_->setToolTip(bare ? tr("A placa feita em casa não leva verniz: fica o cobre à vista.") : tr("Cor do verniz, que você escolhe na fábrica"));
    view_->setScene(buildScene(*doc_, colour_->currentData().toString(), parts_->isChecked()));
    const ModelHeights h = modelHeights(view_->scene().mesh);
    QString text = QStringLiteral("%1 × %2").arg(BoardWords::millimetres(b.outline.width(), 1), BoardWords::millimetres(b.outline.height(), 1));
    if (parts_->isChecked() && h.above > 0) text += QStringLiteral(" · ") + tr("altura %1").arg(BoardWords::millimetres(1000 * (h.above + h.below + kBoardThickness), 1));
    size_->setText(text);
    size_->setToolTip(tr("A altura vai da ponta da solda até o alto da peça mais alta. É aproximada: confira no datasheet antes de comprar a caixa."));
}

void Board3DWindow::setPartsShown(bool on) { parts_->setChecked(on); }

bool Board3DWindow::saveImage(QString path) {
    if (path.isEmpty()) {
        const QString folder = doc_ && !doc_->filePath().isEmpty() ? QFileInfo(doc_->filePath()).absolutePath()
                                                                   : QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        path = QFileDialog::getSaveFileName(this, tr("Salvar imagem"), folder + QStringLiteral("/placa-3d.png"), tr("Imagem (*.png)"));
        if (path.isEmpty()) return false;
        if (!path.endsWith(QLatin1String(".png"), Qt::CaseInsensitive)) path += QStringLiteral(".png");
    }
    const QSize s = view_->size();
    QImageWriter writer(path, "png");
    if (writer.write(view_->picture(s * (2000.0 / std::max(1, s.width()))))) return true;
    QMessageBox::warning(this, tr("Salvar imagem"), tr("Não foi possível gravar em %1: %2.").arg(path, writer.errorString()));
    return false;
}

void Board3DWindow::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (stale_) refresh();
    view_->setFocus();
}

void Board3DWindow::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) close();
    else QWidget::keyPressEvent(e);
}

} // namespace simc::ui

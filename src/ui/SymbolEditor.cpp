// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "SymbolEditor.h"

#include "ScreenFit.h"
#include "SymbolPainter.h"
#include "Theme.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace simc::ui {

using Kind = SymbolStroke::Kind;

namespace {

constexpr double kStep = 0.5; // grid of the drawing; pins use whole squares
constexpr double kReach = 7;  // pixels around a line that still count as on it

QPointF qp(const SymbolStroke::Point& p) { return {p.x, p.y}; }

GridPoint inner(const BoxPinDef& p, GridPoint at) {
    const int n = kOwnPinLength;
    return p.side == 'R'   ? GridPoint{at.x - n, at.y}
           : p.side == 'T' ? GridPoint{at.x, at.y + n}
           : p.side == 'B' ? GridPoint{at.x, at.y - n}
                           : GridPoint{at.x + n, at.y};
}

double toSegment(QPointF p, QPointF a, QPointF b) {
    const QPointF d = b - a;
    const double l = QPointF::dotProduct(d, d);
    const double t = l > 0 ? std::clamp(QPointF::dotProduct(p - a, d) / l, 0.0, 1.0) : 0;
    return QLineF(p, a + t * d).length();
}

} // namespace

// --- sheet -----------------------------------------------------------------------------

SymbolCanvas::SymbolCanvas(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(360, 300);
}

void SymbolCanvas::setDefinition(BoxDefinition d) {
    def_ = std::move(d);
    past_.clear();
    future_.clear();
    merge_.clear();
    drawn_.reset();
    placed_ = false;
    fit();
    select(-1, -1);
    emit changed();
}

void SymbolCanvas::setTool(Tool t) {
    cancel();
    tool_ = t;
    if (t != Tool::Select) select(-1, -1);
    setCursor(t == Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
    emit toolChanged();
    update();
}

void SymbolCanvas::fit() {
    const SymbolShape s = boxShape(def_);
    double x0 = s.bodyMin.x, y0 = s.bodyMin.y, x1 = s.bodyMax.x, y1 = s.bodyMax.y;
    for (GridPoint p : s.pins) {
        x0 = std::min<double>(x0, p.x), x1 = std::max<double>(x1, p.x);
        y0 = std::min<double>(y0, p.y), y1 = std::max<double>(y1, p.y);
    }
    unit_ = std::clamp(std::min(width() / (x1 - x0 + 6), height() / (y1 - y0 + 6)), 5.0, 26.0);
    origin_ = QPointF(width() / 2.0, height() / 2.0) - QPointF((x0 + x1) / 2, (y0 + y1) / 2) * unit_;
    update();
}

void SymbolCanvas::resizeEvent(QResizeEvent*) {
    if (!placed_) fit();
}

SymbolCanvas::Point SymbolCanvas::snapped(QPointF screen) const {
    const QPointF g = (screen - origin_) / unit_;
    return {std::clamp(std::round(g.x() / kStep) * kStep, -200.0, 200.0), std::clamp(std::round(g.y() / kStep) * kStep, -200.0, 200.0)};
}

GridPoint SymbolCanvas::pinPoint(QPointF screen) const {
    const QPointF g = (screen - origin_) / unit_;
    return {std::clamp(int(std::lround(g.x())), -200, 200), std::clamp(int(std::lround(g.y())), -200, 200)};
}

void SymbolCanvas::select(int stroke, int pin) {
    stroke_ = stroke;
    pin_ = pin;
    merge_.clear();
    emit selectionChanged();
    update();
}

void SymbolCanvas::selectPin(int i) {
    select(-1, i < int(def_.pins.size()) ? i : -1);
}

void SymbolCanvas::change(const std::function<void(BoxDefinition&)>& fn, const QString& merge) {
    if (merge.isEmpty() || merge != merge_) {
        past_.push_back(def_);
        if (past_.size() > 200) past_.erase(past_.begin());
    }
    merge_ = merge;
    future_.clear();
    fn(def_);
    update();
    emit changed();
}

void SymbolCanvas::restore(BoxDefinition d) {
    def_ = std::move(d);
    select(-1, -1);
    emit changed();
}

void SymbolCanvas::undo() {
    if (drawn_) return cancel();
    if (past_.empty()) return;
    future_.push_back(def_);
    BoxDefinition d = std::move(past_.back());
    past_.pop_back();
    restore(std::move(d));
}

void SymbolCanvas::redo() {
    if (future_.empty()) return;
    past_.push_back(def_);
    BoxDefinition d = std::move(future_.back());
    future_.pop_back();
    restore(std::move(d));
}

void SymbolCanvas::removeSelected() {
    const int s = stroke_, n = pin_;
    if (s < 0 && n < 0) return;
    select(-1, -1);
    change([&](BoxDefinition& d) {
        if (s >= 0) d.drawing.erase(d.drawing.begin() + s);
        if (n >= 0) d.pins.erase(d.pins.begin() + n);
    });
}

void SymbolCanvas::cancel() {
    if (dragging_ && moved_) def_ = before_;
    dragging_ = moved_ = false;
    drawn_.reset();
    update();
}

// A new pin points away from the drawing.
char SymbolCanvas::sideFor(GridPoint at) const {
    BoxDefinition d = def_;
    d.pins.clear();
    const SymbolShape s = boxShape(d);
    const double left = s.bodyMin.x - at.x, right = at.x - s.bodyMax.x, top = s.bodyMin.y - at.y, bottom = at.y - s.bodyMax.y;
    const double most = std::max({left, right, top, bottom});
    return most == left ? 'L' : most == right ? 'R' : most == top ? 'T' : 'B';
}

bool SymbolCanvas::hits(const SymbolStroke& s, QPointF at) const {
    std::vector<QPointF> q;
    for (const auto& p : s.points) q.push_back(toScreen(qp(p)));
    if (q.empty()) return false;
    if (s.kind == Kind::Text) {
        Point a, b;
        strokeBounds(s, a, b);
        return QRectF(toScreen(qp(a)), toScreen(qp(b))).adjusted(-4, -4, 4, 4).contains(at);
    }
    if (s.kind == Kind::Line || s.kind == Kind::Arc) {
        for (size_t i = 1; i < q.size(); ++i)
            if (toSegment(at, q[i - 1], q[i]) < (s.kind == Kind::Arc ? 2 * kReach : kReach)) return true;
        return s.filled && s.kind == Kind::Line && QPolygonF(QList<QPointF>(q.begin(), q.end())).containsPoint(at, Qt::OddEvenFill);
    }
    if (q.size() < 2) return false;
    QPainterPath path;
    const QRectF r = QRectF(q[0], q[1]).normalized();
    if (s.kind == Kind::Rect) path.addRect(r);
    else path.addEllipse(r);
    if (s.filled && path.contains(at)) return true;
    QPainterPathStroker wide;
    wide.setWidth(2 * kReach);
    return wide.createStroke(path).contains(at);
}

void SymbolCanvas::mousePressEvent(QMouseEvent* e) {
    setFocus();
    if (e->button() == Qt::MiddleButton) {
        panning_ = true;
        panFrom_ = e->position();
        return;
    }
    if (e->button() == Qt::RightButton) {
        if (drawn_ && tool_ == Tool::Line) finishLine();
        else setTool(Tool::Select);
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    pressed_ = e->position();
    const Point at = snapped(pressed_);
    switch (tool_) {
    case Tool::Select: {
        before_ = def_;
        moved_ = false;
        handle_ = -1;
        // The points of the selected piece come first.
        if (stroke_ >= 0 && def_.drawing[stroke_].kind != Kind::Text) {
            const auto& q = def_.drawing[stroke_].points;
            for (int i = 0; i < int(q.size()); ++i)
                if (QLineF(toScreen(qp(q[i])), pressed_).length() < 8) handle_ = i;
            if (handle_ >= 0) {
                dragging_ = true;
                return;
            }
        }
        const SymbolShape s = boxShape(def_);
        for (int i = int(s.pins.size()) - 1; i >= 0; --i) {
            const GridPoint a = s.pins[i], b = inner(def_.pins[i], a);
            if (toSegment(pressed_, toScreen(QPointF(a.x, a.y)), toScreen(QPointF(b.x, b.y))) < kReach) {
                dragging_ = true;
                return select(-1, i);
            }
        }
        for (int i = int(def_.drawing.size()) - 1; i >= 0; --i)
            if (hits(def_.drawing[i], pressed_)) {
                dragging_ = true;
                return select(i, -1);
            }
        return select(-1, -1);
    }
    case Tool::Line:
        if (!drawn_) drawn_ = SymbolStroke{Kind::Line, {at, at}};
        else if (drawn_->points.size() > 2 && at == drawn_->points.front()) return finishLine(); // closed
        else drawn_->points.push_back(at);
        break;
    case Tool::Rect: drawn_ = SymbolStroke{Kind::Rect, {at, at}}; break;
    case Tool::Ellipse: drawn_ = SymbolStroke{Kind::Ellipse, {at, at}}; break;
    case Tool::Arc: drawn_ = SymbolStroke{Kind::Arc, {at, at, at}}; break;
    case Tool::Text:
        change([&](BoxDefinition& d) { d.drawing.push_back({Kind::Text, {at}, false, tr("Texto").toStdString(), 1.0}); });
        setTool(Tool::Select);
        select(int(def_.drawing.size()) - 1, -1);
        emit textAdded();
        break;
    case Tool::Pin: {
        const GridPoint p = pinPoint(pressed_);
        const char side = sideFor(p);
        change([&](BoxDefinition& d) {
            BoxPinDef pin;
            pin.name = tr("P%1").arg(d.pins.size() + 1).toStdString();
            pin.side = side;
            pin.at = p;
            d.pins.push_back(std::move(pin));
        });
        pin_ = int(def_.pins.size()) - 1;
        emit selectionChanged();
        break;
    }
    }
    update();
}

void SymbolCanvas::mouseMoveEvent(QMouseEvent* e) {
    if (panning_) {
        origin_ += e->position() - panFrom_;
        panFrom_ = e->position();
        placed_ = true;
        update();
        return;
    }
    const Point at = snapped(e->position());
    if (drawn_) {
        auto& q = drawn_->points;
        Point to = at;
        if ((e->modifiers() & Qt::ShiftModifier) && (drawn_->kind == Kind::Rect || drawn_->kind == Kind::Ellipse)) {
            // A square or a circle.
            const double side = std::max(std::abs(at.x - q[0].x), std::abs(at.y - q[0].y));
            to = {q[0].x + std::copysign(side, at.x - q[0].x), q[0].y + std::copysign(side, at.y - q[0].y)};
        }
        q.back() = to;
        if (drawn_->kind == Kind::Arc) {
            // It starts as a quarter of a turn; the middle point changes it.
            const double dx = to.x - q[0].x, dy = to.y - q[0].y;
            q[1] = {std::round(((q[0].x + to.x) / 2 + dy * 0.21) / kStep) * kStep, std::round(((q[0].y + to.y) / 2 - dx * 0.21) / kStep) * kStep};
        }
        update();
        return;
    }
    if (!dragging_ || !(e->buttons() & Qt::LeftButton)) return;
    if (!moved_ && (e->position() - pressed_).manhattanLength() < 4) return;
    moved_ = true;
    const Point from = snapped(pressed_);
    const double dx = at.x - from.x, dy = at.y - from.y;
    if (pin_ >= 0) {
        const GridPoint start = boxShape(before_).pins[pin_], a = pinPoint(pressed_), b = pinPoint(e->position());
        def_.pins[pin_].at = GridPoint{start.x + b.x - a.x, start.y + b.y - a.y};
    } else if (stroke_ >= 0) {
        auto& q = def_.drawing[stroke_].points;
        const auto& old = before_.drawing[stroke_].points;
        if (handle_ >= 0) q[handle_] = at;
        else
            for (size_t i = 0; i < q.size(); ++i) q[i] = {old[i].x + dx, old[i].y + dy};
    }
    update();
}

void SymbolCanvas::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() == Qt::MiddleButton) panning_ = false;
    if (e->button() != Qt::LeftButton) return;
    if (drawn_ && drawn_->kind != Kind::Line) {
        const SymbolStroke s = *drawn_;
        drawn_.reset();
        const auto &a = s.points.front(), &b = s.points.back();
        const bool flat = s.kind == Kind::Arc ? a == b : a.x == b.x || a.y == b.y;
        if (flat) emit hint(tr("Aperte num canto, arraste até o outro e solte."));
        else {
            change([&](BoxDefinition& d) { d.drawing.push_back(s); });
            setTool(Tool::Select);
            select(int(def_.drawing.size()) - 1, -1);
        }
    }
    if (dragging_ && moved_) {
        // One step for the whole movement.
        BoxDefinition after = def_;
        def_ = before_;
        change([&](BoxDefinition& d) { d = std::move(after); });
    }
    dragging_ = moved_ = false;
    update();
}

void SymbolCanvas::finishLine() {
    if (!drawn_) return;
    SymbolStroke s = *drawn_;
    drawn_.reset();
    s.points.erase(std::unique(s.points.begin(), s.points.end()), s.points.end());
    if (s.points.size() >= 2) {
        change([&](BoxDefinition& d) { d.drawing.push_back(s); });
        setTool(Tool::Select);
        select(int(def_.drawing.size()) - 1, -1);
    }
    update();
}

void SymbolCanvas::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && drawn_) finishLine();
    else mousePressEvent(e); // two quick clicks
}

void SymbolCanvas::wheelEvent(QWheelEvent* e) {
    const double old = unit_;
    unit_ = std::clamp(unit_ * std::pow(1.0015, e->angleDelta().y()), 5.0, 60.0);
    origin_ = e->position() - (e->position() - origin_) * (unit_ / old);
    placed_ = true;
    update();
}

void SymbolCanvas::keyPressEvent(QKeyEvent* e) {
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && drawn_) return finishLine();
    if (e->key() == Qt::Key_Escape && (drawn_ || dragging_ || tool_ != Tool::Select)) return drawn_ || dragging_ ? cancel() : setTool(Tool::Select);
    if (e->key() == Qt::Key_Escape && (stroke_ >= 0 || pin_ >= 0)) return select(-1, -1);
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) return removeSelected();
    const int dx = e->key() == Qt::Key_Left ? -1 : e->key() == Qt::Key_Right ? 1 : 0, dy = e->key() == Qt::Key_Up ? -1 : e->key() == Qt::Key_Down ? 1 : 0;
    if ((dx || dy) && (stroke_ >= 0 || pin_ >= 0)) {
        const GridPoint was = pin_ >= 0 ? boxShape(def_).pins[pin_] : GridPoint{};
        return change([&](BoxDefinition& d) {
            if (pin_ >= 0) d.pins[pin_].at = GridPoint{was.x + dx, was.y + dy};
            else
                for (auto& p : d.drawing[stroke_].points) p = {p.x + dx * kStep, p.y + dy * kStep};
        }, QStringLiteral("keys"));
    }
    QWidget::keyPressEvent(e);
}

void SymbolCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), themed(0x0b0f17));
    // The grid of the wires, and the centre.
    QVector<QPointF> dots;
    const double step = unit_ >= 9 ? unit_ : 2 * unit_;
    for (double x = std::fmod(origin_.x(), step); x < width(); x += step)
        for (double y = std::fmod(origin_.y(), step); y < height(); y += step) dots << QPointF(x, y);
    p.setPen(QPen(themed(0x2c3b46), 1.6, Qt::SolidLine, Qt::RoundCap));
    p.drawPoints(dots.data(), int(dots.size()));
    p.setPen(QPen(themed(0x262d3a), 1));
    p.drawLine(QPointF(origin_.x(), 0), QPointF(origin_.x(), height()));
    p.drawLine(QPointF(0, origin_.y()), QPointF(width(), origin_.y()));

    const BoxPart part("U1", def_);
    p.save();
    p.translate(origin_);
    p.setPen(QPen(themed(0x7fa8f5), std::max(1.4, unit_ / 9), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    SymbolPainter::draw(p, part.kindId(), unit_, &part, false);
    if (drawn_) {
        p.setPen(QPen(themed(0x2fd27a), std::max(1.4, unit_ / 9), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        SymbolPainter::strokes(p, {*drawn_}, unit_);
    }
    const SymbolShape s = boxShape(def_);
    // Where the wires go.
    p.setBrush(themed(0x0b0f17));
    for (int i = 0; i < int(s.pins.size()); ++i) {
        p.setPen(QPen(i == pin_ ? themed(0xffffff) : themed(0x6fdc9a), 1.5));
        p.drawEllipse(QPointF(s.pins[i].x, s.pins[i].y) * unit_, 4, 4);
    }
    if (pin_ >= 0 && pin_ < int(s.pins.size())) {
        const GridPoint a = s.pins[pin_], b = inner(def_.pins[pin_], a);
        p.setPen(QPen(themed(0xffffff), 2.4));
        p.drawLine(QPointF(a.x, a.y) * unit_, QPointF(b.x, b.y) * unit_);
    }
    if (stroke_ >= 0) {
        const SymbolStroke& k = def_.drawing[stroke_];
        p.setPen(QPen(themed(0xffffff), std::max(1.8, unit_ / 8)));
        SymbolPainter::strokes(p, {k}, unit_);
        p.setPen(QPen(themed(0x6aa3ff), 1.5));
        p.setBrush(themed(0x0b0f17));
        if (k.kind != Kind::Text)
            for (const auto& q : k.points) p.drawRect(QRectF(qp(q) * unit_ - QPointF(4, 4), QSizeF(8, 8)));
    }
    p.restore();
}

// --- dialog ----------------------------------------------------------------------------

SymbolEditor::SymbolEditor(BoxDefinition d, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Desenhar o símbolo"));
    auto* page = new QVBoxLayout(this);
    auto* bar = new QHBoxLayout;
    tools_ = new QButtonGroup(this);
    using T = SymbolCanvas::Tool;
    struct Def { T tool; QString text, help; };
    const Def defs[] = {
        {T::Select, tr("Mover"), tr("Clique numa parte para escolher e arraste para mover. Os quadradinhos mudam o tamanho.")},
        {T::Line, tr("Linha"), tr("Clique em cada canto. Dois cliques, Enter ou o botão direito terminam.")},
        {T::Rect, tr("Retângulo"), tr("Arraste de um canto ao outro. Com Shift, sai um quadrado.")},
        {T::Ellipse, tr("Círculo"), tr("Arraste de um canto ao outro. Com Shift, sai um círculo certinho.")},
        {T::Arc, tr("Arco"), tr("Arraste do começo ao fim. Depois puxe o ponto do meio para curvar mais ou menos.")},
        {T::Text, tr("Texto"), tr("Clique onde o texto fica e escreva ao lado.")},
        {T::Pin, tr("Pino"), tr("Clique onde o fio vai encostar. O pino novo também aparece na tabela.")},
    };
    for (const auto& def : defs) {
        auto* b = new QPushButton(def.text);
        b->setCheckable(true);
        b->setAutoDefault(false);
        b->setToolTip(def.help);
        tools_->addButton(b, int(def.tool));
        bar->addWidget(b);
    }
    bar->addStretch();
    auto action = [&](const QString& text, const QKeySequence& key, auto fn) {
        auto* b = new QPushButton(text);
        b->setAutoDefault(false);
        b->setToolTip(key.toString(QKeySequence::NativeText));
        connect(b, &QPushButton::clicked, this, fn);
        connect(new QShortcut(key, this), &QShortcut::activated, this, fn);
        bar->addWidget(b);
        return b;
    };
    undo_ = action(tr("Desfazer"), QKeySequence(Qt::CTRL | Qt::Key_Z), [this] { canvas_->undo(); });
    redo_ = action(tr("Refazer"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), [this] { canvas_->redo(); });
    page->addLayout(bar);

    auto* columns = new QHBoxLayout;
    page->addLayout(columns, 1);
    canvas_ = new SymbolCanvas;
    columns->addWidget(canvas_, 1);
    auto* side = new QVBoxLayout;
    columns->addLayout(side);
    auto* models = new QComboBox;
    models->setObjectName("symbolModels");
    models->addItems({tr("Começar de um modelo…"), tr("Caixa com o nome"), tr("Triângulo (amplificador)"), tr("Círculo (motor, sensor)"),
                      tr("Bobina e contato (relé)"), tr("Folha em branco")});
    models->setToolTip(tr("Troca o desenho e mantém os pinos. Dá para desfazer."));
    connect(models, &QComboBox::activated, this, [this, models](int i) {
        startFrom(i);
        models->setCurrentIndex(0);
    });
    side->addWidget(models);
    what_ = new QLabel;
    what_->setObjectName("panelTitle");
    side->addWidget(what_);
    auto* form = new QFormLayout;
    side->addLayout(form);
    name_ = new QLineEdit;
    name_->setObjectName("symbolName");
    form->addRow(nameLabel_ = new QLabel(tr("Texto")), name_);
    size_ = new QDoubleSpinBox;
    size_->setRange(0.4, 10);
    size_->setSingleStep(0.1);
    size_->setDecimals(1);
    form->addRow(sizeLabel_ = new QLabel(tr("Tamanho")), size_);
    number_ = new QSpinBox;
    number_->setObjectName("symbolNumber");
    number_->setRange(0, 999);
    number_->setSpecialValueText(QStringLiteral("—"));
    number_->setToolTip(tr("Número da perna na peça de verdade. É também o número do pad na placa."));
    form->addRow(numberLabel_ = new QLabel(tr("Número")), number_);
    side_ = new QComboBox;
    side_->setObjectName("symbolSide");
    side_->addItem(tr("para a esquerda"), QChar('L'));
    side_->addItem(tr("para a direita"), QChar('R'));
    side_->addItem(tr("para cima"), QChar('T'));
    side_->addItem(tr("para baixo"), QChar('B'));
    form->addRow(sideLabel_ = new QLabel(tr("Aponta")), side_);
    filled_ = new QCheckBox(tr("Preenchido"));
    side->addWidget(filled_);
    remove_ = new QPushButton(tr("Apagar (Del)"));
    remove_->setAutoDefault(false);
    side->addWidget(remove_);
    side->addStretch();
    names_ = new QCheckBox(tr("Mostrar os nomes dos pinos"));
    numbers_ = new QCheckBox(tr("Mostrar os números dos pinos"));
    side->addWidget(names_);
    side->addWidget(numbers_);

    hint_ = new QLabel;
    hint_->setObjectName("help");
    hint_->setWordWrap(true);
    auto* bottom = new QHBoxLayout;
    bottom->addWidget(hint_, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* use = buttons->addButton(tr("Usar este símbolo"), QDialogButtonBox::AcceptRole);
    use->setObjectName("primaryButton");
    use->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
    buttons->button(QDialogButtonBox::Cancel)->setAutoDefault(false);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    bottom->addWidget(buttons);
    page->addLayout(bottom);

    connect(tools_, &QButtonGroup::idClicked, this, [this](int id) {
        canvas_->setTool(T(id));
        canvas_->setFocus();
    });
    connect(canvas_, &SymbolCanvas::toolChanged, this, [this] {
        auto* b = tools_->button(int(canvas_->tool()));
        b->setChecked(true);
        hint_->setText(b->toolTip());
    });
    connect(canvas_, &SymbolCanvas::textAdded, this, [this] {
        name_->setFocus();
        name_->selectAll();
    });
    connect(canvas_, &SymbolCanvas::hint, hint_, &QLabel::setText);
    connect(canvas_, &SymbolCanvas::changed, this, &SymbolEditor::refresh);
    connect(canvas_, &SymbolCanvas::selectionChanged, this, &SymbolEditor::refresh);
    connect(name_, &QLineEdit::textEdited, this, [this](const QString& t) {
        const int s = canvas_->stroke(), n = canvas_->pin();
        if (filling_ || (s < 0 && n < 0)) return;
        canvas_->change([&](BoxDefinition& b) { (s >= 0 ? b.drawing[s].text : b.pins[n].name) = t.toStdString(); }, QStringLiteral("name"));
    });
    connect(size_, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (const int s = canvas_->stroke(); !filling_ && s >= 0) canvas_->change([&](BoxDefinition& b) { b.drawing[s].size = v; }, QStringLiteral("size"));
    });
    connect(number_, &QSpinBox::valueChanged, this, [this](int v) {
        if (const int n = canvas_->pin(); !filling_ && n >= 0) canvas_->change([&](BoxDefinition& b) { b.pins[n].number = v; }, QStringLiteral("number"));
    });
    connect(side_, &QComboBox::activated, this, [this] {
        const int n = canvas_->pin();
        if (n < 0) return;
        // It turns around the body end, so it stays on the drawing.
        const char to = side_->currentData().toChar().toLatin1();
        const GridPoint end = inner(canvas_->definition().pins[n], boxShape(canvas_->definition()).pins[n]);
        canvas_->change([&](BoxDefinition& b) {
            b.pins[n].side = to;
            const GridPoint back = inner(b.pins[n], {0, 0});
            b.pins[n].at = GridPoint{end.x - back.x, end.y - back.y};
        });
    });
    connect(filled_, &QCheckBox::toggled, this, [this](bool on) {
        if (const int s = canvas_->stroke(); !filling_ && s >= 0) canvas_->change([&](BoxDefinition& b) { b.drawing[s].filled = on; });
    });
    connect(remove_, &QPushButton::clicked, canvas_, &SymbolCanvas::removeSelected);
    connect(names_, &QCheckBox::toggled, this, [this](bool on) {
        if (!filling_) canvas_->change([&](BoxDefinition& b) { b.showPinNames = on; });
    });
    connect(numbers_, &QCheckBox::toggled, this, [this](bool on) {
        if (!filling_) canvas_->change([&](BoxDefinition& b) { b.showPinNumbers = on; });
    });

    resizeToScreen(this, {980, 640});
    drawOwnSymbol(d);
    canvas_->setDefinition(std::move(d));
    canvas_->setTool(T::Select);
}

void SymbolEditor::refresh() {
    const BoxDefinition& d = canvas_->definition();
    const int s = canvas_->stroke(), n = canvas_->pin();
    const SymbolStroke* k = s >= 0 ? &d.drawing[s] : nullptr;
    const BoxPinDef* pin = n >= 0 ? &d.pins[n] : nullptr;
    filling_ = true;
    const bool text = k && k->kind == Kind::Text;
    what_->setText(pin ? tr("Pino") : !k ? tr("Nada escolhido") : text ? tr("Texto") : k->kind == Kind::Line ? tr("Linha") : k->kind == Kind::Rect ? tr("Retângulo") : k->kind == Kind::Arc ? tr("Arco") : tr("Círculo"));
    nameLabel_->setText(pin ? tr("Nome") : tr("Texto"));
    for (QWidget* w : {static_cast<QWidget*>(nameLabel_), static_cast<QWidget*>(name_)}) w->setVisible(pin || text);
    for (QWidget* w : {static_cast<QWidget*>(sizeLabel_), static_cast<QWidget*>(size_)}) w->setVisible(text);
    for (QWidget* w : {static_cast<QWidget*>(numberLabel_), static_cast<QWidget*>(number_), static_cast<QWidget*>(sideLabel_), static_cast<QWidget*>(side_)}) w->setVisible(pin);
    filled_->setVisible(k && !text && k->kind != Kind::Arc);
    remove_->setVisible(k || pin);
    const QString name = QString::fromStdString(pin ? pin->name : k ? k->text : std::string());
    if (name_->text() != name) name_->setText(name);
    if (k) size_->setValue(k->size), filled_->setChecked(k->filled);
    if (pin) {
        number_->setValue(pin->number);
        side_->setCurrentIndex(std::max(0, side_->findData(QChar(pin->side))));
    }
    names_->setChecked(d.showPinNames);
    numbers_->setChecked(d.showPinNumbers);
    undo_->setEnabled(canvas_->canUndo());
    redo_->setEnabled(canvas_->canRedo());
    filling_ = false;
}

// Simple drawings of ours to begin with. The pins find a place again.
void SymbolEditor::startFrom(int model) {
    if (model <= 0) return;
    const std::string title = canvas_->definition().title;
    canvas_->selectPin(-1); // nothing selected
    canvas_->change([&](BoxDefinition& d) {
        for (auto& p : d.pins) p.at.reset();
        d.drawing.clear();
        if (model == 1) {
            d.ownSymbol = false;
            drawOwnSymbol(d);
            return;
        }
        int perSide = 1;
        for (char side : {'L', 'R'}) perSide = std::max(perSide, int(std::count_if(d.pins.begin(), d.pins.end(), [&](const BoxPinDef& p) { return p.side == side; })));
        const double h = std::max(3, perSide);
        if (model == 2) d.drawing = {{Kind::Line, {{-h, -h}, {h, 0}, {-h, h}, {-h, -h}}}};
        if (model == 3) d.drawing = {{Kind::Ellipse, {{-h, -h}, {h, h}}}, {Kind::Text, {{0, 0}}, false, title.empty() ? "M" : title.substr(0, 3), 1.4}};
        if (model == 4) {
            // The first two pins are the coil, the next two the contact.
            const struct { GridPoint at; char side; } places[] = {{{-3, -5}, 'T'}, {{-3, 5}, 'B'}, {{3, -5}, 'T'}, {{3, 5}, 'B'}};
            for (size_t i = 0; i < 4 && i < d.pins.size(); ++i) d.pins[i].at = places[i].at, d.pins[i].side = places[i].side;
            d.showPinNames = false;
            d.drawing = {{Kind::Rect, {{-5, -2}, {-1, 2}}},         {Kind::Line, {{-5, 1}, {-1, -1}}},
                         {Kind::Line, {{-3, -3}, {-3, -2}}},        {Kind::Line, {{-3, 2}, {-3, 3}}},
                         {Kind::Line, {{-1, 0}, {0, 0}}},           {Kind::Line, {{0.5, 0}, {1.5, 0}}},
                         {Kind::Line, {{3, 3}, {3, 1.5}, {1.5, -1.5}}}, {Kind::Line, {{3, -3}, {3, -1.5}}},
                         {Kind::Ellipse, {{2.8, -1.7}, {3.2, -1.3}}, true}};
        }
    });
    canvas_->fit();
}

} // namespace simc::ui

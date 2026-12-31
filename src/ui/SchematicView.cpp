// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "SchematicView.h"
#include "SchematicFile.h"
#include "Theme.h"

#include "simc/core/BoxPart.h"
#include "simc/core/Modules.h"

#include "EditorDocument.h"
#include "NotePainter.h"
#include "SheetPainter.h"
#include "SymbolPainter.h"
#include "UiText.h"

#include "simc/core/ComponentFactory.h"

#include <QApplication>
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QUuid>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QHelpEvent>
#include <QToolTip>
#include <QTransform>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace simc::ui {

namespace {
// The user drags its values in the drawing.
bool hasSliders(const std::string& kind) { return !symbolSliders(kind).empty(); }

QColor kBackground() { return themed(0x10151f); }
QColor kDots() { return themed(0x2a3344); }
QColor kWire() { return themed(0x5b8def); }
QColor kSymbol() { return themed(0x7aa2f7); }
QColor kSelected() { return themed(0xf5c542); }
QColor kText() { return themed(0xe6eaf2); }
QColor kWarning() { return themed(0xf5a623); }
QColor kOk() { return themed(0x2fd27a); }

double distToSegment(QPointF p, QPointF a, QPointF b) {
    const QPointF ab = b - a;
    const double len2 = QPointF::dotProduct(ab, ab);
    double t = len2 > 0 ? QPointF::dotProduct(p - a, ab) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    const QPointF d = p - (a + t * ab);
    return std::hypot(d.x(), d.y());
}

QPointF qp(GridPoint g) { return QPointF(g.x, g.y); }

// World-space bounding box of a part's body, in grid units.
QRectF partBox(const Part& part) {
    if (part.component->kindId() == "vgen") {
        // Its label stays upright, so the box is not the turned one.
        const QPointF pin = qp(part.placement.pos);
        const QPointF up = qp(part.placement.toWorld({0, -1})) - pin;
        return SymbolPainter::supplyLabel(part.component.get(), up).translated(pin).united(QRectF(pin, QSizeF(0.01, 0.01)));
    }
    const SymbolShape s = symbolShape(*part.component);
    const GridPoint a = part.placement.toWorld(s.bodyMin);
    const GridPoint b = part.placement.toWorld(s.bodyMax);
    return QRectF(qp(a), qp(b)).normalized();
}
} // namespace

SchematicView::SchematicView(EditorDocument* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(400, 300);
    cache_ = drawing().connectivity();
    outside_ = outOfSheet(drawing());

    struct Def { Command c; QString text; QKeySequence key; };
    const Def defs[] = {
        {Command::Select, tr("Selecionar"), {}},
        {Command::Wire, tr("Fio (W)"), Qt::Key_W},
        {Command::Move, tr("Mover (M)"), Qt::Key_M},
        {Command::Rotate, tr("Girar (R)"), Qt::Key_R},
        {Command::Mirror, tr("Espelhar (X)"), Qt::Key_X},
        {Command::Delete, tr("Apagar (Del)"), QKeySequence::Delete},
        {Command::Undo, tr("Desfazer"), QKeySequence(Qt::CTRL | Qt::Key_Z)},
        {Command::Redo, tr("Refazer"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z)},
        {Command::Copy, tr("Copiar"), QKeySequence::Copy},
        {Command::Paste, tr("Colar"), QKeySequence::Paste},
        {Command::SelectAll, tr("Selecionar tudo"), QKeySequence(Qt::CTRL | Qt::Key_A)},
        {Command::Fit, tr("Ajustar à tela (F)"), Qt::Key_F},
        {Command::VoltageProbe, tr("Ponta de tensão (P)"), Qt::Key_P},
        {Command::CurrentProbe, tr("Ponta de corrente (I)"), Qt::Key_I},
        {Command::Label, tr("Rótulo (L)"), Qt::Key_L},
        {Command::Box, tr("Retângulo (Q)"), Qt::Key_Q},
        {Command::Text, tr("Texto (T)"), Qt::Key_T},
        {Command::AddComponent, tr("Adicionar componente (A)"), Qt::Key_A},
        {Command::GridSnap, tr("Ímã da grade"), {}},
        {Command::DmmPlus, tr("Ponta + do multímetro (vermelha)"), {}},
        {Command::DmmMinus, tr("Ponta − do multímetro (preta)"), {}},
    };
    for (const auto& d : defs) {
        auto* a = new QAction(d.text, this);
        if (!d.key.isEmpty()) {
            a->setShortcut(d.key);
            a->setShortcutContext(Qt::WindowShortcut);
        }
        addAction(a);
        actions_[d.c] = a;
    }
    actions_[Command::Redo]->setShortcuts({QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z),
                                           QKeySequence(Qt::CTRL | Qt::Key_Y)});
    for (Command c : {Command::Select, Command::Wire, Command::Move, Command::Label,
                      Command::VoltageProbe, Command::CurrentProbe, Command::GridSnap, Command::DmmPlus,
                      Command::DmmMinus, Command::Box, Command::Text})
        actions_[c]->setCheckable(true);
    actions_[Command::Select]->setChecked(true);
    actions_[Command::GridSnap]->setChecked(true);

    connect(actions_[Command::Select], &QAction::triggered, this, [this] { setTool(Tool::Select); });
    connect(actions_[Command::Wire], &QAction::triggered, this, [this] { setTool(Tool::Wire); });
    connect(actions_[Command::Move], &QAction::triggered, this, [this] { setTool(Tool::Move); });
    connect(actions_[Command::Label], &QAction::triggered, this, [this] { setTool(Tool::Label); });
    connect(actions_[Command::Box], &QAction::triggered, this, [this] { setTool(Tool::Box); });
    connect(actions_[Command::Text], &QAction::triggered, this, [this] { setTool(Tool::Text); });
    connect(actions_[Command::VoltageProbe], &QAction::triggered, this, [this] { setTool(Tool::VoltageProbe); });
    connect(actions_[Command::CurrentProbe], &QAction::triggered, this, [this] { setTool(Tool::CurrentProbe); });
    connect(actions_[Command::DmmPlus], &QAction::triggered, this, [this] { setTool(Tool::DmmPlus); });
    connect(actions_[Command::DmmMinus], &QAction::triggered, this, [this] { setTool(Tool::DmmMinus); });
    connect(actions_[Command::Rotate], &QAction::triggered, this, &SchematicView::rotateSelection);
    connect(actions_[Command::Mirror], &QAction::triggered, this, &SchematicView::mirrorSelection);
    connect(actions_[Command::Delete], &QAction::triggered, this, &SchematicView::deleteSelection);
    connect(actions_[Command::Undo], &QAction::triggered, this, [this] { cancel(); doc_->undoStack()->undo(); });
    connect(actions_[Command::Redo], &QAction::triggered, this, [this] { cancel(); doc_->undoStack()->redo(); });
    connect(actions_[Command::Copy], &QAction::triggered, this, &SchematicView::copySelection);
    connect(actions_[Command::Paste], &QAction::triggered, this, &SchematicView::paste);
    connect(actions_[Command::SelectAll], &QAction::triggered, this, &SchematicView::selectAll);
    connect(actions_[Command::Fit], &QAction::triggered, this, &SchematicView::fitToView);
    connect(actions_[Command::AddComponent], &QAction::triggered, this, &SchematicView::addComponentRequested);
    connect(actions_[Command::GridSnap], &QAction::toggled, this, &SchematicView::setGridSnap);
    watchDocument();
}

void SchematicView::watchDocument() {
    connect(doc_, &EditorDocument::changed, this, &SchematicView::onDocumentChanged);
    connect(doc_, &EditorDocument::pageChanged, this, &SchematicView::onPageChanged);
    connect(doc_->undoStack(), &QUndoStack::canUndoChanged, this,
            [this](bool can) { actions_[Command::Undo]->setEnabled(can && !simulating_); });
    connect(doc_->undoStack(), &QUndoStack::canRedoChanged, this,
            [this](bool can) { actions_[Command::Redo]->setEnabled(can && !simulating_); });
    actions_[Command::Undo]->setEnabled(doc_->undoStack()->canUndo() && !simulating_);
    actions_[Command::Redo]->setEnabled(doc_->undoStack()->canRedo() && !simulating_);
}

void SchematicView::setDocument(EditorDocument* doc) {
    setTool(Tool::Select);
    setSelection({});
    hoverPin_.reset();
    rubberBand_ = panning_ = false;
    if (doc_) {
        disconnect(doc_, nullptr, this, nullptr);
        disconnect(doc_->undoStack(), nullptr, this, nullptr);
    }
    doc_ = doc;
    pageViews_.clear();
    page_ = doc_->page();
    watchDocument();
    onDocumentChanged();
}

void SchematicView::onPageChanged() {
    // A tool goes on to the other sheet, but nothing that was half done.
    boxStart_.reset();
    noteResize_ = {};
    wireDrag_ = {};
    wirePoints_.clear();
    dragDelta_ = {};
    dragging_ = rubberBand_ = false;
    hoverPin_.reset();
    pageViews_[page_] = viewport();
    page_ = doc_->page();
    if (!selection_.empty()) setSelection({});
    onSheetsRead();
    if (const auto it = pageViews_.find(page_); it != pageViews_.end() && !it->second.fitted) setViewport(it->second);
    else fitToView();
}

const Schematic& SchematicView::drawing() const { return doc_->pageDrawing(); }

void SchematicView::onSheetsRead() {
    cache_ = drawing().connectivity();
    outside_ = outOfSheet(drawing());
}

void SchematicView::setViewport(const Viewport& v) {
    offset_ = v.offset;
    zoom_ = v.zoom;
    fitted_ = v.fitted;
    update();
}

void SchematicView::onDocumentChanged() {
    // Drop selected items that no longer exist (after undo, delete...).
    std::set<ItemRef> keep;
    for (const auto& it : selection_)
        if (drawing().contains(it)) keep.insert(it);
    const bool selChanged = keep.size() != selection_.size();
    selection_ = std::move(keep);
    onSheetsRead();
    if (!simulating_ && !doc_->circuitKept()) {
        // Results belong to the circuit that was simulated.
        readings_.clear();
        litLeds_.clear();
        ledColours_.clear();
        displays_.clear();
        pinLevels_.clear();
        notice_.clear();
        meters_.clear();
        partTexts_.clear();
        partAngles_.clear();
        burnt_.clear();
    }
    if (selChanged) emit selectionChanged();
    update();
}

// --- coordinates ----------------------------------------------------------

QPointF SchematicView::toScreen(GridPoint g) const {
    return offset_ + QPointF(g.x, g.y) * kGrid * zoom_;
}

QPointF SchematicView::toGrid(QPointF s) const {
    return (s - offset_) / (kGrid * zoom_);
}

std::optional<SchematicView::PinHit> SchematicView::pinNear(QPointF g, double radius) const {
    std::optional<PinHit> best;
    double bestD = radius;
    for (const auto& part : drawing().parts()) {
        const auto pins = drawing().pinPositions(part);
        for (size_t i = 0; i < pins.size(); ++i) {
            const double d = std::hypot(g.x() - pins[i].x, g.y() - pins[i].y);
            if (d <= bestD) {
                bestD = d;
                best = PinHit{part.id, static_cast<int>(i), pins[i]};
            }
        }
    }
    return best;
}

GridPoint SchematicView::gridUnder(QPointF screen) const {
    const QPointF g = toGrid(screen);
    return {static_cast<int>(std::lround(g.x())), static_cast<int>(std::lround(g.y()))};
}

GridPoint SchematicView::snapped(QPointF screen, std::optional<PinHit>* pin) const {
    const QPointF g = toGrid(screen);
    if (pin) pin->reset();
    if (snap_) {
        // The magnet: pins first, then wires.
        if (auto hit = pinNear(g, 1.2)) {
            if (pin) *pin = hit;
            return hit->pos;
        }
        for (const auto& w : drawing().wires())
            for (size_t k = 0; k + 1 < w.points.size(); ++k)
                if (distToSegment(g, qp(w.points[k]), qp(w.points[k + 1])) < 0.6) {
                    const GridPoint a = w.points[k], b = w.points[k + 1];
                    GridPoint p{static_cast<int>(std::lround(g.x())), static_cast<int>(std::lround(g.y()))};
                    if (a.x == b.x) p.x = a.x;
                    if (a.y == b.y) p.y = a.y;
                    if (onSegment(p, a, b)) return p;
                }
    }
    return {static_cast<int>(std::lround(g.x())), static_cast<int>(std::lround(g.y()))};
}

bool SchematicView::isConnectionPoint(GridPoint p) const {
    for (const auto& part : drawing().parts())
        for (const auto& pin : drawing().pinPositions(part))
            if (pin == p) return true;
    for (const auto& w : drawing().wires())
        for (size_t k = 0; k + 1 < w.points.size(); ++k)
            if (onSegment(p, w.points[k], w.points[k + 1])) return true;
    return false;
}

std::optional<ItemRef> SchematicView::itemAt(QPointF g) const {
    const Schematic& s = drawing();
    for (const auto& pr : s.probes())
        if (std::hypot(g.x() - pr.pos.x, g.y() - pr.pos.y) < 1.2) return ItemRef{ItemType::Probe, pr.id};
    if (const NetLabel* l = labelAt(offset_ + g * kGrid * zoom_)) return ItemRef{ItemType::Label, l->id};
    for (auto it = s.parts().rbegin(); it != s.parts().rend(); ++it)
        if (partBox(*it).adjusted(-0.6, -0.6, 0.6, 0.6).contains(g)) return ItemRef{ItemType::Part, it->id};
    for (const auto& w : s.wires())
        for (size_t k = 0; k + 1 < w.points.size(); ++k)
            if (distToSegment(g, qp(w.points[k]), qp(w.points[k + 1])) < 0.5) return ItemRef{ItemType::Wire, w.id};
    return noteAt(g); // under everything else
}

std::optional<ItemRef> SchematicView::noteAt(QPointF g) const {
    const auto& notes = drawing().notes();
    for (auto n = notes.rbegin(); n != notes.rend(); ++n) {
        const QRectF box = NotePainter::box(*n, font());
        bool hit = box.contains(g);
        if (n->kind == Note::Kind::Box) {
            // By its line or its title: inside it there is a circuit to work
            // on. Once selected, the whole of it can be grabbed.
            const double near = std::clamp(5 / (kGrid * zoom_), 0.4, 3.0);
            const bool line = box.adjusted(-near, -near, near, near).contains(g) && !box.adjusted(near, near, -near, -near).contains(g);
            hit = line || NotePainter::title(*n, font()).contains(g) || (hit && selection_ == std::set<ItemRef>{{ItemType::Note, n->id}});
        }
        if (hit) return ItemRef{ItemType::Note, n->id};
    }
    return std::nullopt;
}

QRectF SchematicView::noteOnScreen(const Note& n) const {
    const QRectF box = NotePainter::box(n, font());
    return QRectF(offset_ + box.topLeft() * kGrid * zoom_, box.size() * kGrid * zoom_);
}

bool SchematicView::onlyNotes() const {
    return !selection_.empty() && std::all_of(selection_.begin(), selection_.end(), [](const ItemRef& i) { return i.type == ItemType::Note; });
}

const Note* SchematicView::resizable() const {
    if (simulating_ || tool_ != Tool::Select || selection_.size() != 1 || selection_.begin()->type != ItemType::Note) return nullptr;
    const Note* n = drawing().note(selection_.begin()->id);
    return n && n->kind == Note::Kind::Box ? n : nullptr;
}

SchematicView::NoteResize SchematicView::handleAt(QPointF screen) const {
    const Note* n = resizable();
    if (!n) return {};
    const QRectF r = noteOnScreen(*n);
    for (int x : {-1, 1, 0}) // the corners first
        for (int y : {-1, 1, 0}) {
            if (!x && !y) continue;
            const QPointF at(r.center().x() + x * r.width() / 2, r.center().y() + y * r.height() / 2);
            if (std::abs(screen.x() - at.x()) <= 6 && std::abs(screen.y() - at.y()) <= 6) return {n->id, x, y};
        }
    return {};
}

Note SchematicView::resized(Note n, int x, int y, GridPoint d) {
    int left = n.x, top = n.y, right = n.x + n.width, bottom = n.y + n.height;
    // A side stops one step before the opposite one.
    if (x < 0) left = std::min(left + d.x, right - 1);
    if (x > 0) right = std::max(right + d.x, left + 1);
    if (y < 0) top = std::min(top + d.y, bottom - 1);
    if (y > 0) bottom = std::max(bottom + d.y, top + 1);
    n.x = left;
    n.y = top;
    n.width = right - left;
    n.height = bottom - top;
    return n;
}

Note SchematicView::boxBetween(GridPoint a, GridPoint b) {
    Note n;
    n.x = std::min(a.x, b.x);
    n.y = std::min(a.y, b.y);
    n.width = std::abs(a.x - b.x);
    n.height = std::abs(a.y - b.y);
    n.bold = true; // the title
    n.size = 18;
    return n;
}

void SchematicView::finishBox() {
    const Note n = boxBetween(*boxStart_, cursor_);
    boxStart_.reset();
    int id = 0;
    doc_->edit(tr("Retângulo"), [&](Schematic& s) {
        id = s.addNote(n);
        return true;
    });
    // Selected, so that its size, title and colour are at hand.
    setTool(Tool::Select);
    setSelection({{ItemType::Note, id}});
}

bool SchematicView::changeNote(int id, const std::function<void(Note&)>& change) {
    const Note* now = drawing().note(id);
    if (simulating_ || !now) return false;
    Note after = *now;
    change(after);
    if (after == *now || (after.kind == Note::Kind::Text && after.text.empty())) return false;
    return doc_->edit(after.kind == Note::Kind::Text ? tr("Mudar texto") : tr("Mudar retângulo"), [&](Schematic& s) {
        *s.note(id) = after;
        return true;
    });
}

void SchematicView::askNoteText(int id) {
    const Note* n = drawing().note(id);
    if (!n) return;
    const QString before = QString::fromStdString(n->text);
    bool ok = false;
    const QString text = n->kind == Note::Kind::Text
                             ? QInputDialog::getMultiLineText(this, tr("Texto"), tr("Escreva o texto (Enter faz outra linha):"), before, &ok)
                             : QInputDialog::getText(this, tr("Retângulo"), tr("Título do retângulo (pode ficar vazio):"), QLineEdit::Normal, before, &ok);
    if (ok) changeNote(id, [&](Note& note) { note.text = text.trimmed().toStdString(); });
}

namespace {
QFont labelFont(QFont f, double shrink) {
    f = withoutLigatures(f);
    f.setPixelSize(std::max(1, int(std::lround(12 * shrink))));
    return f;
}
} // namespace

QRectF SchematicView::labelBox(const NetLabel& l) const {
    const QPointF a = toScreen(l.pos);
    const double length = QFontMetrics(labelFont(font(), shrink())).horizontalAdvance(QString::fromStdString(l.text)) + 14 * shrink();
    const double k = shrink();
    if (freePinSide(l.pos) == l.rotation) {
        // In line with its pin, so it cannot be taken for the next one's.
        const double h = std::clamp(2 * kGrid * zoom_ - 1, 13.0 * k, 18.0);
        switch (l.rotation) {
        case 1: return {a.x() - h / 2, a.y() + 5, h, length};
        case 2: return {a.x() - 5 - length, a.y() - h / 2, length, h};
        case 3: return {a.x() - h / 2, a.y() - 5 - length, h, length};
        default: return {a.x() + 5, a.y() - h / 2, length, h};
        }
    }
    switch (l.rotation) {
    case 1: return {a.x() - 21 * k, a.y() - 4 * k, 18 * k, length};
    case 2: return {a.x() + 4 * k - length, a.y() - 22 * k, length, 18 * k};
    case 3: return {a.x() - 21 * k, a.y() + 4 * k - length, 18 * k, length};
    default: return {a.x() - 4 * k, a.y() - 22 * k, length, 18 * k};
    }
}

const NetLabel* SchematicView::labelAt(QPointF screen) const {
    const auto& labels = drawing().labels();
    for (auto l = labels.rbegin(); l != labels.rend(); ++l)
        if (QLineF(screen, toScreen(l->pos)).length() < 6) return &*l;
    for (auto l = labels.rbegin(); l != labels.rend(); ++l)
        if (labelBox(*l).contains(screen)) return &*l;
    return nullptr;
}

const NetLabel* SchematicView::labelForTool() const {
    const Schematic& s = drawing();
    for (const auto& l : s.labels())
        if (l.pos == cursor_) return &l;
    // The name may lie over the pin next to it: a click there is for that
    // pin, which gets a label of its own.
    const NetLabel* l = labelAt(mouse_);
    const auto group = s.groupAt(cache_, cursor_);
    return l && (!group || group == s.groupAt(cache_, l->pos)) ? l : nullptr;
}

int SchematicView::labelDirection(GridPoint pos) const {
    if (labelTurn_) return *labelTurn_;
    return freePinSide(pos).value_or(0);
}

std::optional<int> SchematicView::freePinSide(GridPoint pos) const {
    const Schematic& s = drawing();
    for (const auto& w : s.wires())
        for (size_t k = 0; k + 1 < w.points.size(); ++k)
            if (onSegment(pos, w.points[k], w.points[k + 1])) return std::nullopt;
    const auto hit = pinNear(qp(pos), 0.1);
    return hit ? std::optional(pinSide(*hit)) : std::nullopt;
}

int SchematicView::pinSide(const PinHit& hit) const {
    const Part* part = drawing().part(hit.partId);
    if (!part) return 0;
    const GridPoint pos = hit.pos;
    const QRectF body = partBox(*part);
    if (pos.y <= body.top()) return 3;
    if (pos.y >= body.bottom()) return 1;
    return pos.x <= body.left() ? 2 : 0;
}

void SchematicView::paintLabel(QPainter& p, const NetLabel& l, const QColor& color) {
    const QPointF a = toScreen(l.pos);
    const QRectF box = labelBox(l);
    const bool upright = l.rotation % 2;
    p.setFont(labelFont(font(), shrink()));
    p.setPen(QPen(color, 1.4 * shrink()));
    p.setBrush(themed(0x102a1e));
    p.drawRoundedRect(box, 3 * shrink(), 3 * shrink());
    p.drawLine(a, QPointF(std::clamp(a.x(), box.left(), box.right()), std::clamp(a.y(), box.top(), box.bottom())));
    // Green means "1" while the terminals show their levels.
    const QColor anchor = pinLevels_.empty() ? kOk() : kWire();
    if (!pinLevels_.empty()) p.setPen(QPen(anchor, 1.4));
    p.setBrush(anchor);
    p.drawEllipse(a, 3 * shrink(), 3 * shrink());
    p.setBrush(Qt::NoBrush);
    p.setPen(kText());
    const QString text = QString::fromStdString(l.text);
    if (!upright) {
        p.drawText(box, Qt::AlignCenter, text);
        return;
    }
    p.save();
    p.translate(box.center());
    p.rotate(-90);
    p.drawText(QRectF(-box.height() / 2, -box.width() / 2, box.height(), box.width()), Qt::AlignCenter, text);
    p.restore();
}

std::set<ItemRef> SchematicView::itemsIn(QRectF r) const {
    const Schematic& s = drawing();
    std::set<ItemRef> out;
    for (const auto& p : s.parts())
        if (r.contains(partBox(p))) out.insert({ItemType::Part, p.id});
    for (const auto& w : s.wires())
        if (std::all_of(w.points.begin(), w.points.end(), [&](GridPoint g) { return r.contains(qp(g)); }))
            out.insert({ItemType::Wire, w.id});
    for (const auto& l : s.labels())
        if (r.contains(qp(l.pos))) out.insert({ItemType::Label, l.id});
    for (const auto& pr : s.probes())
        if (r.contains(qp(pr.pos))) out.insert({ItemType::Probe, pr.id});
    for (const auto& n : s.notes())
        if (r.contains(NotePainter::box(n, font()))) out.insert({ItemType::Note, n.id});
    return out;
}

QString SchematicView::describePin(const PinHit& h) const {
    const Part* p = drawing().part(h.partId);
    if (!p) return {};
    return tr("%1 · pino %2").arg(QString::fromStdString(p->component->reference()),
                                  QString::fromStdString(p->component->pins()[h.pin].name));
}

// --- tools ----------------------------------------------------------------

void SchematicView::setTool(Tool t) {
    if (t != Tool::Place) {
        ghost_.reset();
        placingKind_.clear();
        placingProto_.reset();
    }
    wirePoints_.clear();
    labelTurn_.reset();
    dragging_ = false;
    wireDrag_ = {};
    boxStart_.reset();
    noteResize_ = {};
    tool_ = t;
    const std::pair<Command, Tool> checks[] = {
        {Command::Select, Tool::Select}, {Command::Wire, Tool::Wire}, {Command::Move, Tool::Move},
        {Command::Label, Tool::Label}, {Command::VoltageProbe, Tool::VoltageProbe},
        {Command::CurrentProbe, Tool::CurrentProbe}, {Command::DmmPlus, Tool::DmmPlus},
        {Command::DmmMinus, Tool::DmmMinus}, {Command::Box, Tool::Box}, {Command::Text, Tool::Text}};
    for (const auto& [c, tool] : checks) actions_[c]->setChecked(tool == t);
    setCursor(t == Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
    emit toolChanged(t);
    refreshHint();
    update();
}

void SchematicView::startPlacing(const QString& kindId) {
    auto proto = ComponentFactory::create(kindId.toStdString(), "X");
    if (!proto) return;
    startPlacingComponent(std::move(proto), UiText::kindName(kindId.toStdString()));
}

void SchematicView::startPlacingComponent(std::unique_ptr<Component> prototype, const QString& name) {
    if (!prototype || !ComponentFactory::info(prototype->kindId())) return;
    // The same part keeps its rotation; another one starts upright.
    const bool same = ghost_ && ghost_->component->kindId() == prototype->kindId();
    const Placement keep = same ? ghost_->placement : Placement{};
    setTool(Tool::Place);
    placingKind_ = name;
    placingProto_ = std::move(prototype);
    ghost_ = std::make_unique<Part>();
    ghost_->placement = keep;
    nextGhost();
}

void SchematicView::nextGhost() {
    const KindInfo* info = ComponentFactory::info(placingProto_->kindId());
    ghost_->component = placingProto_->clone();
    ghost_->component->setReference(doc_->schematic().nextReference(info->prefix));
    ghost_->placement.pos = cursor_;
    setFocus();
    update();
}

void SchematicView::cancel() {
    if (tool_ == Tool::Wire && !wirePoints_.empty()) {
        wirePoints_.clear();
        refreshHint();
        update();
        return;
    }
    if (boxStart_) {
        boxStart_.reset();
        update();
        return;
    }
    if (dragging_ || wireDrag_.wire || noteResize_.id) {
        dragging_ = false;
        wireDrag_ = {};
        noteResize_ = {};
        dragDelta_ = {};
        update();
        return;
    }
    if (plotPicking_) {
        setPlotPicking(false);
        return;
    }
    if (tool_ != Tool::Select) setTool(Tool::Select);
    else if (!selection_.empty()) setSelection({});
}

void SchematicView::setSelection(std::set<ItemRef> items) {
    // Chosen in a list: its sheet comes to the front.
    if (!items.empty()) doc_->setPage(doc_->schematic().slotOf(*items.begin()));
    selection_ = std::move(items);
    emit selectionChanged();
    update();
}

void SchematicView::setGridSnap(bool on) {
    snap_ = on;
    if (actions_[Command::GridSnap]->isChecked() != on) actions_[Command::GridSnap]->setChecked(on);
}

void SchematicView::setNotice(const QString& text, bool problem) {
    notice_ = text;
    noticeProblem_ = problem;
    update();
}

void SchematicView::setLitLeds(std::set<int> parts, std::map<int, QColor> colours) {
    litLeds_ = std::move(parts);
    ledColours_ = std::move(colours);
    update();
}

void SchematicView::setPinLevels(PinLevels levels) {
    if (levels == pinLevels_) return;
    pinLevels_ = std::move(levels);
    update();
}

QColor SchematicView::levelColor(Logic level) {
    switch (level) {
    case Logic::Low: return themed(0xe5484d);
    case Logic::High: return themed(0x2fd27a);
    default: return themed(0x8a94a6);
    }
}

void SchematicView::setProbeReadings(QMap<int, QString> readings) {
    readings_ = std::move(readings);
    update();
}

QColor SchematicView::channelColor(int i) {
    const QColor colors[] = {themed(0xf5a623), themed(0x38c6f4),
                                    themed(0x2fd27a), themed(0xe05cd5),
                                    themed(0xf2e14c), themed(0xa48bfa)};
    return colors[i % 6];
}

namespace {
QString describeItems(const Schematic& s, const std::set<ItemRef>& items, const QString& one,
                      const QString& many) {
    if (items.size() == 1 && items.begin()->type == ItemType::Part)
        if (const Part* p = s.part(items.begin()->id))
            return one.arg(QString::fromStdString(p->component->reference()));
    if (items.size() == 1 && items.begin()->type == ItemType::Note)
        if (const Note* n = s.note(items.begin()->id))
            return one.arg(n->kind == Note::Kind::Text ? SchematicView::tr("texto") : SchematicView::tr("retângulo"));
    return many.arg(items.size());
}
} // namespace

void SchematicView::rotateSelection() {
    if (tool_ == Tool::Place && ghost_) {
        ghost_->placement.rotation = (ghost_->placement.rotation + 1) % 4;
        update();
        return;
    }
    if (tool_ == Tool::Label && !simulating_) {
        // On a label: turns it. Elsewhere: turns the one about to be placed.
        const NetLabel* l = labelForTool();
        if (!l) {
            labelTurn_ = (labelDirection(cursor_) + 3) % 4;
            update();
            return;
        }
        const std::set<ItemRef> one{{ItemType::Label, l->id}};
        doc_->edit(tr("Girar rótulo %1").arg(QString::fromStdString(l->text)), [&](Schematic& s) { s.rotate(one); return true; });
        return;
    }
    if (selection_.empty()) return;
    const QString text = describeItems(drawing(), selection_, tr("Girar %1"), tr("Girar %1 itens"));
    const auto sel = selection_;
    doc_->edit(text, [&](Schematic& s) { s.rotate(sel); return true; });
}

void SchematicView::mirrorSelection() {
    if (tool_ == Tool::Place && ghost_) {
        ghost_->placement.mirrored = !ghost_->placement.mirrored;
        update();
        return;
    }
    if (selection_.empty()) return;
    const QString text = describeItems(drawing(), selection_, tr("Espelhar %1"), tr("Espelhar %1 itens"));
    const auto sel = selection_;
    doc_->edit(text, [&](Schematic& s) { s.mirror(sel); return true; });
}

void SchematicView::deleteSelection() {
    if (selection_.empty()) return;
    const QString text = describeItems(drawing(), selection_, tr("Apagar %1"), tr("Apagar %1 itens"));
    const auto sel = selection_;
    doc_->edit(text, [&](Schematic& s) {
        for (const auto& it : sel) s.remove(it);
        return true;
    });
}

void SchematicView::selectAll() {
    std::set<ItemRef> all;
    const Schematic& s = drawing();
    for (const auto& p : s.parts()) all.insert({ItemType::Part, p.id});
    for (const auto& w : s.wires()) all.insert({ItemType::Wire, w.id});
    for (const auto& l : s.labels()) all.insert({ItemType::Label, l.id});
    for (const auto& pr : s.probes()) all.insert({ItemType::Probe, pr.id});
    for (const auto& n : s.notes()) all.insert({ItemType::Note, n.id});
    setTool(Tool::Select);
    setSelection(std::move(all));
}

namespace {
// What Ctrl+C puts in the clipboard: the text of a .simc file, and beside it
// which circuit it came from and which copy it is.
const QString kCircuitMime = QStringLiteral("application/x-piscalab-circuito");
const QString kOriginMime = QStringLiteral("application/x-piscalab-origem");

// About where the name of a label is, in grid units.
QRectF labelArea(const NetLabel& l) {
    const double length = 1.0 + 0.75 * double(l.text.size());
    switch (l.rotation) {
    case 1: return {l.pos.x - 1.8, double(l.pos.y), 1.8, length};
    case 2: return {l.pos.x - length, l.pos.y - 1.8, length, 1.8};
    case 3: return {l.pos.x - 1.8, l.pos.y - length, 1.8, length};
    default: return {double(l.pos.x), l.pos.y - 1.8, length, 1.8};
    }
}

// Something of the sheet, from millimetres to grid units.
QRectF onGrid(const DrawingSheet& s, const DrawingSheet::Box& b) {
    return {s.x + b.x / s.step, s.y + b.y / s.step, b.w / s.step, b.h / s.step};
}
QRectF pageRect(const DrawingSheet& s) { return onGrid(s, {0, 0, s.size().w, s.size().h}); }

// The space taken by a whole drawing, in grid units.
QRectF itemsBox(const Schematic& s) {
    QRectF box;
    auto add = [&](QRectF r) { box = box.isNull() ? r : box.united(r); };
    for (const auto& p : s.parts()) add(partBox(p));
    for (const auto& w : s.wires())
        for (const auto& pt : w.points) add(QRectF(qp(pt), QSizeF(0.1, 0.1)));
    for (const auto& l : s.labels()) add(labelArea(l));
    for (const auto& pr : s.probes()) add(QRectF(qp(pr.pos), QSizeF(0.1, 0.1)));
    for (const auto& n : s.notes()) add(NotePainter::box(n, QApplication::font()));
    return box;
}
} // namespace

void SchematicView::copySelection() {
    if (selection_.empty()) return;
    Schematic clip;
    const Schematic& s = drawing();
    std::set<std::string> references;
    for (const auto& it : selection_) {
        if (it.type == ItemType::Part) {
            if (const Part* p = s.part(it.id)) {
                references.insert(p->component->reference());
                clip.addPart(p->component->clone(), p->placement);
            }
        } else if (it.type == ItemType::Wire) {
            for (const auto& w : s.wires())
                if (w.id == it.id) clip.addWire(w.points);
        } else if (it.type == ItemType::Label) {
            for (const auto& l : s.labels())
                if (l.id == it.id) clip.addLabel(l.pos, l.text, l.rotation);
        } else if (it.type == ItemType::Note) {
            if (const Note* n = s.note(it.id)) clip.addNote(*n);
        }
    }
    // The probes go along with what they measure. The multimeter has only
    // one lead of each colour, which stays where it is.
    for (const auto& pr : s.probes())
        if (selection_.count({ItemType::Probe, pr.id}) && isScopeChannel(pr.kind) &&
            (pr.kind != ProbeKind::Current || references.count(pr.partReference)))
            clip.addProbe(pr);
    if (clip.empty()) return;
    auto* data = new QMimeData;
    data->setData(kCircuitMime, SchematicFile::toJson(clip));
    data->setData(kOriginMime, (doc_->id() + ' ' + QUuid::createUuid().toString(QUuid::WithoutBraces)).toLatin1());
    QGuiApplication::clipboard()->setMimeData(data);
}

void SchematicView::paste() {
    const QMimeData* data = QGuiApplication::clipboard()->mimeData();
    if (!data || !data->hasFormat(kCircuitMime)) return;
    Schematic clip;
    QString error;
    if (!SchematicFile::fromJson(data->data(kCircuitMime), clip, &error)) {
        emit hintChanged(error);
        return;
    }
    if (clip.empty()) return;
    const QString origin = QString::fromLatin1(data->data(kOriginMime));
    const bool sameCircuit = origin.section(' ', 0, 0) == doc_->id();
    const Schematic& here = drawing();

    GridPoint shift;
    if (sameCircuit) {
        // Beside the original; each paste lands a bit further away.
        if (origin != lastPasted_) pasteCount_ = 0;
        lastPasted_ = origin;
        ++pasteCount_;
        shift = {4 * pasteCount_, 4 * pasteCount_};
        // On another sheet, in the same place where it was on its own.
        if (const int from = Schematic::slotOf(int(itemsBox(clip).center().x())); from != page_)
            shift = {Schematic::originX(page_) - Schematic::originX(from) + 4 * (pasteCount_ - 1), 4 * (pasteCount_ - 1)};
    } else {
        // From another circuit: in the middle of the screen, or to the right
        // of the drawing when it would land on top of something. Touching
        // pins and wires would be connected.
        const QRectF box = itemsBox(clip);
        QPointF move = toGrid(QPointF(width() / 2.0, height() / 2.0)) - box.center();
        if (!here.empty()) {
            const QRectF used = itemsBox(here);
            if (used.adjusted(-2, -2, 2, 2).intersects(box.translated(move)))
                move = QPointF(used.right() + 6, used.top()) - box.topLeft();
        }
        shift = {static_cast<int>(std::ceil(move.x())), static_cast<int>(std::ceil(move.y()))};
    }

    // Labels with the same text join nets without a wire: worth saying.
    QStringList joined;
    if (!sameCircuit)
        for (const auto& l : clip.labels())
            for (const auto& other : doc_->circuit().labels())
                if (other.text == l.text && !joined.contains(QString::fromStdString(l.text)))
                    joined << QString::fromStdString(l.text);

    std::set<ItemRef> pasted;
    doc_->edit(tr("Colar %1 itens").arg(clip.parts().size() + clip.wires().size() + clip.labels().size() + clip.probes().size() + clip.notes().size()),
               [&](Schematic& s) {
                   std::map<std::string, std::string> renamed;
                   for (const auto& p : clip.parts()) {
                       auto c = p.component->clone();
                       // The name stays when nobody here has it.
                       const std::string old = c->reference();
                       if (s.partByReference(old)) {
                           const KindInfo* info = ComponentFactory::info(c->kindId());
                           c->setReference(s.nextReference(info ? info->prefix : "U"));
                       }
                       renamed[old] = c->reference();
                       Placement pl = p.placement;
                       pl.pos = pl.pos + shift;
                       pasted.insert({ItemType::Part, s.addPart(std::move(c), pl)});
                   }
                   for (const auto& w : clip.wires()) {
                       auto pts = w.points;
                       for (auto& pt : pts) pt = pt + shift;
                       pasted.insert({ItemType::Wire, s.addWire(pts)});
                   }
                   for (const auto& l : clip.labels())
                       pasted.insert({ItemType::Label, s.addLabel(l.pos + shift, l.text, l.rotation)});
                   for (Note n : clip.notes()) {
                       n.x += shift.x;
                       n.y += shift.y;
                       pasted.insert({ItemType::Note, s.addNote(std::move(n))});
                   }
                   for (Probe pr : clip.probes()) {
                       pr.pos = pr.pos + shift;
                       if (pr.kind == ProbeKind::Current) pr.partReference = renamed[pr.partReference];
                       pasted.insert({ItemType::Probe, s.addProbe(pr)});
                   }
                   return true;
               });
    setTool(Tool::Select);
    setSelection(std::move(pasted));
    if (sameCircuit) return;
    const QRectF box = itemsBox(clip).translated(qp(shift));
    if (!QRectF(toGrid({0, 0}), toGrid(QPointF(width(), height()))).contains(box)) fitToView();
    emit hintChanged(joined.isEmpty()
                         ? tr("Colado de outro circuito. Arraste para mudar de lugar.")
                         : tr("Colado. Este circuito já tinha o rótulo %1: nós com o mesmo nome ficam ligados.").arg(joined.join(QStringLiteral(", "))));
}

void SchematicView::fitToView() {
    const Schematic& s = drawing();
    QRectF box;
    auto add = [&](QRectF r) { box = box.isNull() ? r : box.united(r); };
    for (const auto& p : s.parts()) add(partBox(p).adjusted(-3, -3, 3, 3));
    for (const auto& w : s.wires())
        for (const auto& pt : w.points) add(QRectF(qp(pt), QSizeF(0.1, 0.1)));
    for (const auto& l : s.labels()) add(labelArea(l));
    for (const auto& n : s.notes()) add(NotePainter::box(n, font()));
    if (box.isNull()) box = QRectF(Schematic::originX(s.pages().front().slot) - 10, -10, 20, 20);
    if (s.sheet().shown) add(pageRect(s.sheet())); // the whole page
    box.adjust(-4, -4, 4, 4);
    zoom_ = std::clamp(std::min(width() / (box.width() * kGrid), height() / (box.height() * kGrid)), s.sheet().shown ? kMinZoom : 0.2, 4.0);
    offset_ = QPointF(width() / 2.0, height() / 2.0) - box.center() * kGrid * zoom_;
    fitted_ = true;
    update();
}

QPixmap SchematicView::picture(const Schematic& s, QSize size, double pixelRatio) {
    Schematic alone = s.only({s.pages().front().slot}); // the page would leave the circuit tiny
    alone.setSheet({});
    EditorDocument doc;
    doc.reset(std::move(alone));
    SchematicView view(&doc);
    // Drawn larger and then reduced: texts have a minimum size on screen.
    constexpr double kReduce = 1.6;
    view.setMinimumSize(0, 0);
    view.resize(size * kReduce);
    view.fitToView();
    // Less margin than in the editor.
    const QPointF middle(view.width() / 2.0, view.height() / 2.0);
    view.offset_ = middle + (view.offset_ - middle) * 1.1;
    view.zoom_ *= 1.1;
    QPixmap pm(size * pixelRatio);
    pm.fill(kBackground());
    QPainter p(&pm);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    p.scale(pixelRatio / kReduce, pixelRatio / kReduce);
    view.render(&p);
    p.end();
    pm.setDevicePixelRatio(pixelRatio);
    return pm;
}

void SchematicView::print(QPainter& p, const Schematic& s, double pixelsPerStep) {
    Schematic plain = s;
    for (const auto& pr : s.probes()) plain.remove({ItemType::Probe, pr.id});
    EditorDocument doc;
    doc.reset(std::move(plain));
    SchematicView view(&doc);
    view.printing_ = true;
    view.offset_ = {0, 0};
    // Lines and texts in the proportions of a close look on the screen.
    view.zoom_ = 1.25;
    p.save();
    p.scale(pixelsPerStep / (kGrid * view.zoom_), pixelsPerStep / (kGrid * view.zoom_));
    p.setFont(withoutLigatures(view.font()));
    view.paintDrawing(p);
    p.restore();
}

QRectF SchematicView::drawingArea(const Schematic& s) {
    Schematic plain = s;
    for (const auto& pr : s.probes()) plain.remove({ItemType::Probe, pr.id});
    const QRectF box = itemsBox(plain);
    return box.isNull() ? box : box.adjusted(-2, -2, 2, 3); // names around the parts
}

QStringList SchematicView::outOfSheet(const Schematic& s) {
    const DrawingSheet& sheet = s.sheet();
    if (!sheet.shown) return {};
    const QRectF frame = onGrid(sheet, sheet.frame()), block = onGrid(sheet, sheet.titleBlock());
    auto out = [&](QRectF r) { return !frame.contains(r) || block.intersects(r); };
    QStringList names;
    for (const auto& p : s.parts())
        if (out(partBox(p))) names << QString::fromStdString(p.component->reference());
    for (const auto& l : s.labels())
        if (out(labelArea(l))) names << QString::fromStdString(l.text);
    bool wires = false;
    for (const auto& w : s.wires())
        for (size_t k = 0; k + 1 < w.points.size(); ++k)
            wires |= out(QRectF(qp(w.points[k]), qp(w.points[k + 1])).normalized().adjusted(-0.01, -0.01, 0.01, 0.01));
    if (wires) names << tr("fios");
    for (const auto& n : s.notes())
        if (out(NotePainter::box(n, QApplication::font()))) names << (n.kind == Note::Kind::Text ? tr("texto") : tr("retângulo"));
    names.removeDuplicates();
    return names;
}

std::vector<GridPoint> SchematicView::wireRoute() const {
    std::vector<GridPoint> route = wirePoints_;
    if (route.empty()) return route;
    const GridPoint last = route.back();
    if (cursor_ != last) {
        if (cursor_.x != last.x && cursor_.y != last.y)
            route.push_back(horizontalFirst_ ? GridPoint{cursor_.x, last.y} : GridPoint{last.x, cursor_.y});
        route.push_back(cursor_);
    }
    return route;
}

void SchematicView::finishWire() {
    const auto route = wireRoute();
    wirePoints_.clear();
    refreshHint();
    if (route.size() < 2 || route.front() == route.back()) {
        update();
        return;
    }
    QString endText;
    if (hoverPin_ && hoverPin_->pos == route.back()) endText = describePin(*hoverPin_);
    else if (isConnectionPoint(route.back())) endText = tr("fio");
    const QString text = endText.isEmpty() ? tr("Fio a partir de %1").arg(wireStartText_)
                                           : tr("Fio de %1 até %2").arg(wireStartText_, endText);
    doc_->edit(text, [&](Schematic& s) { return s.addWire(route) != 0; });
}

bool SchematicView::applyWireDrag(Schematic& s) const {
    if (!wireDrag_.wire || dragDelta_ == GridPoint{}) return false;
    if (wireDrag_.point >= 0) {
        const Wire* w = s.wire(wireDrag_.wire);
        if (!w || wireDrag_.point >= int(w->points.size())) return false;
        return s.dragWirePoint(wireDrag_.wire, wireDrag_.point, w->points[wireDrag_.point] + dragDelta_);
    }
    return s.dragWireSegment(wireDrag_.wire, wireDrag_.segment, dragDelta_);
}

void SchematicView::commitWireDrag() {
    const bool endPoint = wireDrag_.point >= 0;
    if (dragDelta_ != GridPoint{})
        doc_->edit(endPoint ? tr("Mover ponta do fio") : tr("Ajustar fio"),
                   [&](Schematic& s) { return applyWireDrag(s); });
    wireDrag_ = {};
    dragDelta_ = {};
    update();
}

void SchematicView::commitMove() {
    const GridPoint d = dragDelta_;
    dragging_ = false;
    dragDelta_ = {};
    if (d == GridPoint{} || selection_.empty()) {
        update();
        return;
    }
    const auto sel = selection_;
    const QString text = describeItems(drawing(), sel, tr("Mover %1"), tr("Mover %1 itens"));
    doc_->edit(text, [&](Schematic& s) { s.move(sel, d); return true; });
}

QString SchematicView::hintText() const {
    if (simulating_ && probeTool(tool_)) {
        if (tool_ == Tool::CurrentProbe)
            return tr("Simulando · ponta de corrente: clique num componente · Esc volta às entradas");
        return tr("Simulando · ponta de tensão: clique num fio ou pino · Esc volta às entradas");
    }
    if (simulating_)
    {
        for (const auto& p : drawing().parts()) {
            if (isKeypadKind(p.component->kindId()))
                return tr("Simulando: segure uma tecla do teclado com o mouse; nos sensores, arraste o valor ou use a roda; clique nas chaves para trocar · Parar libera a edição");
            if (hasSliders(p.component->kindId()))
                return tr("Simulando: arraste o valor no desenho do sensor, ou use a roda do mouse; clique nas chaves para trocar · Parar libera a edição");
        }
        return tr("Simulando: clique nas chaves para trocar; segure o botão para apertar; arraste a alavanca do joystick; no potenciômetro, clique (esquerda −, direita +) ou use a roda · Parar libera a edição");
    }
    switch (tool_) {
    case Tool::Wire:
        return wirePoints_.empty()
                   ? tr("Fio: clique num pino ou ponto para começar · Esc volta para Selecionar")
                   : tr("Fio: clique para dobrar o canto · Espaço troca a direção do canto · Enter ou duplo clique termina · Esc cancela");
    case Tool::Place:
        return tr("%1 · clique para colocar · R gira · X espelha · Esc termina").arg(placingKind_);
    case Tool::Move: return tr("Mover: clique num item, leve até o lugar e clique de novo");
    case Tool::Label: return tr("Rótulo: clique num fio ou pino para dar nome ao nó · R gira · Esc termina");
    case Tool::VoltageProbe: return tr("Ponta de tensão: clique num fio ou pino; a tensão aparece no gráfico");
    case Tool::CurrentProbe: return tr("Ponta de corrente: clique num componente ou num fio ligado a ele; a corrente aparece no gráfico");
    case Tool::DmmPlus: return tr("Ponta + (vermelha) do multímetro: clique no ponto que quer medir");
    case Tool::DmmMinus: return tr("Ponta − (preta) do multímetro: clique na referência, normalmente o terra");
    case Tool::Box: return tr("Retângulo: arraste de um canto ao outro · Esc cancela");
    case Tool::Text: return tr("Texto: clique no lugar onde ele começa · Esc termina");
    case Tool::Select: break;
    }
    if (plotPicking_)
        return tr("Modo SPICE: clique num fio para ver a tensão ou num componente para ver a corrente · Esc volta a editar");
    return {};
}

void SchematicView::refreshHint() { emit hintChanged(hintText()); }

// --- mouse and keyboard ----------------------------------------------------

void SchematicView::mousePressEvent(QMouseEvent* e) {
    setFocus();
    mouse_ = e->position();
    if (e->button() == Qt::MiddleButton) {
        panning_ = true;
        panStart_ = mouse_;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (e->button() == Qt::RightButton) {
        cancel();
        return;
    }
    if (e->button() != Qt::LeftButton) return;

    if (simulating_ && !probeTool(tool_)) {
        // Only inputs (and the probes, see probeTool) react while the
        // simulation runs.
        const auto hit = itemAt(toGrid(mouse_));
        const Part* part = hit && hit->type == ItemType::Part ? drawing().part(hit->id) : nullptr;
        if (part && isInput(*part)) {
            if (part->component->kindId() == "joystick") {
                pressJoystick(*part);
                return;
            }
            if (isKeypadKind(part->component->kindId())) {
                const QPointF at = inSymbol(*part);
                const int key = KeypadShape::keyAt(at.x(), at.y());
                if (key < 0) return;
                heldKeypad_ = part->id;
                setInputValue(part->id, "keys", double(1u << key));
                return;
            }
            if (hasSliders(part->component->kindId())) {
                // The nearest slider of the symbol follows the mouse.
                const QPointF at = inSymbol(*part);
                double nearest = 1.3;
                for (const auto& slider : symbolSliders(part->component->kindId())) {
                    const double away = std::abs(at.y() - slider.y);
                    if (away > nearest || at.x() < slider.x0 - 1 || at.x() > slider.x1 + 1) continue;
                    nearest = away;
                    heldSensor_ = part->id;
                    heldValue_ = slider.key;
                }
                if (heldSensor_) dragValue();
                return;
            }
            const double dx = toGrid(mouse_).x() - part->placement.pos.x;
            operateInput(part->id, dx < 0 ? -10.0 : 10.0);
            if (part->component->kindId() == "button") heldButton_ = part->id; // opens again on release
        } else {
            emit hintChanged(tr("Para mudar o circuito, clique em Parar. Pontas de prova (P, I) podem ser postas agora."));
        }
        return;
    }

    std::optional<PinHit> pin;
    cursor_ = snapped(mouse_, &pin);
    hoverPin_ = pin;
    const Schematic& s = drawing();

    if (const NoteResize handle = handleAt(mouse_); handle.id) {
        noteResize_ = handle;
        dragStart_ = gridUnder(mouse_);
        dragDelta_ = {};
        return;
    }

    if (plotPicking_ && tool_ == Tool::Select) {
        // Like LTspice: a wire or pin plots its voltage, a part its current.
        const QPointF g = toGrid(mouse_);
        if (pin) {
            emit plotPointRequested(pin->pos);
            return;
        }
        const auto hit = itemAt(g);
        if (hit && hit->type == ItemType::Wire) {
            emit plotPointRequested(cursor_);
            return;
        }
        if (hit && hit->type == ItemType::Part) {
            const Part* part = s.part(hit->id);
            if (part && !part->component->isGround()) {
                emit plotPartRequested(hit->id);
                return;
            }
        }
    }

    switch (tool_) {
    case Tool::Place: {
        if (!ghost_) return;
        auto c = ghost_->component->clone();
        const QString text = tr("Colocar %1 (%2)")
                                 .arg(QString::fromStdString(c->reference()), UiText::valueText(*c));
        Placement pl = ghost_->placement;
        pl.pos = cursor_;
        doc_->edit(text, [&](Schematic& sch) { sch.addPart(std::move(c), pl); return true; });
        nextGhost(); // next copy, next reference
        return;
    }
    case Tool::Wire: {
        if (wirePoints_.empty()) {
            wirePoints_.push_back(cursor_);
            // Leaves a pin away from its part: sideways it would run over the
            // neighbour pins and join them all.
            if (pin) horizontalFirst_ = pinSide(*pin) % 2 == 0;
            wireStartText_ = pin ? describePin(*pin)
                                 : QStringLiteral("(%1, %2)").arg(cursor_.x).arg(cursor_.y);
            refreshHint();
        } else if (cursor_ != wirePoints_.front() && isConnectionPoint(cursor_)) {
            finishWire(); // ended on a pin or another wire: junction
        } else {
            wirePoints_ = wireRoute();
        }
        update();
        return;
    }
    case Tool::Label: {
        // On a label that is already there: correct its name.
        if (const NetLabel* l = labelForTool()) {
            askLabelName(l->id);
            return;
        }
        if (!s.groupAt(cache_, cursor_)) {
            emit hintChanged(tr("Rótulo precisa ficar sobre um fio ou pino."));
            return;
        }
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Rótulo de nó"), tr("Nome do nó (ex.: Vout):"),
                                                   QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || name.isEmpty()) return;
        const GridPoint at = cursor_;
        const int turn = labelDirection(at);
        doc_->edit(tr("Rótulo %1").arg(name), [&](Schematic& sch) {
            sch.addLabel(at, name.toStdString(), turn);
            return true;
        });
        return;
    }
    case Tool::Box: {
        // Dragged, or two clicks: the second one falls on the other corner.
        cursor_ = gridUnder(mouse_);
        if (!boxStart_) boxStart_ = cursor_;
        update();
        return;
    }
    case Tool::Text: {
        const GridPoint at = gridUnder(mouse_);
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(this, tr("Texto"), tr("Escreva o texto (Enter faz outra linha):"), {}, &ok).trimmed();
        if (!ok || text.isEmpty()) return;
        Note n;
        n.kind = Note::Kind::Text;
        n.x = at.x;
        n.y = at.y;
        n.text = text.toStdString();
        n.color = Note::Color::Ink;
        int id = 0;
        doc_->edit(tr("Texto"), [&](Schematic& sch) {
            id = sch.addNote(n);
            return true;
        });
        setTool(Tool::Select);
        setSelection({{ItemType::Note, id}});
        return;
    }
    case Tool::VoltageProbe: {
        if (!s.groupAt(cache_, cursor_)) {
            emit hintChanged(tr("A ponta de tensão precisa tocar um fio ou pino."));
            return;
        }
        const GridPoint at = cursor_;
        editOrLive(tr("Ponta de tensão em (%1, %2)").arg(at.x).arg(at.y), [&](Schematic& sch) {
            sch.addProbe(Probe{0, ProbeKind::Voltage, at, {}});
            return true;
        });
        return;
    }
    case Tool::DmmPlus:
    case Tool::DmmMinus: {
        if (!s.groupAt(cache_, cursor_)) {
            emit hintChanged(tr("A ponta do multímetro precisa tocar um fio ou pino."));
            return;
        }
        const GridPoint at = cursor_;
        const bool red = tool_ == Tool::DmmPlus;
        editOrLive(red ? tr("Ponta + do multímetro") : tr("Ponta − do multímetro"), [&](Schematic& sch) {
            sch.addProbe(Probe{0, red ? ProbeKind::DmmPlus : ProbeKind::DmmMinus, at, {}});
            return true;
        });
        // One lead of each colour: after placing it, back to Selecionar.
        setTool(Tool::Select);
        return;
    }
    case Tool::CurrentProbe: {
        // Like a clamp meter: click on a component, on one of its pins or on
        // a wire that reaches a pin. The probe measures that component's
        // current (positive entering its pin 1 / "+").
        const QPointF g = toGrid(mouse_);
        const Part* target = nullptr;
        GridPoint at = cursor_;
        auto usable = [](const Part* p) { return p && !p->component->isGround(); };
        if (auto pinHit = pinNear(g, 1.2); pinHit && usable(s.part(pinHit->partId))) {
            target = s.part(pinHit->partId);
            at = pinHit->pos;
        }
        if (!target) {
            const auto hit = itemAt(g);
            if (hit && hit->type == ItemType::Part && usable(s.part(hit->id))) {
                target = s.part(hit->id);
                at = target->placement.pos;
            } else if (hit && hit->type == ItemType::Wire) {
                // Follow the wire to a pin at one of its ends.
                for (const auto& w : s.wires()) {
                    if (w.id != hit->id) continue;
                    for (GridPoint end : {w.points.front(), w.points.back()})
                        for (const auto& part : s.parts())
                            for (const auto& pin : s.pinPositions(part))
                                if (!target && pin == end && usable(&part)) target = &part;
                }
            }
        }
        if (!target) {
            emit hintChanged(tr("Clique num componente, num pino dele ou num fio ligado a ele para medir a corrente."));
            return;
        }
        const std::string ref = target->component->reference();
        editOrLive(tr("Ponta de corrente em %1").arg(QString::fromStdString(ref)), [&](Schematic& sch) {
            sch.addProbe(Probe{0, ProbeKind::Current, at, ref});
            return true;
        });
        return;
    }
    case Tool::Move: {
        if (dragging_) {
            commitMove();
            return;
        }
        if (auto hit = itemAt(toGrid(mouse_))) {
            if (!selection_.count(*hit)) setSelection({*hit});
            dragging_ = true;
            dragStart_ = onlyNotes() ? gridUnder(mouse_) : cursor_;
            dragDelta_ = {};
        }
        return;
    }
    case Tool::Select: {
        const auto hit = itemAt(toGrid(mouse_));
        const bool shift = e->modifiers() & Qt::ShiftModifier;
        if (hit && hit->type == ItemType::Wire && !shift && (selection_.empty() || selection_ == std::set<ItemRef>{*hit})) {
            // Wire editing: grab an end/corner point or a segment.
            const Wire* w = nullptr;
            for (const auto& wr : drawing().wires())
                if (wr.id == hit->id) w = &wr;
            if (w) {
                const QPointF g = toGrid(mouse_);
                wireDrag_ = {w->id, -1, -1};
                for (int i = 0; i < int(w->points.size()); ++i)
                    if (std::hypot(g.x() - w->points[i].x, g.y() - w->points[i].y) < 0.7) wireDrag_.point = i;
                if (wireDrag_.point < 0) {
                    double best = 1e9;
                    for (int k = 0; k + 1 < int(w->points.size()); ++k) {
                        const double d = distToSegment(g, qp(w->points[k]), qp(w->points[k + 1]));
                        if (d < best) {
                            best = d;
                            wireDrag_.segment = k;
                        }
                    }
                }
                setSelection({*hit});
                dragStart_ = cursor_;
                dragDelta_ = {};
                update();
                return;
            }
        }
        if (hit) {
            if (shift) {
                auto sel = selection_;
                if (!sel.erase(*hit)) sel.insert(*hit);
                setSelection(sel);
            } else if (!selection_.count(*hit)) {
                setSelection({*hit});
            }
            dragging_ = true;
            dragStart_ = onlyNotes() ? gridUnder(mouse_) : cursor_;
            dragDelta_ = {};
            const Part* part = hit->type == ItemType::Part ? drawing().part(hit->id) : nullptr;
            pressedSwitch_ = part && (part->component->kindId() == "lswitch" || part->component->kindId() == "switch" ||
                                       part->component->kindId() == "spdt") &&
                                     !shift ? part->id : 0;
        } else {
            if (!shift) setSelection({});
            rubberBand_ = true;
            bandStart_ = mouse_;
        }
        update();
        return;
    }
    }
}

void SchematicView::mouseMoveEvent(QMouseEvent* e) {
    mouse_ = e->position();
    if (panning_) {
        offset_ += mouse_ - panStart_;
        fitted_ = false;
        panStart_ = mouse_;
        update();
        return;
    }
    if (heldStick_) {
        dragStick();
        return;
    }
    if (heldSensor_) {
        dragValue();
        return;
    }
    std::optional<PinHit> pin;
    // The rectangles go by the grid alone: pins and wires do not pull them.
    const bool free = tool_ == Tool::Box || tool_ == Tool::Text || noteResize_.id || (dragging_ && onlyNotes());
    const GridPoint g = free ? gridUnder(mouse_) : snapped(mouse_, &pin);
    hoverPin_ = pin;
    if (g != cursor_) {
        cursor_ = g;
        emit cursorMoved({g.x - Schematic::originX(page_), g.y});
    }
    if (ghost_) ghost_->placement.pos = cursor_;
    if (dragging_ || wireDrag_.wire || noteResize_.id) dragDelta_ = cursor_ - dragStart_;
    if (tool_ == Tool::Select && !simulating_ && !dragging_ && !wireDrag_.wire && !noteResize_.id && !rubberBand_) {
        // Over a wire, the cursor shows which way the segment can be pulled.
        Qt::CursorShape shape = Qt::ArrowCursor;
        const QPointF gp = toGrid(mouse_);
        if (const NoteResize h = handleAt(mouse_); h.id) {
            shape = !h.y ? Qt::SizeHorCursor : !h.x ? Qt::SizeVerCursor : h.x == h.y ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
        } else if (const auto hit = itemAt(gp); hit && hit->type == ItemType::Note) {
            shape = Qt::SizeAllCursor;
        } else if (hit && hit->type == ItemType::Wire) {
            for (const auto& w : drawing().wires()) {
                if (w.id != hit->id) continue;
                shape = Qt::SizeAllCursor;
                bool onPoint = false;
                for (const auto& pt : w.points)
                    if (std::hypot(gp.x() - pt.x, gp.y() - pt.y) < 0.7) onPoint = true;
                if (!onPoint)
                    for (size_t k = 0; k + 1 < w.points.size(); ++k)
                        if (distToSegment(gp, qp(w.points[k]), qp(w.points[k + 1])) < 0.5)
                            shape = w.points[k].y == w.points[k + 1].y ? Qt::SizeVerCursor : Qt::SizeHorCursor;
            }
        }
        if (cursor().shape() != shape) setCursor(shape);
    }
    update();
}

void SchematicView::mouseReleaseEvent(QMouseEvent* e) {
    if (heldSensor_) {
        heldSensor_ = 0;
        return;
    }
    if (heldKeypad_) {
        const int id = heldKeypad_;
        heldKeypad_ = 0;
        if (simulating_) setInputValue(id, "keys", 0.0);
        return;
    }
    if (heldStick_) {
        // The spring takes the stick back to the centre, unless this
        // joystick was set to stay where it is left.
        const int id = heldStick_;
        heldStick_ = 0;
        const Part* part = drawing().part(id);
        if (simulating_ && part && part->component->parameter("release").value_or(0.0) == 0.0) moveJoystick(id, 50.0, 50.0);
        return;
    }
    if (heldButton_) {
        // Push button: momentary, opens when the mouse lets go.
        const int id = heldButton_;
        heldButton_ = 0;
        if (simulating_) operateInput(id, 0);
        return;
    }
    if (e->button() == Qt::MiddleButton) {
        panning_ = false;
        setCursor(tool_ == Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    if (rubberBand_) {
        rubberBand_ = false;
        const QRectF r = QRectF(toGrid(bandStart_), toGrid(e->position())).normalized();
        auto items = itemsIn(r);
        if (e->modifiers() & Qt::ShiftModifier) items.insert(selection_.begin(), selection_.end());
        setSelection(items);
        return;
    }
    if (tool_ == Tool::Box && boxStart_) {
        cursor_ = gridUnder(e->position());
        if (cursor_.x != boxStart_->x && cursor_.y != boxStart_->y) finishBox();
        return;
    }
    if (noteResize_.id) {
        const NoteResize r = noteResize_;
        const GridPoint d = dragDelta_;
        noteResize_ = {};
        dragDelta_ = {};
        changeNote(r.id, [&](Note& n) { n = resized(n, r.x, r.y, d); });
        update();
        return;
    }
    if (wireDrag_.wire) {
        commitWireDrag();
        return;
    }
    if (tool_ == Tool::Select && dragging_) {
        const bool moved = dragDelta_ != GridPoint{};
        commitMove();
        // A click (no drag) on a logic switch flips it.
        if (!moved && pressedSwitch_) operateInput(pressedSwitch_, 0);
    }
    pressedSwitch_ = 0;
}

bool SchematicView::renameLabel(int id, const QString& name) {
    const QString text = name.trimmed();
    if (simulating_ || text.isEmpty()) return false;
    for (const auto& l : drawing().labels()) {
        if (l.id != id) continue;
        const QString old = QString::fromStdString(l.text);
        if (old == text) return false;
        return doc_->edit(tr("Renomear %1 para %2").arg(old, text), [&](Schematic& s) {
            s.label(id)->text = text.toStdString();
            return true;
        });
    }
    return false;
}

void SchematicView::askLabelName(int id) {
    for (const auto& l : drawing().labels()) {
        if (l.id != id) continue;
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Rótulo de nó"), tr("Nome do nó (ex.: Vout):"),
                                                   QLineEdit::Normal, QString::fromStdString(l.text), &ok);
        if (ok) renameLabel(id, name);
        return;
    }
}

void SchematicView::mouseDoubleClickEvent(QMouseEvent* e) {
    if (tool_ == Tool::Wire && !wirePoints_.empty()) {
        mouse_ = e->position();
        cursor_ = snapped(mouse_, &hoverPin_);
        finishWire();
        return;
    }
    // Double click on a probe tag or an instrument opens its window.
    const QPointF g = toGrid(e->position());
    const Schematic& s = drawing();
    for (const auto& pr : s.probes())
        if (std::hypot(g.x() - pr.pos.x, g.y() - pr.pos.y) < 1.2) {
            emit instrumentActivated({ItemType::Probe, pr.id});
            return;
        }
    // The probe tags sit up and right of the point: accept a click there too.
    const QPointF px = e->position();
    for (const auto& pr : s.probes()) {
        const QPointF a = toScreen(pr.pos);
        if (QRectF(a + QPointF(10, -44), QSizeF(170, 70)).contains(px)) {
            emit instrumentActivated({ItemType::Probe, pr.id});
            return;
        }
    }
    if (const auto hit = itemAt(g); hit && (hit->type == ItemType::Part || hit->type == ItemType::Label || hit->type == ItemType::Note)) {
        if (hit->type == ItemType::Note) {
            dragging_ = false;
            noteResize_ = {};
            if (!simulating_) askNoteText(hit->id);
            return;
        }
        if (hit->type == ItemType::Label && !simulating_) {
            // The dialog takes the release of the button: no move is going on.
            dragging_ = false;
            askLabelName(hit->id);
            return;
        }
        emit instrumentActivated(*hit);
        return;
    }
    if (const DrawingSheet& sheet = s.sheet(); sheet.shown && !simulating_ && onGrid(sheet, sheet.titleBlock()).contains(g)) {
        // The dialog takes the release of the button.
        rubberBand_ = false;
        emit sheetRequested();
    }
}

void SchematicView::setPlotPicking(bool on) {
    if (plotPicking_ == on) return;
    plotPicking_ = on;
    if (!simulating_) setCursor(on ? Qt::CrossCursor : (tool_ == Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor));
    refreshHint();
}

void SchematicView::wheelEvent(QWheelEvent* e) {
    if (simulating_) {
        const auto hit = itemAt(toGrid(e->position()));
        const Part* part = hit && hit->type == ItemType::Part ? drawing().part(hit->id) : nullptr;
        if (part && hasSliders(part->component->kindId())) {
            // One unit at a time, on the slider under the mouse.
            mouse_ = e->position();
            const double y = inSymbol(*part).y();
            const auto sliders = symbolSliders(part->component->kindId());
            const SymbolSlider* nearest = nullptr;
            for (const auto& slider : sliders)
                if (!nearest || std::abs(slider.y - y) < std::abs(nearest->y - y)) nearest = &slider;
            if (nearest) {
                const double now = part->component->parameter(nearest->key).value_or(0.0);
                setInputValue(part->id, nearest->key, nearest->step(now, e->angleDelta().y() > 0));
            }
            return;
        }
        if (part && part->component->kindId() == "potentiometer") {
            operateInput(part->id, e->angleDelta().y() > 0 ? 5.0 : -5.0);
            return;
        }
    }
    const double factor = std::pow(1.0015, e->angleDelta().y());
    const double newZoom = std::clamp(zoom_ * factor, drawing().sheet().shown ? kMinZoom : 0.2, 5.0);
    const QPointF p = e->position();
    const QPointF g = toGrid(p);
    zoom_ = newZoom;
    fitted_ = false;
    offset_ = p - g * kGrid * zoom_;
    update();
}

void SchematicView::keyPressEvent(QKeyEvent* e) {
    if (simulating_) {
        if (e->key() == Qt::Key_Escape) setTool(Tool::Select);
        else if (e->key() == Qt::Key_P && e->modifiers() == Qt::NoModifier) setTool(Tool::VoltageProbe);
        else if (e->key() == Qt::Key_I && e->modifiers() == Qt::NoModifier) setTool(Tool::CurrentProbe);
        else if (e->key() == Qt::Key_F && e->modifiers() == Qt::NoModifier) fitToView();
        else QWidget::keyPressEvent(e);
        return;
    }
    switch (e->key()) {
    case Qt::Key_Escape: cancel(); return;
    case Qt::Key_Space:
        if (tool_ == Tool::Wire) {
            horizontalFirst_ = !horizontalFirst_;
            update();
        }
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (tool_ == Tool::Wire && !wirePoints_.empty()) finishWire();
        return;
    default: break;
    }
    // Fallback when the shortcut system did not see the key (e.g. tests).
    if (e->modifiers() == Qt::NoModifier || e->modifiers() == Qt::KeypadModifier) {
        const std::pair<int, Command> keys[] = {
            {Qt::Key_W, Command::Wire},  {Qt::Key_M, Command::Move},  {Qt::Key_R, Command::Rotate},
            {Qt::Key_X, Command::Mirror}, {Qt::Key_Delete, Command::Delete}, {Qt::Key_F, Command::Fit},
            {Qt::Key_P, Command::VoltageProbe}, {Qt::Key_I, Command::CurrentProbe},
            {Qt::Key_L, Command::Label}, {Qt::Key_Q, Command::Box}, {Qt::Key_T, Command::Text}, {Qt::Key_A, Command::AddComponent}};
        for (const auto& [k, c] : keys)
            if (e->key() == k) { actions_[c]->trigger(); return; }
    }
    if (e->modifiers() & Qt::ControlModifier) {
        const bool shift = e->modifiers() & Qt::ShiftModifier;
        switch (e->key()) {
        case Qt::Key_Z: actions_[shift ? Command::Redo : Command::Undo]->trigger(); return;
        case Qt::Key_Y: actions_[Command::Redo]->trigger(); return;
        case Qt::Key_C: actions_[Command::Copy]->trigger(); return;
        case Qt::Key_V: actions_[Command::Paste]->trigger(); return;
        case Qt::Key_A: actions_[Command::SelectAll]->trigger(); return;
        default: break;
        }
    }
    QWidget::keyPressEvent(e);
}

void SchematicView::setDisplays(std::map<int, DisplayFrame> frames) {
    if (frames.empty() && displays_.empty()) return;
    displays_ = std::move(frames);
    update();
}

void SchematicView::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
}

// --- painting ---------------------------------------------------------------

void SchematicView::paintGrid(QPainter& p) {
    p.fillRect(rect(), kBackground());
    if (drawing().sheet().shown) paintPage(p);
    const double step = kGrid * zoom_;
    int every = 1;
    while (step * every < 8) every *= 2;
    const QPointF g0 = toGrid(QPointF(0, 0));
    const QPointF g1 = toGrid(QPointF(width(), height()));
    p.setPen(QPen(kDots(), std::max(1.0, zoom_ * 1.3)));
    for (int x = int(std::floor(g0.x() / every)) * every; x <= g1.x(); x += every)
        for (int y = int(std::floor(g0.y() / every)) * every; y <= g1.y(); y += every)
            p.drawPoint(toScreen({x, y}));
    if (drawing().sheet().shown) paintSheet(p);
}

void SchematicView::paintPage(QPainter& p) {
    const DrawingSheet& sheet = drawing().sheet();
    const double u = kGrid * zoom_;
    const QRectF page = pageRect(sheet);
    const QRectF r(offset_ + page.topLeft() * u, page.size() * u);
    p.fillRect(rect(), themed(0x1a2130));
    p.fillRect(r, kBackground());
    p.setPen(QPen(themed(0x3a4455), 1));
    p.drawRect(r);
}

void SchematicView::paintSheet(QPainter& p) {
    const DrawingSheet& sheet = drawing().sheet();
    const QPointF corner = toScreen({sheet.x, sheet.y});
    SheetPainter::paint(p, sheet, corner, kGrid * zoom_ / sheet.step);
    if (outside_.isEmpty()) return;
    QFont f = font();
    f.setPixelSize(12);
    p.setFont(f);
    p.setPen(kWarning());
    const QString names = outside_.size() > 6 ? outside_.mid(0, 6).join(QStringLiteral(", ")) + QStringLiteral("…") : outside_.join(QStringLiteral(", "));
    p.drawText(QPointF(corner.x(), std::max(corner.y() - 8, 16.0)), tr("Fora da moldura da folha: %1. Mova para dentro ou escolha um papel maior.").arg(names));
}

void SchematicView::paintPart(QPainter& p, const Part& part, const QColor& color, bool ghost) {
    const double u = kGrid * zoom_;
    p.save();
    p.translate(toScreen(part.placement.pos));
    p.rotate(90.0 * part.placement.rotation);
    if (part.placement.mirrored) p.scale(-1, 1);
    QColor c = color;
    if (ghost) c.setAlpha(140);
    p.setPen(QPen(c, std::max(1.5 * shrink(), 2.0 * zoom_), ghost ? Qt::DashLine : Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const auto light = ledColours_.find(part.id);
    const auto shown = ghost ? displays_.end() : displays_.find(part.id);
    SymbolPainter::draw(p, part.component->kindId(), u, part.component.get(), !ghost && litLeds_.count(part.id),
                        light != ledColours_.end() ? light->second : QColor(), shown != displays_.end() ? &shown->second : nullptr);
    p.restore();

    // Reference and value, never rotated.
    if (part.component->isGround()) return;
    const QRectF box = partBox(part);
    QFont f(QStringLiteral("monospace"));
    f.setPixelSize(std::max({1, int(9 * shrink()), int(11 * zoom_)}));
    p.setFont(f);
    p.setPen(ghost ? themed(0x9aa4b5) : kText());
    if (part.component->kindId() == "vterm") {
        // A power terminal shows only its voltage ("+5V"), at the end of the stem.
        const QPointF end = toScreen(part.placement.toWorld({0, -2}));
        const int rot = part.placement.rotation % 4;
        QRectF r(end.x() - 60, end.y() - 1.2 * f.pixelSize() - 2, 120, 1.2 * f.pixelSize());
        int align = Qt::AlignHCenter | Qt::AlignBottom;
        if (rot == 2) { r.moveTop(end.y() + 2); align = Qt::AlignHCenter | Qt::AlignTop; }
        if (rot == 1) { r = QRectF(end.x() + 4, end.y() - f.pixelSize(), 120, 2 * f.pixelSize()); align = Qt::AlignLeft | Qt::AlignVCenter; }
        if (rot == 3) { r = QRectF(end.x() - 124, end.y() - f.pixelSize(), 120, 2 * f.pixelSize()); align = Qt::AlignRight | Qt::AlignVCenter; }
        p.drawText(r, align, UiText::valueText(*part.component));
        return;
    }
    if (part.component->kindId() == "vgen") return; // the voltage is inside the symbol
    const QString ref = QString::fromStdString(part.component->reference());
    const QString val = UiText::valueText(*part.component);
    if (isSegmentKind(part.component->kindId())) { // pins on both sides: the names go inside
        SymbolPainter::segmentNames(p, part.component->kindId(), u, toScreen(part.placement.pos), part.placement.rotation, ref, val);
        return;
    }
    const auto pins = drawing().pinPositions(part);
    const bool vertical = pins.size() == 2 && pins[0].x == pins[1].x;
    // Sources and meters put their name on the left (meters show their display on the right).
    const bool isSource = part.component->isInstrument() ||
                          (!part.component->isDigital() && part.component->kindId() != "inductor" &&
                           (part.component->kindId()[0] == 'v' || part.component->kindId()[0] == 'i'));
    if (!vertical) {
        QPointF top = toScreen({0, 0}) + QPointF(box.center().x(), box.top()) * u;
        // Box parts: the name goes above the pins on top.
        if (const BoxDefinition* d = part.component->boxDefinition(); d && part.placement.rotation == 0 &&
            std::any_of(d->pins.begin(), d->pins.end(), [](const BoxPinDef& bp) { return bp.side == 'T'; }))
            top.ry() -= 2.0 * u;
        // Displays with pins on top: the name goes under them, below any pin.
        if (isDisplayKind(part.component->kindId()) && part.placement.rotation % 2 == 0 && pins.front().x >= box.left()) {
            double bottom = box.bottom();
            for (const GridPoint& pin : pins) bottom = std::max(bottom, double(pin.y));
            p.drawText(QRectF(top.x() - 200, toScreen({0, 0}).y() + bottom * u + 4, 400, 2 * f.pixelSize()),
                       Qt::AlignHCenter | Qt::AlignTop, ref + QStringLiteral("  ") + val);
            return;
        }
        p.drawText(QRectF(top.x() - 150, top.y() - 2.2 * f.pixelSize() - 4, 300, 2 * f.pixelSize()),
                   Qt::AlignHCenter | Qt::AlignBottom, ref + QStringLiteral("  ") + val);
    } else if (isSource) {
        const QPointF left = toScreen({0, 0}) + QPointF(box.left(), box.center().y()) * u;
        p.drawText(QRectF(left.x() - 308, left.y() - 1.3 * f.pixelSize(), 300, 2.6 * f.pixelSize()),
                   Qt::AlignRight | Qt::AlignVCenter, ref + QLatin1Char('\n') + val);
    } else {
        const QPointF right = toScreen({0, 0}) + QPointF(box.right(), box.center().y()) * u;
        p.drawText(QRectF(right.x() + 8, right.y() - 1.3 * f.pixelSize(), 300, 2.6 * f.pixelSize()),
                   Qt::AlignLeft | Qt::AlignVCenter, ref + QLatin1Char('\n') + val);
    }
}

void SchematicView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    paintGrid(p);
    paintDrawing(p);
    paintOverlay(p);
}

void SchematicView::paintDrawing(QPainter& p) {
    // While dragging, paint a moved copy of the document.
    std::unique_ptr<Schematic> preview;
    const Schematic* s = &drawing();
    const Connectivity* con = &cache_;
    Connectivity previewCon;
    if (dragging_ && dragDelta_ != GridPoint{}) {
        preview = std::make_unique<Schematic>(*s);
        preview->move(selection_, dragDelta_);
        s = preview.get();
        previewCon = s->connectivity();
        con = &previewCon;
    } else if (wireDrag_.wire && dragDelta_ != GridPoint{}) {
        preview = std::make_unique<Schematic>(*s);
        if (applyWireDrag(*preview)) {
            s = preview.get();
            previewCon = s->connectivity();
            con = &previewCon;
        }
    } else if (noteResize_.id && dragDelta_ != GridPoint{}) {
        preview = std::make_unique<Schematic>(*s);
        if (Note* n = preview->note(noteResize_.id)) *n = resized(*n, noteResize_.x, noteResize_.y, dragDelta_);
        s = preview.get();
    }

    // Rectangles and texts, under the circuit.
    for (const auto& n : s->notes()) {
        const bool sel = selection_.count({ItemType::Note, n.id});
        NotePainter::paint(p, n, offset_, kGrid * zoom_, NotePainter::color(n.color), font());
        if (!sel) continue;
        const QRectF r = noteOnScreen(n);
        p.setPen(QPen(kSelected(), 1.2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(n.kind == Note::Kind::Text ? r.adjusted(-3, -3, 3, 3) : r);
        if (n.kind == Note::Kind::Text || selection_.size() != 1) continue;
        p.setPen(Qt::NoPen);
        p.setBrush(kSelected());
        for (int x : {-1, 0, 1})
            for (int y : {-1, 0, 1})
                if (x || y) p.drawRect(QRectF(r.center() + QPointF(x * r.width() / 2, y * r.height() / 2) - QPointF(4, 4), QSizeF(8, 8)));
        p.setBrush(Qt::NoBrush);
    }
    const double u = kGrid * zoom_;
    const double lw = std::max(1.5 * shrink(), 2.0 * zoom_);

    // Wires.
    for (const auto& w : s->wires()) {
        const bool sel = selection_.count({ItemType::Wire, w.id});
        p.setPen(QPen(sel ? kSelected() : kWire(), lw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath path(toScreen(w.points.front()));
        for (size_t k = 1; k < w.points.size(); ++k) path.lineTo(toScreen(w.points[k]));
        p.drawPath(path);
    }
    p.setBrush(kWire());
    p.setPen(Qt::NoPen);
    for (const auto& j : con->junctions) p.drawEllipse(toScreen(j), 3.5 * zoom_ + shrink(), 3.5 * zoom_ + shrink());
    p.setBrush(Qt::NoBrush);

    // Parts.
    for (const auto& part : s->parts()) {
        const bool sel = selection_.count({ItemType::Part, part.id});
        paintPart(p, part, sel ? kSelected() : burnt_.count(part.id) ? themed(0xff4d4d) : kSymbol());
        if (burnt_.count(part.id)) {
            // A red halo and a tag, like a part that burnt on the bench.
            const QRectF gb = partBox(part);
            const QRectF b = QRectF(toScreen({int(std::floor(gb.left())), int(std::floor(gb.top()))}),
                                    toScreen({int(std::ceil(gb.right())), int(std::ceil(gb.bottom()))})).normalized();
            p.setPen(QPen(themed(0xff4d4d, 160), 2, Qt::DashLine));
            p.setBrush(themed(0xff4d4d, 28));
            p.drawRoundedRect(b.adjusted(-6, -6, 6, 6), 6, 6);
            p.setBrush(Qt::NoBrush);
            QFont f = font();
            f.setPixelSize(std::max(9, int(10 * zoom_)));
            f.setBold(true);
            p.setFont(f);
            p.setPen(themed(0xff6b6b));
            p.drawText(QPointF(b.left() - 4, b.top() - 10), tr("passou do limite"));
        }
        if (sel) {
            const QRectF r(toScreen({0, 0}) + partBox(part).topLeft() * u - QPointF(6, 6),
                           toScreen({0, 0}) + partBox(part).bottomRight() * u + QPointF(6, 6));
            p.setPen(QPen(kWire(), 1.2, Qt::DashLine));
            p.drawRect(r);
            p.setPen(Qt::NoPen);
            p.setBrush(kWire());
            for (QPointF c : {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()})
                p.drawRect(QRectF(c - QPointF(4, 4), QSizeF(8, 8)));
            p.setBrush(Qt::NoBrush);
        }
    }

    // Meter displays (telas/Imagem 2): LCD under the symbol, framed with the
    // colour of the reading's status, and a short title under it.
    for (const auto& part : s->parts()) {
        if (printing_ || !part.component->isInstrument()) continue;
        MeterReading reading;
        reading.unit = part.component->typeId() == "voltmeter" ? 'V' : 'A';
        if (auto it = meters_.find(part.id); it != meters_.end()) reading = it->second;
        const QRectF box = partBox(part);
        const QPointF anchor = toScreen({0, 0}) + QPointF(box.center().x(), box.bottom()) * u;
        QFont lcdFont(QStringLiteral("monospace"));
        lcdFont.setBold(true);
        lcdFont.setPixelSize(std::max(11, int(15 * zoom_)));
        p.setFont(lcdFont);
        const QString text = UiText::meterDisplay(reading);
        const double w = std::max<double>(p.fontMetrics().horizontalAdvance(QStringLiteral("-0,000 mA")), 0) + 16;
        const double h = lcdFont.pixelSize() + 12;
        // Below a horizontal meter; to the right of a vertical one (its wires
        // run above and below).
        const auto pins = s->pinPositions(part);
        const bool vertical = pins.size() == 2 && pins[0].x == pins[1].x;
        const QPointF right = toScreen({0, 0}) + QPointF(box.right(), box.center().y()) * u;
        const QRectF lcd = vertical ? QRectF(right.x() + 10, right.y() - h / 2, w, h)
                                    : QRectF(anchor.x() - w / 2, anchor.y() + 8, w, h);
        p.setPen(QPen(reading.status == MeterStatus::NotRun ? themed(0x3a4455) : statusColor(reading.status), 2));
        p.setBrush(QColor(0xc9, 0xd9, 0xb0));
        p.drawRoundedRect(lcd, 4, 4);
        p.setBrush(Qt::NoBrush);
        p.setPen(QColor(0x14, 0x1c, 0x10));
        p.drawText(lcd.adjusted(6, 0, -8, 0), Qt::AlignRight | Qt::AlignVCenter, text);
        const QString title = UiText::meterTitle(reading);
        if (!title.isEmpty()) {
            QFont tf = font();
            tf.setPixelSize(12);
            p.setFont(tf);
            p.setPen(statusColor(reading.status));
            p.drawText(QRectF(lcd.center().x() - 160, lcd.bottom() + 2, 320, 18), Qt::AlignHCenter | Qt::AlignTop, title);
        }
    }

    // Motor readouts: speed or angle over the part, and the shaft position.
    for (const auto& part : s->parts()) {
        const QRectF box = partBox(part);
        if (auto a = partAngles_.find(part.id); a != partAngles_.end()) {
            // Needle from the centre, 0° pointing right, counter-clockwise.
            // DC motors turn around the body centre; servo and stepper
            // blocks have their shaft circle 1.3 units right of centre.
            const std::string kind = part.component->kindId();
            const bool block = kind == "servo" || kind == "stepper" || kind == "stepper-uni";
            QPointF centre = box.center();
            if (block) {
                const GridPoint pos = part.placement.pos;
                const GridPoint far = part.placement.toWorld({13, 0});
                centre = QPointF(pos.x + (far.x - pos.x) / 10.0, pos.y + (far.y - pos.y) / 10.0);
            }
            const QPointF c = toScreen({0, 0}) + centre * u;
            const double r = (block ? 1.2 : 0.35 * std::min(box.width(), box.height())) * u;
            const double rad = a->second * M_PI / 180.0;
            p.setPen(QPen(kOk(), std::max(2.0, 2.5 * zoom_), Qt::SolidLine, Qt::RoundCap));
            p.drawLine(c, c + QPointF(std::cos(rad) * r, -std::sin(rad) * r));
            p.setBrush(kOk());
            p.drawEllipse(c, 3, 3);
            p.setBrush(Qt::NoBrush);
        }
        if (auto t = partTexts_.find(part.id); t != partTexts_.end()) {
            QFont f(QStringLiteral("monospace"));
            f.setBold(true);
            f.setPixelSize(std::max(11, int(13 * zoom_)));
            p.setFont(f);
            const double w = p.fontMetrics().horizontalAdvance(t->second) + 14;
            const double h = f.pixelSize() + 8;
            const QPointF top = toScreen({0, 0}) + QPointF(box.center().x(), box.top()) * u;
            const QRectF r(top.x() - w / 2, top.y() - h - 30, w, h);
            p.setPen(QPen(kOk(), 1.5));
            p.setBrush(themed(0x102a1e, 230));
            p.drawRoundedRect(r, 5, 5);
            p.setBrush(Qt::NoBrush);
            p.drawText(r, Qt::AlignCenter, t->second);
        }
    }

    // Logic levels: a dot on each terminal, on top of the wires and symbols.
    if (!pinLevels_.empty()) {
        const double r = std::clamp(4.2 * zoom_, 3.0, 7.0);
        p.setPen(QPen(kBackground(), 1.2));
        for (const auto& part : s->parts()) {
            auto it = pinLevels_.lower_bound({part.id, 0});
            if (it == pinLevels_.end() || it->first.first != part.id) continue;
            const auto pins = s->pinPositions(part);
            for (; it != pinLevels_.end() && it->first.first == part.id; ++it) {
                if (it->first.second >= int(pins.size())) continue;
                p.setBrush(levelColor(it->second));
                p.drawEllipse(toScreen(pins[size_t(it->first.second)]), r, r);
            }
        }
        p.setBrush(Qt::NoBrush);
    }

    // Unconnected pins: hollow circle on each pin and one warning per part,
    // under its body.
    QFont small = font();
    small.setPixelSize(12);
    p.setFont(small);
    std::map<int, QStringList> loosePins;
    for (const auto& [partId, pin] : printing_ ? decltype(con->unconnectedPins){} : con->unconnectedPins) {
        const Part* part = s->part(partId);
        if (!part) continue;
        p.setPen(QPen(kWarning(), 1.5));
        p.drawEllipse(toScreen(s->pinPositions(*part)[pin]), 4, 4);
        if (!part->component->isGround())
            loosePins[partId] << QString::fromStdString(part->component->pins()[pin].name);
    }
    // The pins of a display that may stay open can be wired too: show them.
    for (const auto& part : s->parts()) {
        if (printing_ || simulating_ || !isDisplayKind(part.component->kindId())) continue;
        const auto at = s->pinPositions(part);
        for (size_t i = 0; i < at.size(); ++i) {
            const auto g = con->pinGroup.find({part.id, int(i)});
            if (!part.component->pins()[i].optional || g == con->pinGroup.end()) continue;
            const bool alone = std::none_of(con->pinGroup.begin(), con->pinGroup.end(), [&](const auto& other) { return other.first != g->first && other.second == g->second; }) &&
                               std::none_of(s->labels().begin(), s->labels().end(), [&](const auto& l) { return l.pos == at[i]; });
            if (!alone) continue;
            p.setPen(QPen(kWire(), 1.5));
            p.drawEllipse(toScreen(at[i]), 4, 4);
        }
    }
    for (const auto& [partId, names] : loosePins) {
        const Part* part = s->part(partId);
        const QRectF box = partBox(*part);
        const QPointF t = toScreen({0, 0}) + QPointF(box.left(), box.bottom()) * u + QPointF(8, 22);
        QPainterPath tri;
        tri.moveTo(t + QPointF(0, -8));
        tri.lineTo(t + QPointF(8, 6));
        tri.lineTo(t + QPointF(-8, 6));
        tri.closeSubpath();
        p.setPen(QPen(kWarning(), 1.5));
        p.drawPath(tri);
        p.drawText(t + QPointF(-1.5, 4), QStringLiteral("!"));
        const QString ref = QString::fromStdString(part->component->reference());
        const QString text = names.size() == 1
                                 ? tr("%1 · pino %2 sem ligação").arg(ref, names.front())
                                 : tr("%1 · pinos %2 sem ligação").arg(ref, names.join(tr(" e ")));
        p.drawText(t + QPointF(14, 5), text);
    }

    // Net labels.
    for (const auto& l : s->labels()) {
        paintLabel(p, l, selection_.count({ItemType::Label, l.id}) ? kSelected() : kOk());
    }

    // Probes.
    int channel = 0;
    for (const auto& pr : s->probes()) {
        if (!isScopeChannel(pr.kind)) {
            // Multimeter leads: red "DMM +" and black (white outline) "DMM −".
            const bool red = pr.kind == ProbeKind::DmmPlus;
            const bool sel = selection_.count({ItemType::Probe, pr.id});
            const QColor color = red ? themed(0xf05a5a) : themed(0xe8e8e8);
            const QPointF a = toScreen(pr.pos);
            const QString text = red ? tr("DMM +") : tr("DMM −");
            const QRectF box(a + QPointF(18, red ? -34 : 10), QSizeF(p.fontMetrics().horizontalAdvance(text) + 18, 22));
            p.setPen(QPen(sel ? kSelected() : color, 1.5));
            p.drawLine(a, QPointF(box.left(), box.center().y()));
            p.setBrush(themed(0x141924));
            p.drawRoundedRect(box, 4, 4);
            p.setBrush(red ? color : themed(0x202020));
            p.drawEllipse(a, 5, 5);
            p.setBrush(Qt::NoBrush);
            p.setPen(color);
            p.drawText(box, Qt::AlignCenter, text);
            continue;
        }
        const QColor color = channelColor(channel);
        const bool sel = selection_.count({ItemType::Probe, pr.id});
        const QPointF a = toScreen(pr.pos);
        QString text = pr.kind == ProbeKind::Voltage
                           ? tr("CH%1 · V").arg(channel + 1)
                           : tr("CH%1 · I(%2)").arg(channel + 1).arg(QString::fromStdString(pr.partReference));
        if (readings_.contains(pr.id)) text += QStringLiteral(" = ") + readings_.value(pr.id);
        const QRectF box(a + QPointF(18, -40), QSizeF(p.fontMetrics().horizontalAdvance(text) + 16, 22));
        p.setPen(QPen(sel ? kSelected() : color, 1.5));
        p.drawLine(a, box.bottomLeft() + QPointF(6, 0));
        p.setBrush(themed(0x141924));
        p.drawRoundedRect(box, 4, 4);
        p.setBrush(color);
        if (pr.kind == ProbeKind::Voltage) p.drawEllipse(a, 5, 5);
        else p.drawRect(QRectF(a - QPointF(6, 6), QSizeF(12, 12)));
        p.setBrush(Qt::NoBrush);
        p.setPen(color);
        p.drawText(box, Qt::AlignCenter, text);
        ++channel;
    }
}

void SchematicView::paintOverlay(QPainter& p) {
    const double lw = std::max(1.5, 2.0 * zoom_);
    // Wire tool: a crosshair across the whole canvas, to line up with the
    // pin or wire to reach.
    if (tool_ == Tool::Wire && !simulating_ && underMouse()) {
        const QPointF c = toScreen(cursor_);
        p.setPen(QPen(themed(0x7fa8f5, 110), 1, Qt::DashLine));
        p.drawLine(QPointF(0, c.y()), QPointF(width(), c.y()));
        p.drawLine(QPointF(c.x(), 0), QPointF(c.x(), height()));
    }
    // Wire being drawn.
    if (tool_ == Tool::Wire && !wirePoints_.empty()) {
        const auto route = wireRoute();
        p.setPen(QPen(kSelected(), lw, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath path(toScreen(route.front()));
        for (size_t k = 1; k < route.size(); ++k) path.lineTo(toScreen(route[k]));
        p.drawPath(path);
        p.setBrush(kSelected());
        p.drawEllipse(toScreen(route.front()), 3, 3);
        p.setBrush(Qt::NoBrush);
    }
    if (ghost_) paintPart(p, *ghost_, kOk(), true);
    if (boxStart_) {
        const Note n = boxBetween(*boxStart_, cursor_);
        NotePainter::paint(p, n, offset_, kGrid * zoom_, kSelected(), font());
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        p.setPen(kText());
        p.drawText(QRectF(noteOnScreen(n).bottomRight() + QPointF(8, 4), QSizeF(300, 40)), Qt::AlignLeft | Qt::AlignTop, UiText::noteSize(n.width, n.height, drawing().sheet()));
    }

    // The label about to be placed: where it goes and how it is turned.
    if (tool_ == Tool::Label && !simulating_ && underMouse() && !labelForTool() && drawing().groupAt(cache_, cursor_)) {
        p.setOpacity(0.6);
        paintLabel(p, NetLabel{0, cursor_, tr("nome").toStdString(), labelDirection(cursor_)}, kOk());
        p.setOpacity(1.0);
    }

    // Magnet feedback: the pin under the cursor and its name.
    if (hoverPin_ && (!simulating_ || probeTool(tool_)) && (tool_ == Tool::Wire || tool_ == Tool::Select || tool_ == Tool::VoltageProbe ||
                      tool_ == Tool::CurrentProbe || tool_ == Tool::DmmPlus || tool_ == Tool::DmmMinus)) {
        const QPointF c = toScreen(hoverPin_->pos);
        p.setPen(QPen(kOk(), 2));
        p.drawEllipse(c, 8, 8);
        QString text = describePin(*hoverPin_);
        if (tool_ == Tool::Wire && !wirePoints_.empty()) text += tr(": soltar liga");
        const QRectF box(c + QPointF(30, -14), QSizeF(p.fontMetrics().horizontalAdvance(text) + 20, 24));
        p.setBrush(themed(0x102a1e));
        p.drawRoundedRect(box, 4, 4);
        p.setBrush(Qt::NoBrush);
        p.setPen(kOk());
        p.drawText(box, Qt::AlignCenter, text);
    }

    if (rubberBand_) {
        p.setPen(QPen(kWire(), 1, Qt::DashLine));
        p.setBrush(themed(0x5b8def, 30));
        p.drawRect(QRectF(bandStart_, mouse_).normalized());
        p.setBrush(Qt::NoBrush);
    }

    // What the dots on the terminals mean.
    if (!pinLevels_.empty()) {
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        const std::pair<Logic, QString> items[] = {
            {Logic::Low, tr("0 (desligado)")}, {Logic::High, tr("1 (ligado)")}, {Logic::HighZ, tr("solto ou em conflito")}};
        double w = 12;
        for (const auto& [level, text] : items) w += p.fontMetrics().horizontalAdvance(text) + 28;
        const QRectF box(8, height() - 32, w, 24);
        p.setPen(QPen(themed(0x2a3344), 1));
        p.setBrush(themed(0x141924, 230));
        p.drawRoundedRect(box, 12, 12);
        double x = box.left() + 14;
        for (const auto& [level, text] : items) {
            p.setPen(Qt::NoPen);
            p.setBrush(levelColor(level));
            p.drawEllipse(QPointF(x, box.center().y()), 4.5, 4.5);
            p.setPen(kText());
            const double tw = p.fontMetrics().horizontalAdvance(text);
            p.drawText(QRectF(x + 9, box.top(), tw + 4, box.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
            x += tw + 28;
        }
        p.setBrush(Qt::NoBrush);
    }

    // The tool hints go to the status bar; on the canvas only a small banner
    // says that the drawing is locked while simulating.
    if (simulating_ || !notice_.isEmpty()) {
        const QString text = !notice_.isEmpty() ? notice_ : tr("Simulando · clique nas entradas · P/I põem pontas de prova · Parar para editar");
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        // A long notice takes more lines.
        const int flags = Qt::AlignCenter | Qt::TextWordWrap;
        const QRect area = p.fontMetrics().boundingRect(QRect(0, 0, std::max(200, std::min(720, width() - 140)), 400), flags, text);
        const QRectF box((width() - area.width() - 24) / 2.0, 8, area.width() + 24, area.height() + 9);
        QColor color = themed(0x2fd27a), back = themed(0x102a1e, 230);
        if (noticeIsProblem()) {
            color = themed(0xf2a03d);
            back = themed(0x33220c, 240);
        }
        QColor border = color;
        border.setAlpha(160);
        p.setPen(QPen(border, 1));
        p.setBrush(back);
        p.drawRoundedRect(box, 12, 12);
        p.setPen(color);
        p.drawText(box, flags, text);
    }
}

bool SchematicView::probeTool(Tool t) {
    return t == Tool::VoltageProbe || t == Tool::CurrentProbe || t == Tool::DmmPlus || t == Tool::DmmMinus;
}

bool SchematicView::probeCommand(Command c) {
    return c == Command::Select || c == Command::VoltageProbe || c == Command::CurrentProbe || c == Command::DmmPlus ||
           c == Command::DmmMinus;
}

// Probes can be placed while the simulation runs. Then the change is live:
// the window keeps the probes when Parar puts the inputs back.
bool SchematicView::editOrLive(const QString& text, const std::function<bool(Schematic&)>& fn) {
    if (!simulating_) return doc_->edit(text, fn);
    const bool ok = doc_->applyLive(fn);
    if (ok) emit probesChanged();
    return ok;
}

bool SchematicView::isInput(const Part& p) {
    const std::string k = p.component->kindId();
    return k == "lswitch" || k == "potentiometer" || k == "switch" || k == "button" || k == "spdt" || k == "joystick" || isKeypadKind(k) || hasSliders(k);
}

void SchematicView::pressJoystick(const Part& part) {
    const QPointF at = inSymbol(part);
    using J = JoystickShape;
    if (std::abs(at.x() - J::buttonX) <= J::buttonW && std::abs(at.y() - J::buttonY) <= J::buttonH) {
        operateInput(part.id, 0);
        heldButton_ = part.id; // released with the mouse
    } else if (std::abs(at.x() - J::stickX) <= J::area && std::abs(at.y() - J::stickY) <= J::area) {
        heldStick_ = part.id;
        dragStick();
    }
}

QPointF SchematicView::inSymbol(const Part& part) const {
    const QPointF g = toGrid(mouse_);
    QTransform t;
    t.rotate(90.0 * part.placement.rotation);
    if (part.placement.mirrored) t.scale(-1, 1);
    return t.inverted().map(QPointF(g.x() - part.placement.pos.x, g.y() - part.placement.pos.y));
}

void SchematicView::dragValue() {
    const Part* part = drawing().part(heldSensor_);
    if (!part || !simulating_) {
        heldSensor_ = 0;
        return;
    }
    for (const auto& slider : symbolSliders(part->component->kindId()))
        if (slider.key == heldValue_) {
            setInputValue(heldSensor_, slider.key, slider.valueAt(inSymbol(*part).x()));
        }
}

void SchematicView::setInputValue(int partId, const std::string& key, double value) {
    const Part* part = drawing().part(partId);
    if (!part || part->component->parameter(key) == value) return;
    const auto fn = [&](Schematic& s) { return s.part(partId)->component->setParameter(key, value); };
    if (simulating_) doc_->applyLive(fn);
    else doc_->edit(tr("%1 de %2: %3").arg(UiText::parameterName(key), QString::fromStdString(part->component->reference()),
                                           UiText::sensorValue(key, value)), fn);
    emit inputChanged();
}

void SchematicView::dragStick() {
    const Part* part = drawing().part(heldStick_);
    if (!part || !simulating_) {
        heldStick_ = 0;
        return;
    }
    QTransform t;
    t.rotate(90.0 * part->placement.rotation);
    if (part->placement.mirrored) t.scale(-1, 1);
    using J = JoystickShape;
    const QPointF centre = t.map(QPointF(J::stickX, J::stickY));
    const QPointF g = toGrid(mouse_);
    const double dx = g.x() - part->placement.pos.x - centre.x(), dy = g.y() - part->placement.pos.y - centre.y();
    const auto percent = [](double v) { return std::round(std::clamp(50.0 + 50.0 * v / J::travel, 0.0, 100.0)); };
    moveJoystick(heldStick_, percent(dx), percent(-dy));
}

void SchematicView::moveJoystick(int partId, double x, double y) {
    const Part* part = drawing().part(partId);
    if (!part || part->component->kindId() != "joystick") return;
    x = std::clamp(x, 0.0, 100.0);
    y = std::clamp(y, 0.0, 100.0);
    if (part->component->parameter("x") == x && part->component->parameter("y") == y) return;
    const auto fn = [&](Schematic& s) {
        Component& c = *s.part(partId)->component;
        return c.setParameter("x", x) && c.setParameter("y", y);
    };
    if (simulating_) doc_->applyLive(fn);
    else doc_->edit(tr("%1 em X %2%, Y %3%").arg(QString::fromStdString(part->component->reference())).arg(x).arg(y), fn);
    emit inputChanged();
}

void SchematicView::operateInput(int partId, double step) {
    const Part* part = drawing().part(partId);
    if (!part || !isInput(*part) || isKeypadKind(part->component->kindId()) || hasSliders(part->component->kindId())) return;
    const Component& c = *part->component;
    const QString ref = QString::fromStdString(c.reference());
    // During the simulation the change is live (no undo step); Parar puts
    // every input back as it was before Rodar.
    auto change = [this](const QString& text, const std::function<bool(Schematic&)>& fn) {
        return simulating_ ? doc_->applyLive(fn) : doc_->edit(text, fn);
    };
    if (c.kindId() == "lswitch" || c.kindId() == "switch" || c.kindId() == "button" || c.kindId() == "spdt" || c.kindId() == "joystick") {
        const double next = c.parameter("state").value_or(1.0) == 1.0 ? 0.0 : 1.0;
        const QString what = c.kindId() == "lswitch" ? QString::number(int(next))
                             : c.kindId() == "spdt"  ? (next == 1.0 ? tr("em B") : tr("em A"))
                             : c.kindId() == "joystick" ? (next == 1.0 ? tr("apertado") : tr("solto"))
                                                     : (next == 1.0 ? tr("fechada") : tr("aberta"));
        change(tr("Chave %1 %2").arg(ref, what), [&](Schematic& s) {
            return s.part(partId)->component->setParameter("state", next);
        });
    } else {
        const double now = c.parameter("position").value_or(50.0);
        const double next = std::clamp(now + step, 0.0, 100.0);
        if (next == now) return;
        change(tr("%1 em %2%").arg(ref).arg(next), [&](Schematic& s) {
            return s.part(partId)->component->setParameter("position", next);
        });
    }
    emit inputChanged();
}

void SchematicView::setSimulating(bool on) {
    if (simulating_ == on) return;
    if (on) {
        cancel();
        setTool(Tool::Select);
        setSelection({});
    }
    simulating_ = on;
    heldStick_ = 0;
    for (auto it = actions_.begin(); it != actions_.end(); ++it)
        if (it.key() != Command::Fit && it.key() != Command::GridSnap && !probeCommand(it.key()))
            it.value()->setEnabled(!on);
    if (!on) {
        // The undo stack decides again whether Undo/Redo can be used.
        actions_[Command::Undo]->setEnabled(doc_->undoStack()->canUndo());
        actions_[Command::Redo]->setEnabled(doc_->undoStack()->canRedo());
    }
    setCursor(on ? Qt::PointingHandCursor : Qt::ArrowCursor);
    refreshHint();
    update();
}

void SchematicView::setPartReadouts(std::map<int, QString> texts, std::map<int, double> angles) {
    partTexts_ = std::move(texts);
    partAngles_ = std::move(angles);
    update();
}

void SchematicView::setBurntParts(std::map<int, QString> parts) {
    burnt_ = std::move(parts);
    update();
}

void SchematicView::setMeterReadings(std::map<int, MeterReading> readings) {
    meters_ = std::move(readings);
    update();
}

QColor SchematicView::statusColor(MeterStatus s) {
    switch (s) {
    case MeterStatus::Ok: return themed(0x2fd27a);
    case MeterStatus::Warning: return themed(0xf2c94c);
    case MeterStatus::Error: return themed(0xff5c5c);
    case MeterStatus::Info: return themed(0x5b8def);
    case MeterStatus::NotRun: break;
    }
    return themed(0x9aa4b5);
}

bool SchematicView::event(QEvent* e) {
    if (e->type() == QEvent::ToolTip) {
        auto* help = static_cast<QHelpEvent*>(e);
        const auto hit = itemAt(toGrid(help->pos()));
        if (hit && hit->type == ItemType::Part)
            if (auto it = burnt_.find(hit->id); it != burnt_.end()) {
                QToolTip::showText(help->globalPos(), it->second, this);
                return true;
            }
        if (hit && hit->type == ItemType::Part)
            if (auto it = meters_.find(hit->id); it != meters_.end()) {
                const QString msg = UiText::meterMessage(it->second);
                if (!msg.isEmpty()) {
                    QToolTip::showText(help->globalPos(), msg, this);
                    return true;
                }
            }
        QToolTip::hideText();
        e->ignore();
        return true;
    }
    return QWidget::event(e);
}

} // namespace simc::ui

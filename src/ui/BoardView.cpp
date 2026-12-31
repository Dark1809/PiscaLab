// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "BoardView.h"

#include "BoardText.h"
#include "EditorDocument.h"
#include "Theme.h"

#include "simc/pcb/BoardShape.h"
#include "simc/pcb/BoardSync.h"
#include "simc/pcb/CopperFill.h"
#include "simc/pcb/Gerber.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace simc::ui {

using namespace pcb;

namespace {

QPointF at(Pt p) { return {double(p.x), double(p.y)}; }
QRectF rect(const Box& b) { return {double(b.x0), double(b.y0), double(b.width()), double(b.height())}; }

QPolygonF polygon(const std::vector<Pt>& pts) {
    QPolygonF p;
    p.reserve(int(pts.size()));
    for (Pt q : pts) p << at(q);
    return p;
}

QPainterPath path(const FillArea::Island& i) {
    QPainterPath out;
    out.setFillRule(Qt::OddEvenFill);
    out.addPolygon(polygon(i.outer));
    out.closeSubpath();
    for (const auto& h : i.holes) {
        out.addPolygon(polygon(h));
        out.closeSubpath();
    }
    return out;
}

void drawShape(QPainter& p, const Shape& s, const QColor& c) {
    if (s.kind == Shape::Kind::Rect) {
        p.fillRect(QRectF(at(s.a), at(s.b)), c);
    } else if (s.a == s.b) {
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(at(s.a), s.r, s.r);
    } else {
        p.setPen(QPen(c, s.r * 2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(at(s.a), at(s.b));
    }
}

QColor copperColor(Side s) { return themed(s == Side::Top ? 0xe2574c : 0x3f86f0); }

} // namespace

BoardView::BoardView(EditorDocument* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(240, 200);
    connect(doc_, &EditorDocument::boardChanged, this, &BoardView::refresh);
    refresh();
}

void BoardView::setDocument(EditorDocument* doc) {
    if (doc == doc_) return;
    disconnect(doc_, nullptr, this, nullptr);
    doc_ = doc;
    connect(doc_, &EditorDocument::boardChanged, this, &BoardView::refresh);
    draw_.reset();
    moving_.reset();
    drag_ = Drag::None;
    net_.clear();
    spot_.reset();
    selection_.clear();
    refresh();
    fitToView();
    emit selectionChanged();
}

const Board& BoardView::shown() const { return moving_ ? *moving_ : doc_->board(); }

void BoardView::refresh() {
    std::set<BoardRef> still;
    for (const auto& r : selection_)
        if (doc_->board().contains(r)) still.insert(r);
    selection_ = still;
    if (!doc_->board().rules.hasCopper(side_)) side_ = otherSide(side_);
    recheck();
    update();
    emit selectionChanged();
    emit sideChanged();
}

void BoardView::recheck() {
    const Board& b = shown();
    copper_ = b.copper();
    if (moving_) {
        // While dragging, only what follows the mouse.
        fill_.clear();
        links_ = findLinks(b, copper_);
        return;
    }
    fill_ = computeFill(b, copper_);
    links_ = findLinks(b, copper_, fill_);
    issues_ = b.started ? checkBoard(b, copper_, links_) : std::vector<BoardIssue>{};
    emit checked();
}

// --- view -----------------------------------------------------------------

QPointF BoardView::toScreen(Pt p) const { return origin_ + QPointF(p.x * scale_, p.y * scale_); }

Pt BoardView::toBoard(QPointF p) const {
    const QPointF q = (p - origin_) / scale_;
    return {Coord(std::lround(q.x())), Coord(std::lround(q.y()))};
}

void BoardView::fitToView() {
    const Board& b = doc_->board();
    Box all = b.outline.united(b.partsBounds());
    for (const auto& f : b.figures) all = all.united(figureBox(f));
    all = all.grown(mm(3));
    const double foot = 12; // for the size, written below the board
    scale_ = std::min(width() / double(all.width()), (height() - foot) / double(all.height()));
    scale_ = std::clamp(scale_, 0.0008, 0.06);
    const Pt c = all.center();
    origin_ = QPointF(width() / 2.0, (height() - foot) / 2.0) - QPointF(c.x * scale_, c.y * scale_);
    fitted_ = true;
    update();
}

void BoardView::showSpot(Pt p) {
    spot_ = p;
    scale_ = std::max(scale_, 0.02);
    origin_ = QPointF(width() / 2.0, height() / 2.0) - QPointF(p.x * scale_, p.y * scale_);
    fitted_ = false;
    update();
}

void BoardView::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    if (fitted_) fitToView();
}

void BoardView::wheelEvent(QWheelEvent* e) {
    const double steps = e->angleDelta().y() / 120.0;
    if (steps == 0) return;
    const QPointF m = e->position();
    const QPointF board = (m - origin_) / scale_;
    scale_ = std::clamp(scale_ * std::pow(1.2, steps), 0.0005, 0.4);
    origin_ = m - board * scale_;
    fitted_ = false;
    update();
    e->accept();
}

void BoardView::setTool(Tool t) {
    if (t == tool_) return;
    draw_.reset();
    pen_.clear();
    stroke_.clear();
    penArc_ = false;
    ask_ = nullptr;
    askFrom_.reset();
    asks_ = Asks::Point;
    tool_ = t;
    if (t != Tool::Select) select({});
    updateCursor();
    update();
    emit toolChanged();
    if (t == Tool::Track) emit hint(tr("Clique num pino para começar a trilha. V põe uma via, Espaço muda o canto, Enter termina e Esc cancela."));
    if (t == Tool::Text) emit hint(tr("Clique onde o texto deve ficar."));
    corner_ = -1;
    if (t == Tool::Outline) emit hint(tr("Arraste um canto, ou a borda para criar outro. A bolinha no meio do lado faz a curva. Clique direito apaga, dois cliques pedem as medidas."));
    if (t == Tool::Pen) emit hint(tr("Clique para pôr cada canto, digite a medida e Enter, ou segure e risque à mão livre. Clique no primeiro ponto para fechar, ou Enter para deixar a linha aberta."));
    if (t == Tool::Ask) emit hint({}); // the command line tells
    if (t == Tool::Hole) emit hint(tr("Clique onde vai o furo do parafuso. Esc termina."));
}

void BoardView::setSide(Side s) {
    if (s == side_ || !doc_->board().rules.hasCopper(s)) return;
    side_ = s;
    visible_[int(s)] = true;
    update();
    emit sideChanged();
}

void BoardView::setGrid(Coord g) {
    grid_ = std::max(1, g);
    update();
}

void BoardView::setSideVisible(Side s, bool on) {
    visible_[int(s)] = on;
    update();
}

void BoardView::select(std::set<BoardRef> items) {
    if (items == selection_) return;
    selection_ = std::move(items);
    update();
    emit selectionChanged();
}

void BoardView::highlight(const std::string& net) {
    net_ = net;
    update();
}

void BoardView::updateCursor() {
    setCursor(drag_ == Drag::Pan ? Qt::ClosedHandCursor : tool_ == Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
}

// --- drawing ----------------------------------------------------------------

// A side too short on the screen has no handle: it would cover the corners.
static bool hasHandle(const std::vector<BoardCorner>& corners, int after, double scale) {
    return distance(corners[after].at, corners[(after + 1) % corners.size()].at) * scale > 36;
}

void BoardView::paintPart(QPainter& p, const Board& b, const BoardPart& part) const {
    const Footprint& f = footprintOf(part);
    const bool chosen = selection_.count({BoardItem::Part, part.id}) > 0;
    const Box yard = part.toBoard(f.courtyard);
    if (chosen) {
        p.setPen(QPen(themed(0x6aa3ff), 1.5 / scale_, Qt::DashLine));
        p.setBrush(themed(0x6aa3ff, 36));
        p.drawRect(simc::ui::rect(yard));
    }
    // Numbers and nets on the pads, once there is room to read them.
    for (const auto& c : b.padCopper(part)) {
        const Box box = c.shape.bounds();
        const double least = std::min(box.width(), box.height()) * scale_;
        if (least < 15 || !c.plated) continue;
        QFont font = p.font();
        const QString number = QString::fromStdString(f.pads[c.pad].number), net = QString::fromStdString(c.net.empty() ? "" : b.netName(c.net));
        font.setPixelSize(100);
        QFontMetricsF m(font);
        const double room = box.width() * 0.92, line = box.height() * (net.isEmpty() ? 0.6 : 0.36);
        p.setPen(QColor(255, 255, 255));
        auto write = [&](const QString& text, double middle) {
            if (text.isEmpty()) return;
            const double k = std::min(room / m.horizontalAdvance(text), line / m.height());
            p.save();
            p.translate(box.center().x, middle);
            p.scale(k, k);
            p.setFont(font);
            p.drawText(QRectF(-2000, -200, 4000, 400), Qt::AlignCenter, text);
            p.restore();
        };
        write(number, net.isEmpty() ? box.center().y : box.center().y - line * 0.55);
        write(net, box.center().y + line * 0.55);
    }
}

void BoardView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QWidget::rect(), themed(0x0b0f17));
    const Board& b = shown();
    p.translate(origin_);
    p.scale(scale_, scale_);

    // The bare board, with the grid on it.
    p.setPen(QPen(themed(0xf2c46d), 2.0 / scale_));
    p.setBrush(themed(0x10201b));
    p.setRenderHint(QPainter::Antialiasing);
    if (!b.bare) {
        if (b.corners.empty()) p.drawRect(simc::ui::rect(b.outline));
        else p.drawPolygon(polygon(boardEdge(b)), Qt::WindingFill);
    }
    double step = grid_;
    while (step * scale_ < 9) step *= 2;
    const Pt from = toBoard({0, 0}), to = toBoard({double(width()), double(height())});
    p.setPen(QPen(themed(0x2c3b46), 1.6 / scale_, Qt::SolidLine, Qt::RoundCap));
    QVector<QPointF> dots;
    for (double x = std::ceil(from.x / step) * step; x <= to.x; x += step)
        for (double y = std::ceil(from.y / step) * step; y <= to.y; y += step) dots << QPointF(x, y);
    p.drawPoints(dots.data(), int(dots.size()));

    auto shade = [&](QColor c, const std::string& net) {
        if (!net_.empty() && net != net_) c.setAlphaF(c.alphaF() * 0.3);
        else if (!net_.empty()) c = c.lighter(130);
        return c;
    };
    // The side in use goes over the other one.
    const Side order[2] = {otherSide(side_), side_};
    for (Side s : order) {
        if (!visible_[int(s)]) continue;
        QColor base = copperColor(s);
        if (s != side_) {
            // Dimmer, but not see-through: overlapping pieces would show.
            const QColor under = themed(0x10201b);
            auto mix = [](int x, int y) { return (x * 6 + y * 4) / 10; };
            base = QColor(mix(base.red(), under.red()), mix(base.green(), under.green()), mix(base.blue(), under.blue()));
        }
        for (const auto& a : fill_)
            if (a.side == s) {
                QColor c = shade(base, a.net);
                c.setAlphaF(c.alphaF() * 0.42);
                for (const auto& island : a.islands) p.fillPath(path(island), c);
            }
        const bool wires = !b.rules.hasCopper(s);
        for (const Track& t : b.tracks) {
            if (t.side != s) continue;
            const bool chosen = selection_.count({BoardItem::Track, t.id}) > 0;
            drawShape(p, t.shape(), chosen ? themed(0xffffff) : shade(wires ? themed(0xc9d1de) : base, t.net));
        }
        for (const Copper& c : copper_)
            if (c.kind == Copper::Kind::Pad && c.sides == maskOf(s)) drawShape(p, c.shape, shade(base, c.net));
    }
    const QColor joined = themed(0xb9923a), hole = themed(0x0b0f17);
    for (const Copper& c : copper_) {
        if (c.kind == Copper::Kind::Track || c.sides != kBothSides) continue;
        const bool via = c.kind == Copper::Kind::Via;
        const bool chosen = via && selection_.count({BoardItem::Via, c.id}) > 0;
        if (c.plated) drawShape(p, c.shape, chosen ? themed(0xffffff) : shade(via ? themed(0x9aa4b5) : joined, c.net));
        p.setPen(c.plated ? Qt::NoPen : QPen(themed(0x9aa4b5), 1.5 / scale_));
        p.setBrush(hole);
        p.drawPolygon(polygon(c.hole().polygon()));
    }
    for (Side s : order) {
        QColor ink = themed(0xe6eaf2);
        if (s == Side::Bottom) ink = themed(0xc08fe8);
        if (!visible_[int(s)] && !(s == Side::Top && b.rules.layers == 1)) continue;
        if (!net_.empty()) ink.setAlpha(110);
        for (const auto& l : silkLines(b, s)) {
            p.setPen(QPen(ink, l.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(polygon(l.points));
        }
    }
    for (const auto& t : b.texts)
        if (selection_.count({BoardItem::Text, t.id})) {
            p.setPen(QPen(themed(0x6aa3ff), 1.5 / scale_, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            const double w = t.height * 0.9 * std::max<std::size_t>(1, t.text.size()), h = t.height * 1.6;
            p.drawRect(t.rotation % 2 ? QRectF(t.pos.x - h / 2, t.pos.y - w / 2, h, w) : QRectF(t.pos.x - w / 2, t.pos.y - h / 2, w, h));
        }
    for (const auto& part : b.parts) paintPart(p, b, part);

    // Connections still to be made.
    for (const auto& m : links_.missing) {
        QColor c = themed(0xffd166, net_.empty() || m.net == net_ ? 220 : 60);
        p.setPen(QPen(c, (m.net == net_ && !net_.empty() ? 2.0 : 1.1) / scale_));
        p.drawLine(at(m.a), at(m.b));
    }

    if (draw_) {
        for (const auto& t : draw_->tracks) drawShape(p, t.shape(), copperColor(t.side).lighter(115));
        for (const auto& v : draw_->vias) {
            drawShape(p, Shape::dot(v.pos, v.size), themed(0xc9d1de));
            drawShape(p, Shape::dot(v.pos, v.drill), hole);
        }
        for (const auto& t : preview()) {
            const bool bad = collides(t.shape(), maskOf(t.side), draw_->net);
            QColor c = bad ? themed(0xff5b5b) : copperColor(t.side).lighter(130);
            c.setAlpha(210);
            drawShape(p, t.shape(), c);
            // The gap that has to stay free.
            p.setPen(QPen(bad ? themed(0xff5b5b) : themed(0x9aa4b5), 1 / scale_, Qt::DotLine));
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(polygon(t.shape().polygon(b.rules.clearance)));
        }
    }
    if (tool_ == Tool::Hole && underMouse()) {
        p.setPen(QPen(themed(0x9aa4b5), 1.5 / scale_));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(at(snap(cursor_)), 1600, 1600);
        p.drawEllipse(at(snap(cursor_)), 3000, 3000);
    }
    if (!moving_ && !drawsOutline())
        for (const auto& i : issues_) {
            if (i.code == BoardIssueCode::NotRouted || i.code == BoardIssueCode::NoConnector || i.code == BoardIssueCode::NoOutline || i.code == BoardIssueCode::LooseFigures) continue;
            const double r = 9 / scale_;
            p.setPen(QPen(i.serious ? themed(0xff5b5b) : themed(0xf2c46d), 2 / scale_));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(at(i.at), r, r);
        }
    if (spot_) {
        p.setPen(QPen(themed(0xffffff), 2 / scale_, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(at(*spot_), 22 / scale_, 22 / scale_);
    }
    paintFigures(p, b);
    if (tool_ == Tool::Outline && !b.bare) {
        const auto corners = cornersOf(b);
        QPolygonF sharp;
        for (const auto& c : corners) sharp << at(c.at);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(themed(0x6aa3ff), 1.0 / scale_, Qt::DashLine));
        p.drawPolygon(sharp);
        const OnEdge under = drag_ == Drag::None ? edgeSpot(lastScreen_) : OnEdge{};
        const double r = 5 / scale_;
        for (int i = 0; i < int(corners.size()); ++i) {
            if (!hasHandle(corners, i, scale_)) continue;
            const bool hot = under.middle && under.after == i;
            p.setPen(QPen(themed(0xf2c46d), 1.6 / scale_));
            p.setBrush(hot ? themed(0xf2c46d) : themed(0x10201b));
            p.drawEllipse(at(sideMiddle(corners, i)), 4.5 / scale_, 4.5 / scale_);
        }
        for (int i = 0; i < int(corners.size()); ++i) {
            const bool hot = i == under.corner || i == corner_;
            p.setPen(QPen(themed(0x6aa3ff), 1.6 / scale_));
            p.setBrush(hot ? themed(0x6aa3ff) : themed(0x10201b));
            p.drawRect(QRectF(at(corners[i].at) - QPointF(r, r), QSizeF(2 * r, 2 * r)));
        }
        if (under.corner < 0 && under.after >= 0 && !under.middle) {
            p.setPen(QPen(themed(0x6aa3ff), 1.6 / scale_));
            p.setBrush(themed(0x6aa3ff, 90));
            p.drawEllipse(at(under.at), r, r);
        }
    }
    if (tool_ == Tool::Pen) paintPen(p);
    if (tool_ == Tool::Ask) paintAsk(p);
    if (drag_ == Drag::Box && moved_) {
        p.setPen(QPen(themed(0x6aa3ff), 1.2 / scale_, Qt::DashLine));
        p.setBrush(themed(0x6aa3ff, 30));
        p.drawRect(QRectF(at(pressed_), at(cursor_)).normalized());
    }

    // The size of the board, written beside it.
    p.resetTransform();
    if (b.bare) return;
    const QPointF corner = toScreen({b.outline.x0, b.outline.y1});
    p.setPen(themed(0x9aa4b5));
    p.drawText(corner + QPointF(0, 18), QStringLiteral("%1 × %2").arg(BoardWords::millimetres(b.outline.width(), 1), BoardWords::millimetres(b.outline.height(), 1)));
}

// --- finding things ----------------------------------------------------------

Pt BoardView::snap(Pt p) const {
    auto s = [this](Coord v) { return Coord(std::lround(double(v) / grid_)) * grid_; };
    return {s(p.x), s(p.y)};
}

std::optional<BoardRef> BoardView::itemAt(Pt q) const {
    const Board& b = shown();
    const Coord near = reach(4);
    for (const auto& v : b.vias)
        if (distance(v.pos, q) <= v.size / 2.0 + near) return BoardRef{BoardItem::Via, v.id};
    // A part is grabbed by its body or pads, the smallest one first.
    std::optional<BoardRef> best;
    double area = 1e18;
    for (const auto& p : b.parts) {
        const Box c = p.toBoard(footprintOf(p).courtyard);
        const double a = double(c.width()) * c.height();
        if (a < area && c.contains(q)) best = BoardRef{BoardItem::Part, p.id}, area = a;
    }
    const auto onPad = best && std::any_of(copper_.begin(), copper_.end(), [&](const Copper& c) {
        return c.kind == Copper::Kind::Pad && c.id == best->id && gap(c.shape, q) <= 0;
    });
    if (onPad) return best;
    for (Side s : {side_, otherSide(side_)})
        for (const auto& t : b.tracks)
            if (t.side == s && visible_[int(s)] && gap(t.shape(), q) <= near) return BoardRef{BoardItem::Track, t.id};
    for (const auto& t : b.texts) {
        const double w = t.height * 0.45 * std::max<std::size_t>(1, t.text.size()), h = t.height * 0.8;
        const Pt d = q - t.pos;
        if (std::abs(t.rotation % 2 ? d.y : d.x) <= w && std::abs(t.rotation % 2 ? d.x : d.y) <= h) return BoardRef{BoardItem::Text, t.id};
    }
    return best;
}

std::string BoardView::netAt(Pt p) const {
    const Copper* best = nullptr;
    for (const auto& c : copper_)
        if (!c.net.empty() && gap(c.shape, p) <= reach(3) && (!best || (c.sides & maskOf(side_)))) best = &c;
    return best ? best->net : std::string();
}

// The middle of a pad or via, or a point of a track, close to the mouse.
Pt BoardView::snapToCopper(Pt q, std::string* net, bool* joined) const {
    if (joined) *joined = false;
    const Copper* best = nullptr;
    double least = 1e18;
    for (const auto& c : copper_) {
        if (!(c.sides & maskOf(side_)) || !c.plated) continue;
        // While drawing, only what may be joined pulls the track.
        if (net && draw_ && c.net != *net) continue;
        const double d = gap(c.shape, q) + (c.kind == Copper::Kind::Track ? 1 : 0);
        if (d <= reach(6) + 1 && d < least) best = &c, least = d;
    }
    if (!best) return snap(q);
    if (joined) *joined = true;
    if (net && !draw_) *net = best->net;
    if (best->kind != Copper::Kind::Track) return best->at;
    const Pt a = best->shape.a, b = best->shape.b;
    for (Pt end : {a, b})
        if (distance(end, q) <= std::max<double>(reach(9), best->shape.r)) return end;
    const double dx = double(b.x) - a.x, dy = double(b.y) - a.y, len = dx * dx + dy * dy;
    const double t = std::clamp(((double(q.x) - a.x) * dx + (double(q.y) - a.y) * dy) / len, 0.0, 1.0);
    return {Coord(std::lround(a.x + t * dx)), Coord(std::lround(a.y + t * dy))};
}

BoardView::OnEdge BoardView::edgeSpot(QPointF s) const {
    OnEdge out;
    if (shown().bare) return out;
    const auto corners = cornersOf(shown());
    double best = 9; // pixels
    for (int i = 0; i < int(corners.size()); ++i) {
        const QPointF d = toScreen(corners[i].at) - s;
        if (const double far = std::hypot(d.x(), d.y()); far < best) best = far, out.corner = i;
    }
    if (out.corner >= 0) return out;
    for (int i = 0; i < int(corners.size()); ++i) {
        const QPointF d = toScreen(sideMiddle(corners, i)) - s;
        if (const double far = std::hypot(d.x(), d.y()); hasHandle(corners, i, scale_) && far < best) best = far, out.after = i, out.middle = true, out.at = sideMiddle(corners, i);
    }
    if (out.middle) return out;
    best = 7;
    for (int i = 0; i < int(corners.size()); ++i) {
        const auto side = boardSide(corners, i);
        for (std::size_t k = 1; k < side.size(); ++k) {
            const QPointF a = toScreen(side[k - 1]), b = toScreen(side[k]), ab = b - a;
            const double length = QPointF::dotProduct(ab, ab);
            if (length <= 0) continue;
            const QPointF on = a + ab * std::clamp(QPointF::dotProduct(s - a, ab) / length, 0.0, 1.0);
            if (const double far = std::hypot(on.x() - s.x(), on.y() - s.y()); far < best) best = far, out.after = i, out.at = toBoard(on);
        }
    }
    return out;
}

// The held corner follows the mouse, on half millimetres, and lines up with
// its neighbours when it comes close.
void BoardView::moveCorner() {
    Board b = moving_ ? *moving_ : doc_->board();
    auto corners = cornersOf(b);
    const int n = int(corners.size());
    if (corner_ < 0 || corner_ >= n) return;
    Pt to{Coord(std::lround(cursor_.x / 500.0)) * 500, Coord(std::lround(cursor_.y / 500.0)) * 500};
    double nearX = reach(8), nearY = reach(8);
    for (int other : {(corner_ + n - 1) % n, (corner_ + 1) % n}) {
        const Pt q = corners[other].at;
        if (const double d = std::abs(double(q.x) - cursor_.x); d < nearX) nearX = d, to.x = q.x;
        if (const double d = std::abs(double(q.y) - cursor_.y); d < nearY) nearY = d, to.y = q.y;
    }
    moveCornerTo(corners, corner_, to);
    setCorners(b, std::move(corners));
    moving_ = std::move(b);
    recheck();
}

// The middle of the held side follows the mouse, and is straight again when it
// comes close.
void BoardView::bendSide() {
    Board b = doc_->board();
    auto corners = cornersOf(b);
    if (corner_ < 0 || corner_ >= int(corners.size())) return;
    const Coord bend = Coord(std::lround(bendTowards(corners, corner_, cursor_) / 500.0)) * 500;
    corners[corner_].bend = std::abs(double(bend)) < reach(5) ? 0 : bend;
    setCorners(b, std::move(corners));
    moving_ = std::move(b);
    recheck();
}

void BoardView::straightenSide(int i) {
    doc_->editBoard(tr("Contorno da placa"), [i](Board& b) {
        auto corners = cornersOf(b);
        if (i < 0 || i >= int(corners.size()) || !corners[i].bend) return false;
        corners[i].bend = 0;
        setCorners(b, std::move(corners));
        return true;
    });
}

// --- drawing figures ------------------------------------------------------------

// On the ends, corners and crossings of what is drawn when close to one;
// otherwise half millimetres, in line with the first and the last corner, or on
// a line that passes there.
Pt BoardView::penPoint(bool* held) const {
    const auto figures = figuresOf(doc_->board());
    if (held) *held = true;
    if (const auto on = holdOn(figures, cursor_, reach(9), true)) return *on;
    if (held) *held = false;
    Pt to{Coord(std::lround(cursor_.x / 500.0)) * 500, Coord(std::lround(cursor_.y / 500.0)) * 500};
    const auto onLine = [&](Pt p) {
        const auto on = distance(p, cursor_) < reach(9) ? holdOn(figures, p, reach(7), false) : std::nullopt;
        if (on && held) *held = true;
        return on.value_or(p);
    };
    if (pen_.empty() && !askFrom_) return onLine(to);
    const Pt last = pen_.empty() ? *askFrom_ : pen_.back().at, first = pen_.empty() ? last : pen_.front().at;
    if (penStraight_ || ortho_) {
        const double dx = double(cursor_.x) - last.x, dy = double(cursor_.y) - last.y;
        const double step = penStraight_ ? M_PI / 4 : M_PI / 2;
        const double turn = std::lround(std::atan2(dy, dx) / step) * step;
        const double cx = std::round(std::cos(turn) * 1.4), cy = std::round(std::sin(turn) * 1.4); // -1, 0 or 1
        const double far = std::round((dx * cx + dy * cy) / (cx * cx + cy * cy) / 500) * 500;
        return last + Pt{Coord(cx * far), Coord(cy * far)};
    }
    double nearX = reach(8), nearY = reach(8);
    for (Pt q : {last, first}) {
        if (const double d = std::abs(double(q.x) - cursor_.x); d < nearX) nearX = d, to.x = q.x;
        if (const double d = std::abs(double(q.y) - cursor_.y); d < nearY) nearY = d, to.y = q.y;
    }
    return onLine(to);
}

bool BoardView::penCloses(QPointF s) const {
    if (pen_.size() + std::min<std::size_t>(stroke_.size(), 3) < 3) return false;
    const QPointF d = toScreen(pen_.front().at) - s;
    return std::hypot(d.x(), d.y()) < 11;
}

void BoardView::penDown(Qt::KeyboardModifiers m) {
    penStraight_ = m & Qt::ShiftModifier;
    if (pen_.size() >= 3 && penCloses(pressedScreen_)) {
        closePen();
        return;
    }
    if (const Pt to = penPoint(); pen_.empty() || pen_.back().at != to) penTo(to);
    stroke_.clear();
    drag_ = Drag::Pen;
}

void BoardView::penTo(Pt to) {
    if (penArc_ && !pen_.empty()) pen_.back().bend = bendOnwards(pen_, to);
    if (pen_.empty() || pen_.back().at != to) pen_.push_back({to});
    update();
    emit penChanged();
}

void BoardView::penUndo() {
    if (drag_ == Drag::Pen || pen_.empty()) return;
    // A stroke of the hand goes away whole.
    pen_.pop_back();
    while (!pen_.empty() && pen_.back().radius) pen_.pop_back();
    if (!pen_.empty()) pen_.back().bend = 0;
    update();
    emit penChanged();
}

void BoardView::setPenArc(bool on) {
    penArc_ = on;
    update();
    emit penChanged();
}

void BoardView::ask(AskPreview preview, std::optional<Pt> from, Asks what) {
    setTool(Tool::Ask);
    asks_ = what;
    ask_ = std::move(preview);
    askFrom_ = from;
    update();
}

void BoardView::setOrtho(bool on) {
    ortho_ = on;
    emit hint(on ? tr("Linhas só na horizontal e na vertical. F8 desliga.") : tr("Linhas em qualquer direção. F8 trava na horizontal e na vertical."));
    update();
}

void BoardView::penUp() {
    if (stroke_.empty()) return;
    const bool closes = penCloses(lastScreen_);
    std::vector<Pt> line{pen_.back().at};
    line.insert(line.end(), stroke_.begin(), stroke_.end());
    if (closes) line.push_back(pen_.front().at);
    stroke_.clear();
    auto drawn = handDrawn(line, std::max(200.0, 2.5 / scale_));
    if (closes) drawn.pop_back();
    pen_.back().bend = 0;
    pen_.insert(pen_.end(), drawn.begin() + 1, drawn.end());
    if (!closes) {
        emit penChanged();
        return;
    }
    // A round drawn in one go is round where it closes too.
    if (pen_.size() >= 3 && pen_[1].radius && pen_.back().radius && handDrawn({pen_.back().at, pen_.front().at, pen_[1].at}, 0)[1].radius) pen_.front().radius = pen_[1].radius;
    closePen();
}

void BoardView::closePen() {
    if (pen_.size() < 3) {
        emit hint(tr("Para fechar, a figura precisa de pelo menos três cantos."));
        return;
    }
    if (penArc_) pen_.back().bend = bendOnwards(pen_, pen_.front().at);
    addFigure(std::exchange(pen_, {}), true);
}

void BoardView::endPen() {
    if (pen_.size() < 2) {
        setTool(Tool::Outline);
        return;
    }
    pen_.back().bend = 0;
    // Back at its first point, or not.
    const bool closed = pen_.size() > 3 && pen_.front().at == pen_.back().at;
    if (closed) pen_.pop_back();
    addFigure(std::exchange(pen_, {}), closed);
}

// Beside what is there: nothing drawn before goes away.
void BoardView::addFigure(std::vector<BoardCorner> corners, bool closed) {
    stroke_.clear();
    drag_ = Drag::None;
    if (closed) turnClockwise(corners);
    const Figure drawn{std::move(corners), closed};
    const Box k = figureBox(drawn);
    if (closed ? k.width() < mm(0.5) || k.height() < mm(0.5) : std::max(k.width(), k.height()) < mm(0.1)) {
        emit hint(tr("A figura ficou pequena demais. Desenhe uma maior."));
        update();
        return;
    }
    doc_->editBoard(tr("Desenhar figura"), [&](Board& b) {
        auto all = figuresOf(b);
        all.push_back(drawn);
        setFigures(b, std::move(all));
        return true;
    });
    setTool(Tool::Outline);
    emit figureDrawn();
}

// What was drawn besides the edge of the board.
void BoardView::paintFigures(QPainter& p, const Board& b) const {
    const bool drawing = drawsOutline();
    const auto line = [&](const Figure& f) {
        QPolygonF out;
        for (Pt q : figureLine(f)) out << at(q);
        return out;
    };
    p.setBrush(Qt::NoBrush);
    for (const auto& f : b.figures) {
        p.setPen(QPen(themed(0xc7a6ff, drawing ? 255 : 130), (drawing ? 2.0 : 1.4) / scale_, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(line(f));
        if (!drawing || f.closed) continue;
        // The ends still to be joined.
        p.setPen(QPen(themed(0xff7b72), 1.8 / scale_));
        for (Pt end : {f.corners.front().at, f.corners.back().at}) p.drawEllipse(at(end), 4 / scale_, 4 / scale_);
    }
    if (!drawing) return;
    // Where typed coordinates start: x to the right, y upwards.
    const QPointF o = at(typedOrigin_);
    const double l = 22 / scale_, h = 4 / scale_;
    p.setPen(QPen(themed(0x3ddc84), 1.6 / scale_));
    p.drawPolyline(QPolygonF{o + QPointF(l - h, -h), o + QPointF(l, 0), o + QPointF(l - h, h)});
    p.drawPolyline(QPolygonF{o + QPointF(-h, h - l), o + QPointF(0, -l), o + QPointF(h, h - l)});
    p.drawLine(o, o + QPointF(l, 0));
    p.drawLine(o, o + QPointF(0, -l));
}

// What the click asked for would give.
void BoardView::paintAsk(QPainter& p) const {
    bool held = false;
    const Pt to = asks_ == Asks::Point ? penPoint(&held) : cursor_;
    const QColor c = themed(asks_ == Asks::Removal ? 0xff5b5b : 0x6aa3ff);
    if (ask_)
        for (const Figure& f : ask_(to)) {
            QPolygonF line;
            for (Pt q : figureLine(f)) line << at(q);
            p.setPen(QPen(c, (asks_ == Asks::Point ? 1.6 : 3.4) / scale_, asks_ == Asks::Point ? Qt::DashLine : Qt::SolidLine, Qt::RoundCap));
            p.setBrush(f.closed && asks_ == Asks::Point ? QBrush(themed(0x6aa3ff, 40)) : QBrush(Qt::NoBrush));
            if (f.closed) p.drawPolygon(line);
            else p.drawPolyline(line);
        }
    p.setBrush(themed(0x6aa3ff, 90));
    if (askFrom_) {
        p.setPen(QPen(c, 1.6 / scale_, Qt::DashLine));
        p.drawLine(at(*askFrom_), at(to));
    }
    p.setPen(QPen(held ? themed(0x3ddc84) : c, (held ? 2.4 : 1.6) / scale_));
    const double r = 5 / scale_;
    if (asks_ == Asks::Point) p.drawEllipse(at(to), r, r);
    else p.setBrush(Qt::NoBrush), p.drawRect(QRectF(at(to) - QPointF(r, r), QSizeF(2 * r, 2 * r)));
}

void BoardView::paintPen(QPainter& p) const {
    const QColor blue = themed(0x6aa3ff);
    const double r = 5 / scale_;
    const bool drawing = drag_ == Drag::Pen && !stroke_.empty(), closes = !pen_.empty() && penCloses(lastScreen_);
    const Pt to = closes ? pen_.front().at : drawing ? stroke_.back() : penPoint();
    if (!pen_.empty()) {
        // As it will be: gentle turns of the hand are already round.
        Board open;
        QPolygonF done;
        if (pen_.size() >= 3) {
            open.corners = pen_;
            QPolygonF area = polygon(boardEdge(open));
            p.setPen(Qt::NoPen);
            p.setBrush(themed(0x6aa3ff, 40));
            p.drawPolygon(area);
        }
        for (int i = 0; i + 1 < int(pen_.size()); ++i)
            for (Pt q : boardSide(pen_, i)) done << at(q);
        done << at(pen_.back().at);
        for (Pt q : stroke_) done << at(q);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(blue, 2.0 / scale_));
        p.drawPolyline(done);
        if (!drawing) {
            p.setPen(QPen(blue, 1.4 / scale_, Qt::DashLine));
            auto next = pen_;
            if (penArc_) next.back().bend = bendOnwards(pen_, to);
            next.push_back({to});
            QPolygonF side;
            for (Pt q : boardSide(next, int(next.size()) - 2)) side << at(q);
            p.drawPolyline(side);
        }
    }
    p.setPen(QPen(blue, 1.6 / scale_));
    p.setBrush(themed(0x10201b));
    for (const auto& c : pen_)
        if (!c.radius) p.drawRect(QRectF(at(c.at) - QPointF(r, r), QSizeF(2 * r, 2 * r)));
    if (!pen_.empty()) { // where it ends
        p.setBrush(closes ? themed(0x3ddc84) : themed(0x3ddc84, 90));
        p.setPen(QPen(themed(0x3ddc84), 1.6 / scale_));
        p.drawEllipse(at(pen_.front().at), 1.4 * r, 1.4 * r);
    }
    if (drawing || closes) return;
    bool held = false; // green on what is there already
    penPoint(&held);
    p.setPen(QPen(held ? themed(0x3ddc84) : blue, (held ? 2.4 : 1.6) / scale_));
    p.setBrush(themed(0x6aa3ff, 90));
    p.drawEllipse(at(to), r, r);
    if (pen_.empty()) return;
    // How long this side is.
    p.save();
    p.resetTransform();
    p.setPen(themed(0xe6ebf4));
    p.drawText(toScreen(to) + QPointF(14, -10), BoardWords::millimetres(Coord(distance(pen_.back().at, to)), 1));
    p.restore();
}

void BoardView::removeOutline() {
    corner_ = -1;
    const bool done = doc_->editBoard(tr("Apagar o contorno"), [](Board& b) {
        if (b.bare && b.figures.empty()) return false;
        b.figures.clear();
        removeEdge(b);
        return true;
    });
    if (done) emit hint(tr("Tela vazia. Desenhe com Linha, Retângulo ou Círculo quantas figuras quiser. Ctrl+Z traz o contorno antigo de volta."));
}

void BoardView::deleteCorner(int i) {
    if (cornersOf(doc_->board()).size() <= 3) {
        emit hint(tr("A placa precisa de pelo menos três cantos."));
        return;
    }
    corner_ = -1;
    doc_->editBoard(tr("Apagar canto"), [i](Board& b) {
        auto corners = cornersOf(b);
        if (i < 0 || i >= int(corners.size())) return false;
        corners.erase(corners.begin() + i);
        setCorners(b, std::move(corners));
        return true;
    });
}

unsigned BoardView::edgeAt(QPointF s) const {
    // The sides of a free shape are moved by its corners.
    if (doc_->board().bare || formOf(doc_->board()) == BoardForm::Free) return 0;
    const Box& o = doc_->board().outline;
    const QPointF a = toScreen({o.x0, o.y0}), b = toScreen({o.x1, o.y1});
    if (s.x() < a.x() - 5 || s.x() > b.x() + 5 || s.y() < a.y() - 5 || s.y() > b.y() + 5) return 0;
    unsigned e = 0;
    if (std::abs(s.x() - a.x()) <= 5) e |= 1;
    else if (std::abs(s.x() - b.x()) <= 5) e |= 4;
    if (std::abs(s.y() - a.y()) <= 5) e |= 2;
    else if (std::abs(s.y() - b.y()) <= 5) e |= 8;
    return e;
}

// --- drawing tracks -----------------------------------------------------------

Coord BoardView::widthOf(const std::string& net) const { return width_ > 0 ? width_ : doc_->board().widthFor(net); }

std::vector<Track> BoardView::preview() const {
    std::vector<Track> out;
    if (!draw_) return out;
    std::string net = draw_->net;
    const Pt to = snapToCopper(cursor_, &net, nullptr);
    const auto points = path45(draw_->from, to, draw_->diagonalFirst);
    for (std::size_t i = 1; i < points.size(); ++i) out.push_back({0, side_, points[i - 1], points[i], widthOf(net), net, false});
    return out;
}

bool BoardView::collides(const Shape& s, unsigned sides, const std::string& net, bool) const {
    const double room = doc_->board().rules.clearance - 5;
    const Box box = s.bounds().grown(Coord(room) + 1);
    return std::any_of(copper_.begin(), copper_.end(), [&](const Copper& c) {
        return (c.sides & sides) && (c.net != net || net.empty()) && box.overlaps(c.shape.bounds()) && gap(s, c.shape) < room;
    });
}

void BoardView::fixTracks() {
    const auto pieces = preview();
    if (pieces.empty()) return;
    draw_->tracks.insert(draw_->tracks.end(), pieces.begin(), pieces.end());
    draw_->from = pieces.back().b;
}

void BoardView::addViaHere() {
    const Board& b = doc_->board();
    if (b.rules.layers == 1 && !b.rules.jumpers) {
        emit hint(tr("A placa é de uma face só, então não tem via. Mude para duas faces nas Regras."));
        return;
    }
    fixTracks();
    // On a pad with a hole the two sides are already joined.
    const bool onHole = std::any_of(copper_.begin(), copper_.end(), [&](const Copper& c) { return c.drill && c.plated && c.at == draw_->from; });
    if (!onHole) draw_->vias.push_back({0, draw_->from, b.rules.viaSize, b.rules.viaDrill, draw_->net, false});
    side_ = otherSide(side_);
    visible_[int(side_)] = true;
    emit sideChanged();
    update();
}

void BoardView::finishTrack() {
    if (!draw_) return;
    const Drawing d = *draw_;
    draw_.reset();
    if (!d.tracks.empty() || !d.vias.empty())
        doc_->editBoard(tr("Trilha %1").arg(QString::fromStdString(doc_->board().netName(d.net))), [&](Board& b) {
            for (const Track& t : d.tracks) b.addTrack(t.side, t.a, t.b, t.width, t.net);
            for (const Via& v : d.vias) b.addVia(v.pos, v.net);
            b.refreshNets();
            return true;
        });
    update();
}

void BoardView::cancel() {
    if (draw_) {
        draw_.reset();
    } else if (!pen_.empty()) {
        pen_.clear();
        stroke_.clear();
        drag_ = Drag::None;
        emit penChanged();
    } else if (tool_ == Tool::Ask) {
        setTool(Tool::Outline);
    } else if (moving_) {
        moving_.reset();
        drag_ = Drag::None;
        recheck();
    } else if (tool_ != Tool::Select) {
        setTool(Tool::Select);
    } else {
        spot_.reset();
        net_.clear();
        select({});
    }
    updateCursor();
    update();
}

// --- mouse ----------------------------------------------------------------------

void BoardView::mousePressEvent(QMouseEvent* e) {
    setFocus();
    spot_.reset();
    pressedScreen_ = lastScreen_ = e->position();
    pressed_ = cursor_ = toBoard(e->position());
    moved_ = false;
    if (e->button() == Qt::MiddleButton) {
        drag_ = Drag::Pan;
        updateCursor();
        return;
    }
    if (e->button() == Qt::RightButton) {
        if (draw_) {
            finishTrack();
            return;
        }
        if (tool_ == Tool::Outline) {
            const OnEdge under = edgeSpot(e->position());
            if (under.corner >= 0) deleteCorner(under.corner);
            else if (under.middle) straightenSide(under.after);
            if (under.corner >= 0 || under.middle) return;
        }
        if (tool_ == Tool::Pen && !pen_.empty()) {
            endPen();
            return;
        }
        if (tool_ != Tool::Select) {
            setTool(Tool::Select);
            return;
        }
        if (const auto item = itemAt(pressed_); item && !selection_.count(*item)) select({*item});
        emit contextRequested(pressed_, e->globalPosition().toPoint());
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    switch (tool_) {
    case Tool::Track: {
        if (draw_) {
            std::string net = draw_->net;
            bool joined = false;
            snapToCopper(cursor_, &net, &joined);
            const bool some = !preview().empty();
            fixTracks();
            if (joined && some && !draw_->net.empty()) finishTrack(); // arrived
        } else {
            Drawing d;
            bool joined = false;
            // A pad of a surface mount part is only on its own side.
            for (int turn = 0; turn < 2 && !joined; ++turn) {
                d.from = snapToCopper(cursor_, &d.net, &joined);
                if (joined) break;
                if (doc_->board().rules.layers == 1) break;
                side_ = otherSide(side_);
            }
            draw_ = d;
            net_.clear();
            emit sideChanged();
        }
        update();
        break;
    }
    case Tool::Outline: {
        const OnEdge under = edgeSpot(e->position());
        corner_ = under.corner;
        if (under.middle) {
            corner_ = under.after;
            drag_ = Drag::Side;
            break;
        }
        if (under.corner < 0 && under.after >= 0) {
            // A new corner, held by the mouse from the start.
            Board b = doc_->board();
            auto corners = cornersOf(b);
            corner_ = under.after + 1;
            splitSide(corners, under.after, under.at);
            setCorners(b, std::move(corners));
            moving_ = std::move(b);
        }
        if (corner_ >= 0) drag_ = Drag::Corner;
        update();
        break;
    }
    case Tool::Pen:
        penDown(e->modifiers());
        update();
        break;
    case Tool::Ask:
        penStraight_ = e->modifiers() & Qt::ShiftModifier;
        emit pointPicked(aim());
        break;
    case Tool::Text:
        emit textRequested(snap(pressed_));
        break;
    case Tool::Hole:
        doc_->editBoard(tr("Furo de parafuso"), [&](Board& b) { return addHole(b, snap(pressed_)) != 0; });
        break;
    case Tool::Select: {
        const auto item = itemAt(pressed_);
        if (!item) {
            if ((edge_ = edgeAt(e->position()))) {
                drag_ = Drag::Edge;
                return;
            }
            if (!(e->modifiers() & Qt::ShiftModifier)) {
                select({});
                net_ = netAt(pressed_);
            }
            drag_ = Drag::Box;
            update();
            return;
        }
        if (e->modifiers() & Qt::ShiftModifier) {
            auto s = selection_;
            if (!s.erase(*item)) s.insert(*item);
            select(s);
            return;
        }
        if (!selection_.count(*item)) select({*item});
        // A click on copper shows where its net goes.
        net_ = netAt(pressed_);
        drag_ = Drag::Items;
        update();
        break;
    }
    }
}

void BoardView::moveItems(Board& b, Pt delta) const {
    for (const auto& r : selection_) {
        if (r.type == BoardItem::Part) {
            b.movePart(r.id, delta);
        } else if (r.type == BoardItem::Text) {
            if (auto* t = b.text(r.id)) t->pos = t->pos + delta;
        } else if (r.type == BoardItem::Via) {
            auto* v = b.via(r.id);
            if (!v) continue;
            for (auto& t : b.tracks) {
                if (selection_.count({BoardItem::Track, t.id})) continue;
                if (t.a == v->pos) t.a = t.a + delta;
                if (t.b == v->pos) t.b = t.b + delta;
            }
            v->pos = v->pos + delta;
        } else if (Track* t = b.track(r.id)) {
            // The neighbours stretch; an end on a pad gets a new piece.
            const Pt old[2] = {t->a, t->b};
            const int id = t->id;
            const Track copy = *t;
            t->a = t->a + delta;
            t->b = t->b + delta;
            for (Pt end : old) {
                bool held = std::any_of(copper_.begin(), copper_.end(), [&](const Copper& c) {
                    return c.kind != Copper::Kind::Track && (c.sides & maskOf(copy.side)) && c.at == end &&
                           !selection_.count({c.kind == Copper::Kind::Via ? BoardItem::Via : BoardItem::Part, c.id});
                });
                for (auto& n : b.tracks) {
                    if (n.id == id || n.side != copy.side || held || selection_.count({BoardItem::Track, n.id})) continue;
                    if (n.a == end) n.a = n.a + delta;
                    if (n.b == end) n.b = n.b + delta;
                }
                if (held) b.addTrack(copy.side, end, end + delta, copy.width, copy.net);
            }
        }
    }
    b.tracks.erase(std::remove_if(b.tracks.begin(), b.tracks.end(), [](const Track& t) { return t.a == t.b; }), b.tracks.end());
}

void BoardView::mouseMoveEvent(QMouseEvent* e) {
    cursor_ = toBoard(e->position());
    emit cursorMoved(cursor_);
    if (drag_ != Drag::None && (e->position() - pressedScreen_).manhattanLength() > 4) moved_ = true;
    switch (drag_) {
    case Drag::Pan:
        origin_ += e->position() - lastScreen_;
        fitted_ = false;
        break;
    case Drag::Items: {
        if (!moved_ || selection_.empty()) break;
        Board b = doc_->board();
        // What is held goes to the grid, so its pins do too.
        Pt anchor = pressed_;
        const BoardRef first = *selection_.begin();
        if (first.type == BoardItem::Part) anchor = b.part(first.id)->pos;
        else if (first.type == BoardItem::Via) anchor = b.via(first.id)->pos;
        else if (first.type == BoardItem::Text) anchor = b.text(first.id)->pos;
        else anchor = b.track(first.id)->a;
        Pt delta = snap(anchor + (cursor_ - pressed_)) - anchor;
        if (selection_.size() == 1 && first.type == BoardItem::Track) {
            // A track moves sideways, to keep its angle.
            const Track& t = *b.track(first.id);
            if (t.a.x == t.b.x) delta.y = 0;
            else if (t.a.y == t.b.y) delta.x = 0;
        }
        if (delta == Pt{}) {
            moving_.reset();
        } else {
            moveItems(b, delta);
            moving_ = std::move(b);
        }
        recheck();
        break;
    }
    case Drag::Edge: {
        Board b = doc_->board();
        const Pt s = {Coord(std::lround(cursor_.x / 500.0)) * 500, Coord(std::lround(cursor_.y / 500.0)) * 500};
        Box to = b.outline;
        if (edge_ & 1) to.x0 = std::min(s.x, to.x1 - mm(5));
        if (edge_ & 2) to.y0 = std::min(s.y, to.y1 - mm(5));
        if (edge_ & 4) to.x1 = std::max(s.x, to.x0 + mm(5));
        if (edge_ & 8) to.y1 = std::max(s.y, to.y0 + mm(5));
        stretchBoard(b, to);
        moving_ = std::move(b);
        break;
    }
    case Drag::Corner:
        if (moved_) moveCorner();
        break;
    case Drag::Side:
        if (moved_) bendSide();
        break;
    case Drag::Pen:
        if (moved_ && (stroke_.empty() || distance(stroke_.back(), cursor_) > reach(2))) stroke_.push_back(cursor_);
        break;
    case Drag::None:
        if (tool_ == Tool::Select) {
            const unsigned edge = itemAt(cursor_) ? 0 : edgeAt(e->position());
            setCursor(edge == 1 || edge == 4                ? Qt::SizeHorCursor
                      : edge == 2 || edge == 8              ? Qt::SizeVerCursor
                      : edge == (1 | 2) || edge == (4 | 8)  ? Qt::SizeFDiagCursor
                      : edge                                ? Qt::SizeBDiagCursor
                                                            : Qt::ArrowCursor);
        }
        break;
    case Drag::Box:
        break;
    }
    lastScreen_ = e->position();
    penStraight_ = e->modifiers() & Qt::ShiftModifier;
    if (drag_ != Drag::None || tool_ != Tool::Select) update();
}

void BoardView::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton && e->button() != Qt::MiddleButton) return;
    const Drag was = std::exchange(drag_, Drag::None);
    if (was == Drag::Box && moved_) {
        const Box box{std::min(pressed_.x, cursor_.x), std::min(pressed_.y, cursor_.y), std::max(pressed_.x, cursor_.x), std::max(pressed_.y, cursor_.y)};
        const Board& b = doc_->board();
        auto items = e->modifiers() & Qt::ShiftModifier ? selection_ : std::set<BoardRef>{};
        for (const auto& p : b.parts)
            if (box.contains(p.toBoard(footprintOf(p).body))) items.insert({BoardItem::Part, p.id});
        for (const auto& t : b.tracks)
            if (visible_[int(t.side)] && box.contains(t.shape().bounds())) items.insert({BoardItem::Track, t.id});
        for (const auto& v : b.vias)
            if (box.contains(v.pos)) items.insert({BoardItem::Via, v.id});
        for (const auto& t : b.texts)
            if (box.contains(t.pos)) items.insert({BoardItem::Text, t.id});
        select(items);
    }
    if (was == Drag::Pen) penUp();
    if (was == Drag::Side) corner_ = -1; // Delete is for corners
    if (moving_) {
        const Board b = *moving_;
        moving_.reset();
        doc_->editBoard(was == Drag::Edge ? tr("Tamanho da placa") : was == Drag::Corner || was == Drag::Side ? tr("Contorno da placa") : tr("Mover"), [&](Board& target) {
            target = b;
            target.refreshNets();
            return true;
        });
    }
    updateCursor();
    update();
}

void BoardView::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    if (tool_ == Tool::Track) {
        // The press of the double click already fixed the last corner.
        if (draw_) finishTrack();
        return;
    }
    if (tool_ == Tool::Outline) {
        const OnEdge under = edgeSpot(e->position());
        if (under.corner >= 0) emit cornerRequested(under.corner);
        else if (under.middle) emit sideRequested(under.after);
        return;
    }
    if (tool_ == Tool::Pen) {
        // The press of the double click already put the last corner.
        if (pen_.size() >= 3) closePen();
        update();
        return;
    }
    if (tool_ != Tool::Select) return;
    const auto item = itemAt(toBoard(e->position()));
    if (!item) return;
    if (item->type == BoardItem::Track || item->type == BoardItem::Via) {
        // The whole track, up to the pads.
        const Board& b = doc_->board();
        std::set<BoardRef> all;
        std::vector<Shape> edge;
        auto add = [&](BoardRef r, const Shape& s) {
            if (all.insert(r).second) edge.push_back(s);
        };
        if (item->type == BoardItem::Track) add(*item, const_cast<Board&>(b).track(item->id)->shape());
        else {
            const Via* v = const_cast<Board&>(b).via(item->id);
            add(*item, Shape::dot(v->pos, v->size));
        }
        for (std::size_t i = 0; i < edge.size(); ++i) {
            const Shape s = edge[i];
            for (const auto& t : b.tracks)
                if (!all.count({BoardItem::Track, t.id}) && gap(s, t.shape()) <= 0 && t.net == netAt(toBoard(e->position()))) add({BoardItem::Track, t.id}, t.shape());
            for (const auto& v : b.vias)
                if (!all.count({BoardItem::Via, v.id}) && gap(s, Shape::dot(v.pos, v.size)) <= 0 && v.net == netAt(toBoard(e->position())))
                    add({BoardItem::Via, v.id}, Shape::dot(v.pos, v.size));
        }
        drag_ = Drag::None;
        select(all);
        return;
    }
    emit editRequested(*item);
}

void BoardView::leaveEvent(QEvent*) { update(); }

// --- keyboard -------------------------------------------------------------------

bool BoardView::event(QEvent* e) {
    // Plain letters belong to the board while it has the focus, not to
    // shortcuts of the window.
    if (e->type() == QEvent::ShortcutOverride) {
        const auto* k = static_cast<QKeyEvent*>(e);
        if (drawsOutline() && !(k->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) && !k->text().isEmpty() && k->text()[0].isPrint()) {
            e->accept();
            return true;
        }
        if (k->modifiers() == Qt::NoModifier && ((k->key() >= Qt::Key_A && k->key() <= Qt::Key_Z) || k->key() == Qt::Key_Delete || k->key() == Qt::Key_Space)) {
            e->accept();
            return true;
        }
    }
    if (e->type() == QEvent::ToolTip) {
        const auto* h = static_cast<QHelpEvent*>(e);
        const Pt q = toBoard(h->pos());
        QString text;
        for (const auto& i : issues_)
            if (i.code != BoardIssueCode::NotRouted && i.code != BoardIssueCode::NoConnector && i.code != BoardIssueCode::NoOutline && i.code != BoardIssueCode::LooseFigures && distance(i.at, q) < 10 / scale_)
                text = BoardWords::issue(i, doc_->board());
        if (text.isEmpty())
            if (const std::string net = netAt(q); !net.empty()) text = tr("Ligação: %1").arg(QString::fromStdString(doc_->board().netName(net)));
        if (text.isEmpty()) QToolTip::hideText();
        else QToolTip::showText(h->globalPos(), text, this);
        return true;
    }
    return QWidget::event(e);
}

void BoardView::keyPressEvent(QKeyEvent* e) {
    if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) {
        QWidget::keyPressEvent(e);
        return;
    }
    if (drawsOutline()) {
        // What is typed is for the command line.
        const bool enter = e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Space;
        if (enter || (!e->text().isEmpty() && e->text()[0].isPrint())) {
            emit typed(enter ? QStringLiteral("\n") : e->text());
            return;
        }
    }
    switch (e->key()) {
    case Qt::Key_F8: setOrtho(!ortho_); return;
    case Qt::Key_Escape: cancel(); return;
    case Qt::Key_S: setTool(Tool::Select); return;
    case Qt::Key_W:
    case Qt::Key_T: setTool(Tool::Track); return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (draw_) {
            fixTracks();
            finishTrack();
        }
        return;
    case Qt::Key_Space:
        if (draw_) draw_->diagonalFirst = !draw_->diagonalFirst;
        update();
        return;
    case Qt::Key_Backspace:
        if (draw_ && !draw_->tracks.empty()) {
            // Back to the last corner.
            draw_->from = draw_->tracks.back().a;
            const Side s = draw_->tracks.back().side;
            draw_->tracks.pop_back();
            if (s != side_ && !draw_->vias.empty()) draw_->vias.pop_back();
            side_ = s;
            emit sideChanged();
            update();
            return;
        }
        if (tool_ == Tool::Pen) {
            penUndo();
            return;
        }
        deleteSelection();
        return;
    case Qt::Key_V:
        if (draw_) addViaHere();
        else setSide(otherSide(side_));
        return;
    case Qt::Key_R: rotateSelection(); return;
    case Qt::Key_F: flipSelection(); return;
    case Qt::Key_C: setTool(Tool::Outline); return;
    case Qt::Key_P: setTool(Tool::Pen); return;
    case Qt::Key_Delete:
        if (tool_ == Tool::Outline && corner_ >= 0) deleteCorner(corner_);
        else if (tool_ == Tool::Outline) removeOutline();
        else deleteSelection();
        return;
    case Qt::Key_Z: fitToView(); return;
    default: QWidget::keyPressEvent(e);
    }
}

void BoardView::rotateSelection() {
    doc_->editBoard(tr("Girar"), [this](Board& b) {
        bool any = false;
        for (const auto& r : selection_) {
            if (r.type == BoardItem::Part) b.rotatePart(r.id), any = true;
            if (r.type == BoardItem::Text) b.text(r.id)->rotation = (b.text(r.id)->rotation + 1) & 3, any = true;
        }
        if (any) b.refreshNets();
        return any;
    });
}

void BoardView::flipSelection() {
    doc_->editBoard(tr("Passar para o outro lado"), [this](Board& b) {
        bool any = false;
        for (const auto& r : selection_) {
            if (r.type == BoardItem::Part) b.flipPart(r.id), any = true;
            if (r.type == BoardItem::Text) b.text(r.id)->side = otherSide(b.text(r.id)->side), any = true;
            if (r.type == BoardItem::Track && b.rules.hasCopper(otherSide(b.track(r.id)->side)))
                b.track(r.id)->side = otherSide(b.track(r.id)->side), any = true;
        }
        if (any) b.refreshNets();
        return any;
    });
}

void BoardView::deleteSelection() {
    if (selection_.empty()) return;
    bool kept = false;
    doc_->editBoard(tr("Apagar"), [&](Board& b) {
        bool any = false;
        for (const auto& r : selection_) {
            // Parts of the drawing are deleted there.
            if (r.type == BoardItem::Part && !b.part(r.id)->boardOnly) {
                kept = true;
                continue;
            }
            any |= b.remove(r);
        }
        if (any) b.refreshNets();
        return any;
    });
    if (kept) emit hint(tr("Peças do circuito são apagadas no esquema. A placa acompanha sozinha."));
}

} // namespace simc::ui

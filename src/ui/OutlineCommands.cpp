// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "OutlineCommands.h"

#include "BoardText.h"
#include "BoardView.h"
#include "EditorDocument.h"

#include <QHash>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace simc::ui {

using namespace pcb;

namespace {

constexpr double kMost = 5000, kLeast = 0.5; // millimetres

// The short names that draughtsmen know, and the words in Portuguese.
QString commandOf(const QString& typed) {
    static const QHash<QString, QString> names = [] {
        QHash<QString, QString> out;
        const std::pair<const char*, const char*> all[] = {
            {"L", "L LINE LINHA PL PLINE POLILINHA"},
            {"A", "A ARC ARCO"},
            {"REC", "REC RECT RECTANG RECTANGLE RETANGULO RETÂNGULO"},
            {"C", "C CIRCLE CIRCULO CÍRCULO"},
            {"F", "F FILLET CONCORD ARREDONDAR RAIO"},
            {"CHA", "CHA CHAMFER CHANFRO CHANFRAR"},
            {"M", "M MOVE MOVER"},
            {"RO", "RO ROTATE GIRAR ROTACIONAR"},
            {"SC", "SC SCALE ESCALA"},
            {"MI", "MI MIRROR ESPELHAR"},
            {"E", "E ERASE APAGAR"},
            {"TR", "TR TRIM CORTAR APARAR"},
            {"EX", "EX EXTEND ESTENDER"},
            {"DEL", "DEL DELETE LIMPAR"},
            {"REDO", "REDO REFAZER"},
            {"U", "U UNDO DESFAZER"},
            {"Z", "Z ZOOM"},
            {"?", "? HELP AJUDA"},
        };
        for (const auto& [command, words] : all)
            for (const QString& w : QString::fromUtf8(words).split(' ')) out[w] = command;
        return out;
    }();
    return names.value(typed.toUpper());
}

Box around(Pt a, Pt b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)}; }

Figure rectangle(const Box& k) { return {{{{k.x0, k.y0}}, {{k.x1, k.y0}}, {{k.x1, k.y1}}, {{k.x0, k.y1}}}, true}; }

} // namespace

OutlineCommands::OutlineCommands(BoardView* view, QObject* parent) : QObject(parent), view_(view) {
    connect(view, &BoardView::toolChanged, this, [this] {
        // The start of the coordinates stays while the drawing goes on.
        if (!std::exchange(drawing_, view_->drawsOutline()) && drawing_ && doc_) {
            origin_ = {doc_->board().outline.x0, doc_->board().outline.y1};
            view_->setTypedOrigin(origin_);
        }
        if (busy_) return;
        go(view_->tool() == BoardView::Tool::Pen ? Step::Pen : Step::Idle);
    });
    connect(view, &BoardView::penChanged, this, &OutlineCommands::changed);
    connect(view, &BoardView::figureDrawn, this, [this] { emit said(state(), false); });
    connect(view, &BoardView::pointPicked, this, &OutlineCommands::take);
}

void OutlineCommands::setDocument(EditorDocument* doc) {
    doc_ = doc;
    drawing_ = view_->drawsOutline();
    origin_ = {doc->board().outline.x0, doc->board().outline.y1};
    view_->setTypedOrigin(origin_);
    go(Step::Idle);
}

// --- what is typed ------------------------------------------------------------

QPointF OutlineCommands::typedAt(Pt p) const {
    return {toMm(p.x - origin_.x), toMm(origin_.y - p.y)};
}

std::optional<double> OutlineCommands::number(QString text) const {
    bool ok = false;
    const double v = text.trimmed().replace(',', '.').toDouble(&ok);
    if (!ok || !std::isfinite(v) || std::fabs(v) > kMost) return {};
    return v;
}

std::optional<Pt> OutlineCommands::last() const {
    if (step_ == Step::Pen) return view_->pen().empty() ? std::nullopt : std::optional(view_->pen().back().at);
    if (step_ == Step::Opposite || step_ == Step::To || step_ == Step::MirrorTo || step_ == Step::Radius) return held_;
    return {};
}

// "30,20" from the lower left, "@30,20" and "50<90" from the last point, and
// "50" towards the mouse. With ";" between the two, "," is for decimals.
std::optional<Pt> OutlineCommands::point(const QString& text) const {
    QString t = text.trimmed();
    const bool relative = t.startsWith('@');
    if (relative) t.remove(0, 1);
    const auto from = last();
    if (relative && !from) return {};
    if (const int k = t.indexOf('<'); k >= 0) {
        const auto far = number(t.left(k)), turn = number(t.mid(k + 1));
        if (!far || !turn || !from) return {};
        const double a = *turn * M_PI / 180;
        return *from + Pt{mm(*far * std::cos(a)), mm(-*far * std::sin(a))};
    }
    const QChar between = t.contains(';') ? ';' : ',';
    if (const int k = t.indexOf(between); k >= 0) {
        const auto x = number(t.left(k)), y = number(t.mid(k + 1));
        if (!x || !y || t.mid(k + 1).contains(between)) return {};
        return (relative ? *from : origin_) + Pt{mm(*x), mm(-*y)};
    }
    const auto far = number(t);
    if (!far || !from || relative) return {};
    const Pt to = view_->aim();
    const double l = distance(*from, to);
    if (l < 1) return {};
    return *from + Pt{mm(*far * (to.x - from->x) / l), mm(*far * (to.y - from->y) / l)};
}

// --- the commands -------------------------------------------------------------

QString OutlineCommands::prompt() const {
    switch (step_) {
    case Step::Idle: return tr("Comando:");
    case Step::Pen:
        if (view_->pen().empty()) return view_->penArc() ? tr("Arco, primeiro ponto:") : tr("Linha, primeiro ponto:");
        if (view_->pen().size() < 3) return view_->penArc() ? tr("Fim do arco [L linha, U volta, Enter termina]:") : tr("Próximo ponto [A arco, U volta, Enter termina]:");
        return view_->penArc() ? tr("Fim do arco [L linha, U volta, C fecha, Enter termina]:") : tr("Próximo ponto [A arco, U volta, C fecha, Enter termina]:");
    case Step::Center: return tr("Círculo, centro:");
    case Step::Radius: return tr("Raio [D30 = diâmetro 30]:");
    case Step::Corner: return tr("Retângulo, primeiro canto:");
    case Step::Opposite: return tr("Outro canto (@largura,altura):");
    case Step::Fillet: return tr("Arredondar com raio %1: clique no canto ou digite outro raio:").arg(fillet_);
    case Step::Chamfer: return tr("Chanfrar com %1 mm: clique no canto ou digite outra medida:").arg(chamfer_);
    case Step::From: return tr("Mover, ponto de base:");
    case Step::To: return tr("Mover para:");
    case Step::MirrorFrom: return tr("Espelhar, primeiro ponto do eixo:");
    case Step::MirrorTo: return tr("Segundo ponto do eixo [F8 trava reto]:");
    case Step::Erase: return tr("Apagar: clique na figura ou na linha [T apaga tudo]:");
    case Step::Trim: return tr("Cortar: clique no pedaço que sobra, Enter termina:");
    case Step::Extend: return tr("Estender: clique perto da ponta da linha, Enter termina:");
    case Step::Pick: return tr("Clique na figura [T = todas]:");
    case Step::Angle: return tr("Girar, ângulo em graus:");
    case Step::Factor: return tr("Escala (2 dobra, 0.5 divide por dois):");
    }
    return {};
}

QString OutlineCommands::help() const {
    switch (step_) {
    case Step::Trim: return tr("O pedaço em vermelho sai, até onde outra linha cruza. Sem cruzamento, sai o lado inteiro. Quando a volta fica fechada, ela vira a placa.");
    case Step::Extend: return tr("O pedaço em azul entra: a ponta mais perto do mouse segue reto, ou na mesma curva, até a próxima linha.");
    case Step::Erase: return tr("A figura em vermelho sai inteira. As outras ficam.");
    case Step::Pick: return tr("O comando vale só para a figura em que você clicar.");
    default: return {};
    }
}

void OutlineCommands::go(Step step) {
    step_ = step;
    busy_ = true;
    switch (step) {
    case Step::Pen: view_->setTool(BoardView::Tool::Pen); break;
    case Step::Center:
    case Step::Corner:
    case Step::MirrorFrom:
    case Step::From: view_->ask({}); break;
    case Step::MirrorTo: view_->ask([this](Pt at) { return mirrored(at, true); }, held_); break;
    case Step::Radius: view_->ask([this](Pt at) { return std::vector<Figure>{circle(distance(held_, at))}; }, held_); break;
    case Step::Opposite: view_->ask([this](Pt at) { return std::vector<Figure>{rectangle(around(held_, at))}; }, held_); break;
    case Step::To: view_->ask([this](Pt at) { return shifted(at - held_, true); }, held_); break;
    case Step::Fillet:
    case Step::Chamfer:
        view_->ask([this](Pt at) {
            auto all = figures();
            const int i = cut(all, at);
            return i < 0 ? std::vector<Figure>{} : std::vector<Figure>{all[i]};
        }, {}, BoardView::Asks::Figure);
        break;
    case Step::Erase:
    case Step::Pick:
        view_->ask([this](Pt at) {
            const auto all = figures();
            const auto on = nearestFigure(all, at);
            return on.figure < 0 || on.distance > view_->touch() ? std::vector<Figure>{} : std::vector<Figure>{all[on.figure]};
        }, {}, step == Step::Erase ? BoardView::Asks::Removal : BoardView::Asks::Figure);
        break;
    case Step::Trim:
    case Step::Extend:
        view_->ask([this](Pt at) {
            auto all = figures();
            const auto part = step_ == Step::Trim ? trimFigure(all, at, view_->touch()) : extendFigure(all, at, view_->touch());
            return part ? std::vector<Figure>{*part} : std::vector<Figure>{};
        }, {}, step == Step::Trim ? BoardView::Asks::Removal : BoardView::Asks::Figure);
        break;
    case Step::Idle:
    case Step::Angle:
    case Step::Factor:
        if (view_->tool() == BoardView::Tool::Ask) view_->setTool(BoardView::Tool::Outline);
        break;
    }
    busy_ = false;
    emit changed();
}

bool OutlineCommands::giveUp() {
    if (step_ != Step::Angle && step_ != Step::Factor) return false; // the view knows of the others
    go(Step::Idle);
    return true;
}

void OutlineCommands::start(const QString& c) {
    if (c == "?") {
        emit said(tr("L linha, A arco, REC retângulo, C círculo, F arredonda um canto, CHA chanfra, TR corta o que sobra, EX estende até a próxima linha, E apaga uma figura, DEL apaga tudo, M move, RO gira, MI espelha, SC escala, U desfaz, Z mostra tudo."), false);
        return;
    }
    if (c == "Z") {
        view_->fitToView();
        return;
    }
    if (c == "U") {
        doc_->boardStack()->undo();
        return;
    }
    if (c == "REDO") {
        doc_->boardStack()->redo();
        return;
    }
    if (c == "DEL") {
        view_->setTool(BoardView::Tool::Outline);
        go(Step::Idle);
        view_->removeOutline();
        return;
    }
    // A line half drawn stays when another command begins.
    if (step_ == Step::Pen && view_->pen().size() >= 2) view_->endPen();
    const int some = int(figures().size());
    if (!some && c != "L" && c != "A" && c != "REC" && c != "C") {
        go(Step::Idle);
        emit said(tr("Ainda não há contorno para modificar. Desenhe um com L, REC ou C."), true);
        return;
    }
    before_ = c;
    if (c == "L" || c == "A") {
        view_->setTool(BoardView::Tool::Outline); // a new one, from nothing
        go(Step::Pen);
        view_->setPenArc(c == "A");
    }
    if (c == "REC") go(Step::Corner);
    if (c == "C") go(Step::Center);
    if (c == "F") go(Step::Fillet);
    if (c == "CHA") go(Step::Chamfer);
    if (c == "TR") go(Step::Trim);
    if (c == "EX") go(Step::Extend);
    if (c == "E") go(Step::Erase);
    if (c == "M" || c == "RO" || c == "SC" || c == "MI") {
        which_ = -1;
        after_ = c == "M" ? Step::From : c == "RO" ? Step::Angle : c == "SC" ? Step::Factor : Step::MirrorFrom;
        go(some > 1 ? Step::Pick : after_);
    }
}

void OutlineCommands::begin(const QString& command) {
    if (!doc_) return;
    const bool drawing = step_ == Step::Pen && !view_->pen().empty();
    if (drawing && (command == "L" || command == "A")) return view_->setPenArc(command == "A");
    if (drawing && command == "U") return view_->penUndo();
    start(command);
}

QString OutlineCommands::active() const {
    switch (step_) {
    case Step::Idle: return {};
    case Step::Pen: return view_->penArc() ? "A" : "L";
    case Step::Center:
    case Step::Radius: return "C";
    case Step::Corner:
    case Step::Opposite: return "REC";
    case Step::Fillet: return "F";
    case Step::Chamfer: return "CHA";
    case Step::From:
    case Step::To: return "M";
    case Step::Angle: return "RO";
    case Step::Factor: return "SC";
    case Step::MirrorFrom:
    case Step::MirrorTo: return "MI";
    case Step::Erase: return "E";
    case Step::Trim: return "TR";
    case Step::Extend: return "EX";
    case Step::Pick: return after_ == Step::From ? "M" : after_ == Step::Angle ? "RO" : after_ == Step::Factor ? "SC" : "MI";
    }
    return {};
}

void OutlineCommands::run(const QString& line) {
    if (!doc_) return;
    const QString text = line.trimmed();
    if (text.isEmpty()) {
        if (step_ == Step::Idle) {
            if (!before_.isEmpty()) start(before_);
        } else if (step_ == Step::Pen) {
            view_->endPen();
        } else {
            go(Step::Idle);
        }
        return;
    }
    const QString word = text.toUpper();
    // First what the command in hand wants.
    if (step_ == Step::Pen) {
        const bool some = !view_->pen().empty();
        if (some && (word == "C" || word == "FECHAR" || word == "CLOSE")) return view_->closePen();
        if (some && commandOf(word) == "U") return view_->penUndo();
        if (commandOf(word) == "A" || commandOf(word) == "L") return view_->setPenArc(commandOf(word) == "A");
    }
    if (step_ == Step::Radius) {
        const bool across = word.startsWith('D');
        if (const auto v = number(across ? word.mid(1) : word); v && *v > 0) return take(held_ + Pt{mm(across ? *v / 2 : *v), 0});
    }
    if (step_ == Step::Fillet || step_ == Step::Chamfer) {
        if (const auto v = number(text); v && *v >= (step_ == Step::Fillet ? 0 : 0.1)) {
            (step_ == Step::Fillet ? fillet_ : chamfer_) = *v;
            emit changed();
            return;
        }
    }
    if (step_ == Step::Erase && (word == "T" || word == "TUDO" || word == "ALL")) return start("DEL");
    if (step_ == Step::Pick && (word == "T" || word == "TODAS" || word == "ALL")) return go(after_);
    if (step_ == Step::Angle)
        if (const auto v = number(text)) {
            const Pt c = middle();
            const double a = *v * M_PI / 180;
            finish(tr("Girar o contorno"), moved([&](BoardCorner& k) {
                       const double dx = double(k.at.x) - c.x, dy = double(k.at.y) - c.y;
                       k.at = {Coord(std::lround(c.x + dx * std::cos(a) + dy * std::sin(a))), Coord(std::lround(c.y - dx * std::sin(a) + dy * std::cos(a)))};
                   }));
            return;
        }
    if (step_ == Step::Factor)
        if (const auto v = number(text); v && *v > 0) {
            const Pt c = middle();
            const auto size = [&](double x) { return Coord(std::lround(std::clamp(x * *v, -2.0 * mm(kMost), 2.0 * mm(kMost)))); };
            finish(tr("Escala do contorno"), moved([&](BoardCorner& k) {
                       k = {c + Pt{size(double(k.at.x) - c.x), size(double(k.at.y) - c.y)}, k.radius >= mm(kMost) ? k.radius : size(k.radius), size(k.bend)};
                   }));
            return;
        }
    static const std::set<Step> points{Step::Pen, Step::Center, Step::Radius, Step::Corner, Step::Opposite, Step::From, Step::To, Step::MirrorFrom, Step::MirrorTo};
    if (points.count(step_))
        if (const auto at = point(text)) return take(*at);
    // Or another command.
    if (const QString c = commandOf(word); !c.isEmpty()) return start(c);
    emit said(step_ == Step::Idle ? tr("Não conheço o comando “%1”. Digite ? para ver a lista.").arg(text)
                                  : tr("Não entendi “%1”. Use 30,20 ou @30,20 ou 50<90, com ponto nos decimais.").arg(text),
              true);
}

// A point, clicked or typed.
void OutlineCommands::take(Pt at) {
    switch (step_) {
    case Step::Pen: view_->penTo(at); break;
    case Step::Center:
    case Step::Corner:
    case Step::MirrorFrom:
    case Step::From:
        held_ = at;
        go(step_ == Step::Center ? Step::Radius : step_ == Step::MirrorFrom ? Step::MirrorTo : step_ == Step::Corner ? Step::Opposite : Step::To);
        break;
    case Step::Radius:
    case Step::Opposite: {
        auto all = figures();
        all.push_back(step_ == Step::Radius ? circle(distance(held_, at)) : rectangle(around(held_, at)));
        const Box k = figureBox(all.back());
        if (std::min(k.width(), k.height()) < mm(kLeast)) {
            emit said(tooSmall(), true);
            break;
        }
        finish(tr("Desenhar figura"), std::move(all));
        break;
    }
    case Step::To: finish(tr("Mover o contorno"), shifted(at - held_)); break;
    case Step::MirrorTo:
        if (at != held_) finish(tr("Espelhar o contorno"), mirrored(at));
        break;
    case Step::Pick: {
        const auto on = nearestFigure(figures(), at);
        if (on.figure < 0 || on.distance > view_->touch()) {
            emit said(tr("Clique em cima de uma linha da figura."), true);
            break;
        }
        which_ = on.figure;
        go(after_);
        break;
    }
    // Of these more may follow; Enter ends.
    case Step::Erase: {
        auto all = figures();
        const auto on = nearestFigure(all, at);
        if (on.figure < 0 || on.distance > view_->touch()) {
            emit said(tr("Clique em cima de uma linha da figura."), true);
            break;
        }
        all.erase(all.begin() + on.figure);
        change(tr("Apagar figura"), std::move(all));
        break;
    }
    case Step::Trim: {
        auto all = figures();
        if (trimFigure(all, at, view_->touch())) change(tr("Cortar"), std::move(all));
        else emit said(tr("Clique em cima do pedaço de linha que deve sair."), true);
        break;
    }
    case Step::Extend: {
        auto all = figures();
        const auto on = nearestFigure(all, at);
        if (extendFigure(all, at, view_->touch())) change(tr("Estender"), std::move(all));
        else if (on.figure < 0 || on.distance > view_->touch()) emit said(tr("Clique em cima da linha, perto da ponta que deve crescer."), true);
        else if (all[on.figure].closed) emit said(tr("Esta figura está fechada e não tem ponta para estender."), true);
        else emit said(tr("Não há nenhuma linha no caminho desta ponta. Desenhe uma até onde ela deve chegar."), true);
        break;
    }
    case Step::Fillet:
    case Step::Chamfer: {
        auto all = figures();
        if (cut(all, at) < 0) {
            emit said(step_ == Step::Fillet ? tr("Este canto encosta num lado curvo, e o raio não vale nele.") : tr("O chanfro não cabe neste canto, ou um dos lados é curvo."), true);
            break;
        }
        change(step_ == Step::Fillet ? tr("Arredondar canto") : tr("Chanfrar canto"), std::move(all));
        break;
    }
    case Step::Idle:
    case Step::Angle:
    case Step::Factor: break;
    }
}

std::vector<Figure> OutlineCommands::figures() const { return figuresOf(doc_->board()); }

// The corner nearest to a point, rounded or cut. The ends of a line are none.
int OutlineCommands::cut(std::vector<Figure>& all, Pt near) const {
    int which = -1, corner = -1;
    double least = 1e18;
    for (int f = 0; f < int(all.size()); ++f) {
        const int n = int(all[f].corners.size()), skip = all[f].closed ? 0 : 1;
        for (int i = skip; i < n - skip; ++i)
            if (const double d = distance(all[f].corners[i].at, near); d < least) least = d, which = f, corner = i;
    }
    if (which < 0) return -1;
    auto& c = all[which].corners;
    const int n = int(c.size());
    if (step_ == Step::Chamfer) return chamferCorner(c, corner, mm(chamfer_)) ? which : -1;
    if (c[corner].bend || c[(corner + n - 1) % n].bend) return -1;
    c[corner].radius = mm(fillet_);
    return which;
}

Figure OutlineCommands::circle(double r) const {
    if (r < 1) return {};
    Board b;
    b.outline = {Coord(held_.x - r), Coord(held_.y - r), Coord(held_.x + r), Coord(held_.y + r)};
    setForm(b, BoardForm::Round);
    return {b.corners, true};
}

std::vector<Figure> OutlineCommands::moved(const std::function<void(BoardCorner&)>& to, bool onlyThem) const {
    auto all = figures();
    std::vector<Figure> them;
    for (int i = 0; i < int(all.size()); ++i) {
        if (which_ >= 0 && which_ != i) continue;
        for (auto& c : all[i].corners) to(c);
        them.push_back(all[i]);
    }
    return onlyThem ? them : all;
}

std::vector<Figure> OutlineCommands::shifted(Pt by, bool onlyThem) const {
    return moved([by](BoardCorner& c) { c.at = c.at + by; }, onlyThem);
}

// On the other side of the line from the held point to this one.
std::vector<Figure> OutlineCommands::mirrored(Pt to, bool onlyThem) const {
    const double l = std::max(1.0, distance(held_, to));
    const double ux = (double(to.x) - held_.x) / l, uy = (double(to.y) - held_.y) / l;
    return moved([&](BoardCorner& c) {
        const double dx = double(c.at.x) - held_.x, dy = double(c.at.y) - held_.y, along = dx * ux + dy * uy;
        c.at = {Coord(std::lround(held_.x + 2 * along * ux - dx)), Coord(std::lround(held_.y + 2 * along * uy - dy))};
        c.bend = -c.bend; // the order now goes the other way round
    }, onlyThem);
}

Pt OutlineCommands::middle() const {
    const auto all = figures();
    const bool edge = !doc_->board().bare;
    std::optional<Box> k;
    for (int i = 0; i < int(all.size()); ++i) {
        if (which_ >= 0 && which_ != i) continue;
        const Box one = edge && i == 0 ? doc_->board().outline : figureBox(all[i]);
        k = k ? k->united(one) : one;
    }
    return k ? k->center() : Pt{};
}

QString OutlineCommands::state() const {
    const Board& b = doc_->board();
    const QString size = QStringLiteral("%1 × %2").arg(BoardWords::millimetres(b.outline.width(), 2), BoardWords::millimetres(b.outline.height(), 2));
    const int more = int(b.figures.size());
    if (!b.bare && !more) return tr("Pronto: a placa tem %1.").arg(size);
    if (!b.bare) return tr("A maior figura fechada é a placa (%1). Ao lado dela há %n figura(s) ou linha(s) solta(s): Cortar, Estender ou Apagar resolve(m).", nullptr, more).arg(size);
    if (more) return tr("Nenhuma figura está fechada ainda. Una as pontas marcadas em vermelho com Linha, Estender ou Cortar, e ela vira a placa.");
    return tr("Tela vazia. Desenhe com L, REC ou C.");
}

void OutlineCommands::change(const QString& step, std::vector<Figure> after) {
    doc_->editBoard(step, [&](Board& b) {
        setFigures(b, std::move(after));
        return true;
    });
    emit said(state(), false);
}

void OutlineCommands::finish(const QString& step, std::vector<Figure> after) {
    for (const auto& f : after) {
        const Box k = figureBox(f);
        const auto far = [](Coord v) { return std::abs(double(v)) > 2.0 * mm(kMost); };
        if (std::max(k.width(), k.height()) < mm(kLeast) || k.width() > mm(kMost) || k.height() > mm(kMost) || far(k.x0) || far(k.y0)) {
            emit said(tooSmall(), true);
            return;
        }
    }
    go(Step::Idle);
    change(step, std::move(after));
}

QString OutlineCommands::tooSmall() { return tr("A figura ficaria menor que 0,5 mm ou grande demais. Digite outra medida."); }

} // namespace simc::ui

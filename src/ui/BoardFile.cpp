// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "BoardFile.h"

#include "simc/pcb/BoardShape.h"
#include "simc/pcb/KicadFootprint.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace simc::ui {

using namespace pcb;

namespace {

QString q(const std::string& s) { return QString::fromStdString(s); }
std::string str(const QJsonObject& o, const char* key) { return o.value(QLatin1String(key)).toString().toStdString(); }
QJsonArray point(Pt p) { return {p.x, p.y}; }
Pt point(const QJsonValue& v) { return {v.toArray().at(0).toInt(), v.toArray().at(1).toInt()}; }

QJsonObject map(const std::map<std::string, std::string>& m) {
    QJsonObject o;
    for (const auto& [k, v] : m) o[q(k)] = q(v);
    return o;
}
std::map<std::string, std::string> map(const QJsonValue& v) {
    std::map<std::string, std::string> m;
    const QJsonObject o = v.toObject();
    for (auto it = o.begin(); it != o.end(); ++it) m[it.key().toStdString()] = it.value().toString().toStdString();
    return m;
}

QString sideName(Side s) { return s == Side::Top ? QStringLiteral("cima") : QStringLiteral("baixo"); }
Side side(const QJsonObject& o) { return o.value("lado").toString() == QLatin1String("baixo") ? Side::Bottom : Side::Top; }

} // namespace

namespace {

QJsonArray cornerList(const std::vector<BoardCorner>& corners) {
    QJsonArray out;
    for (const auto& c : corners) {
        QJsonArray k{c.at.x, c.at.y, c.radius};
        if (c.bend) k.append(c.bend);
        out.append(k);
    }
    return out;
}

std::vector<BoardCorner> cornersFrom(const QJsonArray& list) {
    std::vector<BoardCorner> out;
    for (const auto& v : list) {
        const QJsonArray k = v.toArray();
        if (k.size() >= 2) out.push_back({{k[0].toInt(), k[1].toInt()}, std::max(0, k.size() > 2 ? k[2].toInt() : 0), k.size() > 3 ? k[3].toInt() : 0});
    }
    return out;
}

} // namespace

QJsonObject BoardFile::toJson(const Board& b) {
    const Rules& r = b.rules;
    const char* preset = r.preset == Rules::Preset::Factory ? "fabrica" : r.preset == Rules::Preset::HomeMade ? "caseira" : "propria";
    QJsonArray power;
    for (const auto& n : b.powerNets) power.append(q(n));
    QJsonArray parts, tracks, vias, texts;
    for (const auto& p : b.parts) {
        QJsonObject o{{"referencia", q(p.reference)}, {"tipo", q(p.kind)},        {"valor", q(p.value)},
                      {"footprint", q(p.footprint)},  {"pinos", map(p.pins)},     {"nos", map(p.padNet)},
                      {"posicao", point(p.pos)},      {"rotacao", p.rotation * 90}, {"lado", sideName(p.side)}};
        if (p.boardOnly) o["so_na_placa"] = true;
        if (p.locked) o["travada"] = true;
        if (!p.showReference) o["esconde_referencia"] = true;
        if (p.labelAt) o["posicao_referencia"] = point(*p.labelAt);
        parts.append(o);
    }
    for (const auto& t : b.tracks) {
        QJsonObject o{{"de", point(t.a)}, {"ate", point(t.b)}, {"lado", sideName(t.side)}, {"largura", t.width}, {"no", q(t.net)}};
        if (t.locked) o["travada"] = true;
        tracks.append(o);
    }
    for (const auto& v : b.vias) {
        QJsonObject o{{"posicao", point(v.pos)}, {"tamanho", v.size}, {"furo", v.drill}, {"no", q(v.net)}};
        if (v.locked) o["travada"] = true;
        vias.append(o);
    }
    for (const auto& t : b.texts)
        texts.append(QJsonObject{{"posicao", point(t.pos)}, {"texto", q(t.text)}, {"altura", t.height}, {"rotacao", t.rotation * 90}, {"lado", sideName(t.side)}});
    // The drawings made by the user go along: the file opens on any computer.
    QJsonObject drawings;
    for (const auto& p : b.parts)
        if (isOwnFootprint(p.footprint))
            if (const auto f = makeFootprint(p.footprint)) drawings[q(p.footprint)] = q(writeKicadFootprint(*f));
    QJsonObject out{{"contorno", QJsonArray{b.outline.x0, b.outline.y0, b.outline.x1, b.outline.y1}},
            {"regras", QJsonObject{{"modelo", preset}, {"trilha", r.track}, {"alimentacao", r.power}, {"distancia", r.clearance}, {"borda", r.edge},
                                   {"via", r.viaSize}, {"furo_via", r.viaDrill}, {"faces", r.layers}, {"fios_por_cima", r.jumpers}}},
            {"pecas", parts},
            {"trilhas", tracks},
            {"vias", vias},
            {"textos", texts},
            {"preenchimento", QJsonObject{{"cima", q(b.fill[0])}, {"baixo", q(b.fill[1])}}},
            {"nos_alimentacao", power},
            {"nomes_nos", map(b.netNames)}};
    if (r.copper == Side::Top) {
        QJsonObject rules = out["regras"].toObject();
        rules["face"] = sideName(r.copper);
        out["regras"] = rules;
    }
    if (!(b.limits == AutoLimits{}))
        out["automatico"] = QJsonObject{{"largura", b.limits.width}, {"altura", b.limits.height}, {"boas_praticas", b.limits.practice}};
    if (b.bare) out["sem_contorno"] = true;
    if (!b.corners.empty()) out["forma"] = cornerList(b.corners);
    if (!b.figures.empty()) {
        QJsonArray figures;
        for (const auto& f : b.figures) figures.append(QJsonObject{{"fechada", f.closed}, {"cantos", cornerList(f.corners)}});
        out["figuras"] = figures;
    }
    if (!b.currents.empty() || !(b.currentRules == CurrentRules{})) {
        QJsonObject nets;
        for (const auto& [net, c] : b.currents) {
            QJsonObject n{{"simulada", c.simulated}};
            if (c.typed) n["total"] = *c.typed;
            nets[q(net)] = n;
        }
        out["correntes"] = QJsonObject{{"fator", b.currentRules.factor}, {"aquecimento", b.currentRules.heating}, {"cobre", b.currentRules.copper}, {"nos", nets}};
    }
    if (!drawings.isEmpty()) out["encapsulamentos"] = drawings;
    return out;
}

Board BoardFile::fromJson(const QJsonObject& o) {
    Board b;
    b.started = true;
    const QJsonArray c = o.value("contorno").toArray();
    if (c.size() == 4) b.outline = {c[0].toInt(), c[1].toInt(), c[2].toInt(), c[3].toInt()};
    if (b.outline.width() <= 0 || b.outline.height() <= 0) b.outline = Board{}.outline;
    if (const QJsonObject a = o.value("automatico").toObject(); !a.isEmpty())
        b.limits = {std::max(0, a.value("largura").toInt()), std::max(0, a.value("altura").toInt()), a.value("boas_praticas").toBool(true)};
    b.bare = o.value("sem_contorno").toBool();
    const std::vector<BoardCorner> corners = cornersFrom(o.value("forma").toArray());
    for (const auto& v : o.value("figuras").toArray()) {
        Figure f{cornersFrom(v.toObject().value("cantos").toArray()), v.toObject().value("fechada").toBool()};
        if (f.corners.size() >= (f.closed ? 3u : 2u)) b.figures.push_back(std::move(f));
    }
    if (corners.size() >= 3) {
        setCorners(b, corners);
        if (b.outline.width() <= 0 || b.outline.height() <= 0) b.corners.clear(), b.outline = Board{}.outline;
    }
    const QJsonObject r = o.value("regras").toObject();
    const QString preset = r.value("modelo").toString();
    const Rules usual = preset == QLatin1String("caseira") ? Rules::homeMade() : Rules::factory();
    // Zero or less would break the router.
    auto size = [&](const char* key, int fallback, int least) { return std::max(least, r.value(QLatin1String(key)).toInt(fallback)); };
    b.rules = {preset == QLatin1String("propria") ? Rules::Preset::Custom : usual.preset,
               size("trilha", usual.track, 100),
               size("alimentacao", usual.power, 100),
               size("distancia", usual.clearance, 50),
               size("borda", usual.edge, 0),
               size("via", usual.viaSize, 300),
               size("furo_via", usual.viaDrill, 100),
               r.value("faces").toInt(usual.layers) == 1 ? 1 : 2,
               r.value("fios_por_cima").toBool(usual.jumpers),
               r.value("face").toString() == QLatin1String("cima") ? Side::Top : Side::Bottom};
    int id = 0;
    // A drawing edited by hand in the file gets another id.
    std::map<std::string, std::string> own;
    const QJsonObject drawings = o.value("encapsulamentos").toObject();
    for (auto it = drawings.begin(); it != drawings.end(); ++it)
        if (const auto f = readKicadFootprint(it.value().toString().toStdString())) own[it.key().toStdString()] = registerFootprint(f->footprint);
    for (const auto& v : o.value("pecas").toArray()) {
        const QJsonObject p = v.toObject();
        BoardPart part;
        part.id = ++id;
        part.reference = str(p, "referencia");
        part.kind = str(p, "tipo");
        part.value = str(p, "valor");
        part.footprint = str(p, "footprint");
        if (const auto it = own.find(part.footprint); it != own.end()) part.footprint = it->second;
        part.pins = map(p.value("pinos"));
        part.padNet = map(p.value("nos"));
        part.pos = point(p.value("posicao"));
        part.rotation = (p.value("rotacao").toInt() / 90) & 3;
        part.side = side(p);
        part.boardOnly = p.value("so_na_placa").toBool();
        part.locked = p.value("travada").toBool();
        part.showReference = !p.value("esconde_referencia").toBool();
        if (p.contains("posicao_referencia")) part.labelAt = point(p.value("posicao_referencia"));
        b.parts.push_back(std::move(part));
    }
    for (const auto& v : o.value("trilhas").toArray()) {
        const QJsonObject t = v.toObject();
        b.tracks.push_back({++id, side(t), point(t.value("de")), point(t.value("ate")), std::max(50, t.value("largura").toInt(b.rules.track)),
                            str(t, "no"), t.value("travada").toBool()});
    }
    for (const auto& v : o.value("vias").toArray()) {
        const QJsonObject t = v.toObject();
        b.vias.push_back({++id, point(t.value("posicao")), std::max(200, t.value("tamanho").toInt(b.rules.viaSize)),
                          std::max(100, t.value("furo").toInt(b.rules.viaDrill)), str(t, "no"), t.value("travada").toBool()});
    }
    for (const auto& v : o.value("textos").toArray()) {
        const QJsonObject t = v.toObject();
        b.texts.push_back({++id, point(t.value("posicao")), str(t, "texto"), std::max(500, t.value("altura").toInt(1500)),
                           (t.value("rotacao").toInt() / 90) & 3, side(t)});
    }
    const QJsonObject fill = o.value("preenchimento").toObject();
    b.fill[0] = str(fill, "cima");
    b.fill[1] = str(fill, "baixo");
    for (const auto& n : o.value("nos_alimentacao").toArray()) b.powerNets.insert(n.toString().toStdString());
    b.netNames = map(o.value("nomes_nos"));
    const QJsonObject currents = o.value("correntes").toObject();
    b.currentRules = {std::clamp(currents.value("fator").toDouble(2), 1.0, 100.0), std::clamp(currents.value("aquecimento").toDouble(10), 1.0, 100.0),
                      std::clamp(currents.value("cobre").toDouble(35), 5.0, 500.0)};
    const QJsonObject nets = currents.value("nos").toObject();
    for (auto it = nets.begin(); it != nets.end(); ++it) {
        const QJsonObject n = it.value().toObject();
        NetCurrent c;
        c.simulated = std::fabs(n.value("simulada").toDouble());
        if (n.contains("total")) c.typed = std::fabs(n.value("total").toDouble());
        b.currents[it.key().toStdString()] = c;
    }
    return b;
}

} // namespace simc::ui

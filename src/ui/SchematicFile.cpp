// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "SchematicFile.h"

#include "Brand.h"

#include "simc/core/BoxPart.h"

#include "simc/core/Semiconductors.h"

#include "simc/core/ComponentFactory.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace simc::ui {

namespace {

QJsonObject boxToJson(const BoxDefinition& d) {
    QJsonArray pins;
    for (const auto& p : d.pins) {
        QJsonObject pin{{"nome", QString::fromStdString(p.name)},
                        {"funcao", QString::fromStdString(p.function)},
                        {"liga", QString::fromStdString(p.target)},
                        {"lado", QString(QChar(p.side))}};
        if (p.number > 0) pin["numero"] = p.number;
        if (p.mayFloat) pin["pode_ficar_solto"] = true;
        pins.append(pin);
    }
    QJsonObject o{{"titulo", QString::fromStdString(d.title)},
                  {"subtitulo", QString::fromStdString(d.subtitle)},
                  {"pinos", pins}};
    if (d.behavior == BoxDefinition::Behavior::Microcontroller) {
        o["comportamento"] = QStringLiteral("microcontrolador");
        o["chip"] = QString::fromStdString(d.chip);
        o["clock"] = d.clock;
        o["programa"] = QString::fromStdString(d.program);
        o["passo"] = d.syncStep;
        o["led_placa"] = QString::fromStdString(d.boardLed);
        if (d.boardLedKind != BoxDefinition::LedKind::ToGnd)
            o["led_tipo"] = d.boardLedKind == BoxDefinition::LedKind::Rgb ? QStringLiteral("rgb") : QStringLiteral("vcc");
        o["regulador"] = d.regulator;
        o["adc"] = d.adc;
    } else {
        o["comportamento"] = QStringLiteral("subcircuito");
        o["modelo_nome"] = QString::fromStdString(d.modelName);
        o["modelo_texto"] = QString::fromStdString(d.modelText);
    }
    return o;
}

BoxDefinition boxFromJson(const QJsonObject& o) {
    BoxDefinition d;
    d.title = o.value("titulo").toString().toStdString();
    d.subtitle = o.value("subtitulo").toString().toStdString();
    for (const auto& v : o.value("pinos").toArray()) {
        const QJsonObject p = v.toObject();
        const QString side = p.value("lado").toString(QStringLiteral("L"));
        d.pins.push_back({p.value("nome").toString().toStdString(), p.value("funcao").toString().toStdString(),
                          p.value("liga").toString().toStdString(), side.isEmpty() ? 'L' : side[0].toLatin1(),
                          p.value("numero").toInt(0), p.value("pode_ficar_solto").toBool(false)});
    }
    if (o.value("comportamento").toString() == QLatin1String("subcircuito")) {
        d.behavior = BoxDefinition::Behavior::Subcircuit;
        d.modelName = o.value("modelo_nome").toString().toStdString();
        d.modelText = o.value("modelo_texto").toString().toStdString();
    } else {
        d.chip = o.value("chip").toString(QStringLiteral("atmega328p")).toStdString();
        d.clock = o.value("clock").toDouble(16e6);
        d.program = o.value("programa").toString().toStdString();
        d.syncStep = o.value("passo").toDouble(50e-6);
        d.boardLed = o.value("led_placa").toString().toStdString();
        const QString led = o.value("led_tipo").toString();
        d.boardLedKind = led == QLatin1String("rgb")   ? BoxDefinition::LedKind::Rgb
                         : led == QLatin1String("vcc") ? BoxDefinition::LedKind::ToVcc
                                                       : BoxDefinition::LedKind::ToGnd;
        d.regulator = o.value("regulador").toBool();
        d.adc = o.value("adc").toBool(true);
    }
    return d;
}
constexpr const char* kFormat = "simcircuito-esquema";
// 2: precision levels change the simulation (Phase 5); parts may carry
// their offered levels ("niveis") and datasheet limits ("limites").
constexpr int kVersion = 2;

QString tr(const char* s) { return QCoreApplication::translate("simc::ui::SchematicFile", s); }

QJsonArray point(GridPoint p) { return QJsonArray{p.x, p.y}; }
GridPoint point(const QJsonValue& v) {
    const QJsonArray a = v.toArray();
    return {a.at(0).toInt(), a.at(1).toInt()};
}

const char* precisionName(PrecisionLevel p) {
    switch (p) {
    case PrecisionLevel::Basic: return "basico";
    case PrecisionLevel::Intermediate: return "intermediario";
    case PrecisionLevel::Advanced: return "avancado";
    }
    return "basico";
}
PrecisionLevel precisionFrom(const QString& s) {
    if (s == QLatin1String("intermediario")) return PrecisionLevel::Intermediate;
    if (s == QLatin1String("avancado")) return PrecisionLevel::Advanced;
    return PrecisionLevel::Basic;
}
} // namespace

QByteArray SchematicFile::toJson(const Schematic& s) {
    QJsonArray parts;
    for (const auto& p : s.parts()) {
        QJsonObject params;
        for (const auto& info : p.component->parameters())
            if (auto v = p.component->parameter(info.key)) params[QString::fromStdString(info.key)] = *v;
        // Keep parameter order explicit: some depend on others (pulse
        // frequency must be set before duty cycle).
        QJsonArray order;
        for (const auto& info : p.component->parameters()) order.append(QString::fromStdString(info.key));
        QJsonObject lib;
        if (!p.component->libraryId().empty())
            lib = QJsonObject{{"componente", QString::fromStdString(p.component->libraryId())},
                              {"variante", QString::fromStdString(p.component->variantId())}};
        QJsonArray levels;
        for (int l = 0; l < 3; ++l)
            if (p.component->supports(PrecisionLevel(l))) levels.append(precisionName(PrecisionLevel(l)));
        QJsonObject limits;
        for (const auto& [k, v] : p.component->limits()) limits[QString::fromStdString(k)] = v;
        QJsonObject partObj{
            {"biblioteca", lib},
            {"tipo", QString::fromStdString(p.component->kindId())},
            {"referencia", QString::fromStdString(p.component->reference())},
            {"posicao", point(p.placement.pos)},
            {"rotacao", p.placement.rotation * 90},
            {"espelhado", p.placement.mirrored},
            {"precisao", precisionName(p.component->precision())},
            {"parametros", params},
            {"ordem_parametros", order},
        };
        if (levels.size() < 3) partObj["niveis"] = levels;
        if (!limits.isEmpty()) partObj["limites"] = limits;
        QJsonObject spreads;
        for (const auto& [k, mm] : p.component->spreads())
            spreads[QString::fromStdString(k)] = QJsonArray{mm.first, mm.second};
        if (!spreads.isEmpty()) partObj["faixas"] = spreads;
        // An imported model goes with the drawing, so it opens the same on
        // this computer (the file of the user, not something to share).
        if (const auto* sc = dynamic_cast<const Semiconductor*>(p.component.get()); sc && sc->externalModel())
            partObj["modelo_externo"] = QJsonObject{{"nome", QString::fromStdString(sc->externalModel()->name)},
                                                    {"subckt", sc->externalModel()->subckt},
                                                    {"texto", QString::fromStdString(sc->externalModel()->text)}};
        if (const auto* box = dynamic_cast<const BoxPart*>(p.component.get()))
            partObj["definicao"] = boxToJson(box->definition());
        parts.append(partObj);
    }
    QJsonArray wires;
    for (const auto& w : s.wires()) {
        QJsonArray pts;
        for (const auto& pt : w.points) pts.append(point(pt));
        wires.append(pts);
    }
    QJsonArray labels;
    for (const auto& l : s.labels()) {
        QJsonObject o{{"posicao", point(l.pos)}, {"texto", QString::fromStdString(l.text)}};
        if (l.rotation) o.insert("rotacao", l.rotation * 90);
        labels.append(o);
    }
    QJsonArray probes;
    for (const auto& pr : s.probes()) {
        const char* type = pr.kind == ProbeKind::Voltage   ? "tensao"
                           : pr.kind == ProbeKind::Current ? "corrente"
                           : pr.kind == ProbeKind::DmmPlus ? "multimetro+"
                                                           : "multimetro-";
        QJsonObject o{{"tipo", type}, {"posicao", point(pr.pos)}};
        if (pr.kind == ProbeKind::Current) o["componente"] = QString::fromStdString(pr.partReference);
        probes.append(o);
    }
    const QJsonObject root{{"formato", kFormat}, {"versao", kVersion},  {"componentes", parts},
                           {"fios", wires},      {"rotulos", labels},   {"pontas", probes}};
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool SchematicFile::fromJson(const QByteArray& data, Schematic& out, QString* error) {
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &pe);
    auto fail = [error](const QString& why) {
        if (error) *error = why;
        return false;
    };
    if (doc.isNull()) return fail(tr("O arquivo não é um JSON válido (%1).").arg(pe.errorString()));
    const QJsonObject root = doc.object();
    if (root.value("formato").toString() != QLatin1String(kFormat))
        return fail(tr("Este arquivo não é um circuito do %1.").arg(Brand::name()));
    if (root.value("versao").toInt() > kVersion)
        return fail(tr("O circuito foi salvo por uma versão mais nova do %1. Atualize o programa.").arg(Brand::name()));

    Schematic s;
    for (const auto& v : root.value("componentes").toArray()) {
        const QJsonObject o = v.toObject();
        auto c = ComponentFactory::create(o.value("tipo").toString().toStdString(),
                                          o.value("referencia").toString().toStdString());
        if (!c) return fail(tr("Tipo de componente desconhecido: %1.").arg(o.value("tipo").toString()));
        if (auto* box = dynamic_cast<BoxPart*>(c.get()); box && o.contains("definicao"))
            box->setDefinition(boxFromJson(o.value("definicao").toObject()));
        const QJsonObject params = o.value("parametros").toObject();
        QStringList order;
        for (const auto& k : o.value("ordem_parametros").toArray()) order << k.toString();
        if (order.isEmpty()) order = params.keys();
        for (const auto& key : order)
            if (params.contains(key)) c->setParameter(key.toStdString(), params.value(key).toDouble());
        if (o.contains("niveis")) {
            std::vector<PrecisionLevel> levels;
            for (const auto& l : o.value("niveis").toArray()) levels.push_back(precisionFrom(l.toString()));
            c->setSupportedLevels(levels);
        }
        const QJsonObject limits = o.value("limites").toObject();
        for (auto it = limits.begin(); it != limits.end(); ++it) c->setLimit(it.key().toStdString(), it.value().toDouble());
        if (const QJsonObject ext = o.value("modelo_externo").toObject(); !ext.isEmpty())
            if (auto* sc = dynamic_cast<Semiconductor*>(c.get()))
                sc->setExternalModel(Semiconductor::ExternalModel{ext.value("nome").toString().toStdString(),
                                                                  ext.value("subckt").toBool(),
                                                                  ext.value("texto").toString().toStdString()});
        const QJsonObject spreads = o.value("faixas").toObject();
        for (auto it = spreads.begin(); it != spreads.end(); ++it) {
            const QJsonArray mm = it.value().toArray();
            if (mm.size() == 2) c->setSpread(it.key().toStdString(), mm[0].toDouble(), mm[1].toDouble());
        }
        // Before version 2 the level did not change the simulation and every
        // part was saved as "basico": keep using all its parameters.
        if (o.contains("precisao") && (root.value("versao").toInt() >= 2 || o.value("precisao").toString() != QLatin1String("basico")))
            c->setPrecision(precisionFrom(o.value("precisao").toString()));
        const QJsonObject lib = o.value("biblioteca").toObject();
        if (!lib.isEmpty())
            c->setLibraryRef(lib.value("componente").toString().toStdString(), lib.value("variante").toString().toStdString());
        Placement pl;
        pl.pos = point(o.value("posicao"));
        pl.rotation = (o.value("rotacao").toInt() / 90) % 4;
        pl.mirrored = o.value("espelhado").toBool();
        s.addPart(std::move(c), pl);
    }
    for (const auto& v : root.value("fios").toArray()) {
        std::vector<GridPoint> pts;
        for (const auto& p : v.toArray()) pts.push_back(point(p));
        s.addWire(pts);
    }
    for (const auto& v : root.value("rotulos").toArray()) {
        const QJsonObject o = v.toObject();
        s.addLabel(point(o.value("posicao")), o.value("texto").toString().toStdString(),
                   o.value("rotacao").toInt() / 90);
    }
    for (const auto& v : root.value("pontas").toArray()) {
        const QJsonObject o = v.toObject();
        Probe pr;
        const QString type = o.value("tipo").toString();
        pr.kind = type == QLatin1String("corrente")      ? ProbeKind::Current
                  : type == QLatin1String("multimetro+") ? ProbeKind::DmmPlus
                  : type == QLatin1String("multimetro-") ? ProbeKind::DmmMinus
                                                         : ProbeKind::Voltage;
        pr.pos = point(o.value("posicao"));
        pr.partReference = o.value("componente").toString().toStdString();
        s.addProbe(pr);
    }
    out = std::move(s);
    return true;
}

bool SchematicFile::save(const Schematic& s, const QString& path, QString* error) {
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = tr("Não foi possível gravar em %1: %2.").arg(path, f.errorString());
        return false;
    }
    f.write(toJson(s));
    if (!f.commit()) {
        if (error) *error = tr("Não foi possível gravar em %1: %2.").arg(path, f.errorString());
        return false;
    }
    return true;
}

bool SchematicFile::load(Schematic& out, const QString& path, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = tr("Não foi possível abrir %1: %2.").arg(path, f.errorString());
        return false;
    }
    return fromJson(f.readAll(), out, error);
}

} // namespace simc::ui

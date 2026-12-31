// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "simc/library/Library.h"

#include "simc/core/Text.h"

#include "simc/core/ComponentFactory.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Units.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <unistd.h>

namespace simc::library {

namespace {

std::string quote(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        default: out += c;
        }
    }
    return out + "\"";
}

std::string number(double v) {
    // TOML floats need a dot or exponent; toSpiceNumber gives plain numbers.
    std::string s = toSpiceNumber(v);
    if (s.find_first_of(".eE") == std::string::npos && s.find("inf") == std::string::npos) s += ".0";
    return s;
}

std::string str(const toml::table& t, const char* key) { return t[key].value_or(std::string()); }

std::string readText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

std::optional<double> Variant::parameter(const std::string& key) const {
    for (const auto& [k, v] : parameters)
        if (k == key) return v;
    return std::nullopt;
}

bool Variant::hasFootprintFile() const {
    const fs::path p = footprint;
    return p.extension() == ".kicad_mod" && p.filename() == p;
}

bool Variant::informed(const std::string& key) const {
    return std::find(notInformed.begin(), notInformed.end(), key) == notInformed.end();
}

std::vector<VariantDiff> compareVariants(const Variant& a, const Variant& b) {
    std::vector<VariantDiff> out;
    auto add = [&](const std::string& key, std::optional<double> x, std::optional<double> y) {
        for (const auto& d : out)
            if (d.key == key) return;
        const bool differs = x.has_value() != y.has_value() ||
                             (x && y && std::fabs(*x - *y) > 1e-12 * std::max(std::fabs(*x), std::fabs(*y)));
        out.push_back({key, x, y, differs});
    };
    auto val = [](const Variant& v, const std::string& k) { return v.informed(k) ? v.parameter(k) : std::nullopt; };
    for (const auto& [k, _] : a.parameters) add(k, val(a, k), val(b, k));
    for (const auto& [k, _] : b.parameters) add(k, val(a, k), val(b, k));
    auto lim = [](const Variant& v, const std::string& k) -> std::optional<double> {
        const auto it = v.limits.find(k);
        return it != v.limits.end() ? std::optional<double>(it->second) : std::nullopt;
    };
    for (const char* k : {"vmax", "imax", "pmax", "tjmax"})
        if (a.limits.count(k) || b.limits.count(k)) add(std::string("limite:") + k, lim(a, k), lim(b, k));
    return out;
}

std::optional<int> levelIndex(const std::string& name) {
    if (name == "basico") return 0;
    if (name == "intermediario") return 1;
    if (name == "avancado") return 2;
    return std::nullopt;
}

const Variant* ComponentDef::variant(const std::string& vid) const {
    if (variants.empty()) return nullptr;
    for (const auto& v : variants)
        if (!vid.empty() && v.id == vid) return &v;
    for (const auto& v : variants)
        if (v.isDefault) return &v;
    return &variants.front();
}

std::string makeId(const std::string& name) {
    // Strip accents of the common Portuguese letters, keep [a-z0-9-].
    static const std::pair<const char*, char> accents[] = {
        {"á", 'a'}, {"à", 'a'}, {"â", 'a'}, {"ã", 'a'}, {"é", 'e'}, {"ê", 'e'}, {"í", 'i'}, {"ó", 'o'},
        {"ô", 'o'}, {"õ", 'o'}, {"ú", 'u'}, {"ü", 'u'}, {"ç", 'c'}, {"Á", 'a'}, {"É", 'e'}, {"Í", 'i'},
        {"Ó", 'o'}, {"Ú", 'u'}, {"Ç", 'c'}, {"Ã", 'a'}, {"Õ", 'o'}, {"Â", 'a'}, {"Ê", 'e'}, {"Ô", 'o'}};
    std::string s = name;
    for (const auto& [from, to] : accents) {
        for (size_t pos; (pos = s.find(from)) != std::string::npos;) s.replace(pos, std::strlen(from), 1, to);
    }
    std::string id;
    for (unsigned char c : s) {
        if (std::isalnum(c)) id += static_cast<char>(std::tolower(c));
        else if (!id.empty() && id.back() != '-') id += '-';
    }
    while (!id.empty() && id.back() == '-') id.pop_back();
    return id.empty() ? std::string("componente") : id;
}

std::optional<ComponentDef> readComponent(const fs::path& folder, std::string* error) {
    const fs::path file = folder / "componente.toml";
    toml::table t;
    try {
        t = toml::parse_file(file.string());
    } catch (const toml::parse_error& e) {
        if (error) {
            std::ostringstream ss;
            ss << file.string() << ":" << e.source().begin.line << ": " << e.description();
            *error = ss.str();
        }
        return std::nullopt;
    }
    ComponentDef d;
    d.folder = folder;
    d.id = folder.filename().string();
    d.format = static_cast<int>(t["formato"].value_or(int64_t{1}));
    d.name = str(t, "nome");
    d.category = str(t, "categoria");
    d.description = str(t, "descricao");
    d.author = str(t, "autor");
    d.version = str(t, "versao");
    d.license = str(t, "licenca");
    d.base = str(t, "base");
    d.modelFile = str(t, "modelo");
    d.modelName = str(t, "modelo_nome");
    d.modelSubckt = str(t, "modelo_tipo") == "subckt";
    if (!d.modelFile.empty() && fs::path(d.modelFile).is_relative()) d.modelText = readText(folder / d.modelFile);
    d.symbolFile = str(t, "simbolo");
    if (const auto* levels = t["niveis"].as_array())
        for (const auto& l : *levels)
            if (auto v = l.value<std::string>()) d.levels.push_back(*v);
    if (const auto* o = t["origem"].as_table()) {
        d.origin.type = str(*o, "tipo");
        d.origin.manufacturer = str(*o, "fabricante");
        d.origin.url = str(*o, "url");
        d.origin.license = str(*o, "licenca_informada");
    }
    if (const auto* vars = t["variantes"].as_array()) {
        for (const auto& node : *vars) {
            const auto* vt = node.as_table();
            if (!vt) continue;
            Variant v;
            v.id = str(*vt, "id");
            v.isDefault = (*vt)["padrao"].value_or(false);
            v.manufacturer = str(*vt, "fabricante");
            v.partNumber = str(*vt, "part_number");
            v.package = str(*vt, "encapsulamento");
            v.datasheetRevision = str(*vt, "revisao_datasheet");
            v.datasheet = str(*vt, "datasheet");
            v.footprint = str(*vt, "footprint");
            // Only a file of this folder, never a path to somewhere else.
            if (v.hasFootprintFile()) {
                std::ifstream in(folder / v.footprint, std::ios::binary);
                v.footprintText.assign(std::istreambuf_iterator<char>(in), {});
            }
            if (const auto* pads = (*vt)["footprint_pinos"].as_table())
                for (const auto& [k, val] : *pads)
                    if (auto x = val.value<std::string>()) v.footprintPins[std::string(k.str())] = *x;
            if (const auto* params = (*vt)["parametros"].as_table())
                for (const auto& [k, val] : *params)
                    if (auto x = val.value<double>()) v.parameters.emplace_back(std::string(k.str()), *x);
            // Keep the order written in the file.
            std::sort(v.parameters.begin(), v.parameters.end(), [&](const auto& a, const auto& b) {
                const auto* params = (*vt)["parametros"].as_table();
                return params->get(a.first)->source().begin.line < params->get(b.first)->source().begin.line;
            });
            if (const auto* pins = (*vt)["pinos"].as_table())
                for (const auto& [k, val] : *pins)
                    if (auto x = val.value<std::string>()) v.pinMap[std::string(k.str())] = *x;
            if (const auto* lims = (*vt)["limites"].as_table())
                for (const auto& [k, val] : *lims)
                    if (auto x = val.value<double>()) v.limits[std::string(k.str())] = *x;
            if (const auto* ni = (*vt)["nao_informados"].as_array())
                for (const auto& n : *ni)
                    if (auto x = n.value<std::string>()) v.notInformed.push_back(*x);
            if (const auto* det = (*vt)["detalhes"].as_table())
                for (const auto& [k, node] : *det) {
                    const auto* dt = node.as_table();
                    if (!dt) continue;
                    ParamDetail pd;
                    if (auto x = (*dt)["min"].value<double>()) pd.min = *x;
                    if (auto x = (*dt)["max"].value<double>()) pd.max = *x;
                    pd.condition = str(*dt, "condicao");
                    pd.source = str(*dt, "origem");
                    v.details[std::string(k.str())] = pd;
                }
            d.variants.push_back(std::move(v));
        }
    }
    if (const auto* bx = t["caixa"].as_table()) {
        BoxDefinition b;
        b.title = str(*bx, "titulo");
        b.subtitle = str(*bx, "subtitulo");
        b.behavior = d.base == "subckt" ? BoxDefinition::Behavior::Subcircuit : BoxDefinition::Behavior::Microcontroller;
        if (auto x = (*bx)["chip"].value<std::string>()) b.chip = *x;
        if (auto x = (*bx)["clock"].value<double>()) b.clock = *x;
        if (auto x = (*bx)["fuse_baixo"].value<std::int64_t>()) b.lowFuse = *x < 0 ? -1 : int(*x & 0xFF);
        b.program = str(*bx, "programa");
        if (auto x = (*bx)["passo"].value<double>()) b.syncStep = *x;
        b.boardLed = str(*bx, "led_placa");
        const std::string led = str(*bx, "led_tipo");
        b.boardLedKind = led == "rgb"   ? BoxDefinition::LedKind::Rgb
                         : led == "vcc" ? BoxDefinition::LedKind::ToVcc
                                        : BoxDefinition::LedKind::ToGnd;
        b.regulator = (*bx)["regulador"].value_or(false);
        b.adc = (*bx)["adc"].value_or(true);
        if (const auto* pins = (*bx)["pinos"].as_array())
            for (const auto& node : *pins) {
                const auto* pt = node.as_table();
                if (!pt) continue;
                const std::string side = str(*pt, "lado");
                b.pins.push_back({str(*pt, "nome"), str(*pt, "funcao"), str(*pt, "liga"), side.empty() ? 'L' : side[0],
                                  int((*pt)["numero"].value_or(int64_t{0})), (*pt)["pode_ficar_solto"].value_or(false)});
                if (const auto* at = (*pt)["posicao"].as_array(); at && at->size() == 2)
                    b.pins.back().at = GridPoint{int(at->get(0)->value_or(0.0)), int(at->get(1)->value_or(0.0))};
            }
        b.ownSymbol = (*bx)["simbolo_desenhado"].value_or(false);
        b.showPinNames = (*bx)["mostra_nomes"].value_or(true);
        b.showPinNumbers = (*bx)["mostra_numeros"].value_or(true);
        if (const auto* drawing = (*bx)["desenho"].as_array())
            for (const auto& node : *drawing) {
                const auto* one = node.as_table();
                if (!one) continue;
                SymbolStroke s;
                if (const auto* points = (*one)["pontos"].as_array())
                    for (const auto& p : *points)
                        if (const auto* xy = p.as_array(); xy && xy->size() == 2) s.points.push_back({xy->get(0)->value_or(0.0), xy->get(1)->value_or(0.0)});
                s.filled = (*one)["preenchido"].value_or(false);
                s.text = str(*one, "texto");
                s.size = (*one)["tamanho"].value_or(1.0);
                if (readStrokeKind(str(*one, "tipo"), s)) b.drawing.push_back(std::move(s));
            }
        b.modelName = d.modelName;
        b.modelText = d.modelText;
        d.box = std::move(b);
    }
    if (d.name.empty()) d.name = d.id;
    if (d.base.empty()) {
        if (error) *error = file.string() + ": " + translate("Core", "falta o campo \"base\" (o tipo que o componente simula).");
        return std::nullopt;
    }
    return d;
}

const char* strokeName(SymbolStroke::Kind kind) {
    switch (kind) {
    case SymbolStroke::Kind::Line: return "linha";
    case SymbolStroke::Kind::Rect: return "retangulo";
    case SymbolStroke::Kind::Ellipse: return "elipse";
    case SymbolStroke::Kind::Arc: return "arco";
    case SymbolStroke::Kind::Text: return "texto";
    }
    return "linha";
}

bool readStrokeKind(const std::string& name, SymbolStroke& s) {
    using K = SymbolStroke::Kind;
    bool known = false;
    for (K k : {K::Line, K::Rect, K::Ellipse, K::Arc, K::Text})
        if (name == strokeName(k)) s.kind = k, known = true;
    // Written by hand, the file may hold anything.
    for (const auto& p : s.points)
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || std::abs(p.x) > 500 || std::abs(p.y) > 500) return false;
    if (!std::isfinite(s.size) || s.size < 0.2 || s.size > 50) s.size = 1.0;
    const size_t n = s.points.size();
    return known && (s.kind == K::Line ? n >= 2 && n <= 2000 : n == (s.kind == K::Text ? 1u : s.kind == K::Arc ? 3u : 2u));
}

void setFootprint(Variant& v, const std::string& footprint, const std::map<std::string, std::string>& pins) {
    const bool drawing = !footprint.empty() && footprint[0] == '(';
    v.footprint = drawing ? "footprint.kicad_mod" : footprint;
    v.footprintText = drawing ? footprint : std::string();
    v.footprintPins = pins;
}

std::string footprintOf(const Variant& v) { return v.hasFootprintFile() ? v.footprintText : v.footprint; }

std::string toToml(const ComponentDef& d) {
    std::ostringstream o;
    o << "# Componente do PiscaLab. Formato: docs/formato-biblioteca.md\n";
    o << "formato = " << d.format << "\n";
    o << "nome = " << quote(d.name) << "\n";
    o << "categoria = " << quote(d.category) << "\n";
    o << "descricao = " << quote(d.description) << "\n";
    o << "autor = " << quote(d.author) << "\n";
    if (!d.version.empty()) o << "versao = " << quote(d.version) << "\n";
    o << "licenca = " << quote(d.license) << "\n";
    o << "base = " << quote(d.base) << "\n";
    o << "niveis = [";
    for (size_t i = 0; i < d.levels.size(); ++i) o << (i ? ", " : "") << quote(d.levels[i]);
    o << "]\n";
    if (!d.modelFile.empty()) {
        o << "modelo = " << quote(d.modelFile) << "          # arquivo SPICE seu (fica só no seu computador)\n";
        o << "modelo_nome = " << quote(d.modelName) << "\n";
        o << "modelo_tipo = " << quote(d.modelSubckt ? "subckt" : "model") << "\n";
    }
    if (!d.symbolFile.empty()) o << "simbolo = " << quote(d.symbolFile) << "\n";
    if (d.box) {
        const BoxDefinition& b = *d.box;
        o << "\n[caixa] # símbolo em caixa, pinos e comportamento (docs/formato-biblioteca.md)\n";
        o << "titulo = " << quote(b.title) << "\n";
        o << "subtitulo = " << quote(b.subtitle) << "\n";
        if (b.behavior == BoxDefinition::Behavior::Microcontroller) {
            o << "chip = " << quote(b.chip) << "\n";
            o << "clock = " << number(b.clock) << "\n";
            if (b.lowFuse >= 0) o << "fuse_baixo = " << b.lowFuse << " # de onde vem o clock (CKSEL, CKDIV8)\n";
            o << "programa = " << quote(b.program) << " # .hex/.elf inicial; vazio = o usuário escolhe\n";
            o << "passo = " << number(b.syncStep) << " # passo de sincronização com o circuito (s)\n";
            o << "led_placa = " << quote(b.boardLed) << "\n";
            if (b.boardLedKind != BoxDefinition::LedKind::ToGnd)
                o << "led_tipo = " << quote(b.boardLedKind == BoxDefinition::LedKind::Rgb ? "rgb" : "vcc") << "\n";
            o << "regulador = " << (b.regulator ? "true" : "false") << "\n";
            o << "adc = " << (b.adc ? "true" : "false") << "\n";
        }
        if (b.ownSymbol) {
            o << "simbolo_desenhado = true\n";
            if (!b.showPinNames) o << "mostra_nomes = false\n";
            if (!b.showPinNumbers) o << "mostra_numeros = false\n";
            for (const auto& s : b.drawing) {
                o << "\n[[caixa.desenho]]\n";
                o << "tipo = " << quote(strokeName(s.kind)) << "\n";
                o << "pontos = [";
                for (size_t i = 0; i < s.points.size(); ++i)
                    o << (i ? ", " : "") << "[" << number(s.points[i].x) << ", " << number(s.points[i].y) << "]";
                o << "]\n";
                if (s.filled) o << "preenchido = true\n";
                if (s.kind == SymbolStroke::Kind::Text) o << "texto = " << quote(s.text) << "\ntamanho = " << number(s.size) << "\n";
            }
        }
        for (const auto& p : b.pins) {
            o << "\n[[caixa.pinos]]\n";
            o << "nome = " << quote(p.name) << "\n";
            o << "funcao = " << quote(p.function) << "\n";
            o << "liga = " << quote(p.target) << "\n";
            o << "lado = " << quote(std::string(1, p.side)) << "\n";
            if (p.number > 0) o << "numero = " << p.number << "\n";
            if (p.mayFloat) o << "pode_ficar_solto = true\n";
            if (p.at) o << "posicao = [" << p.at->x << ", " << p.at->y << "]\n";
        }
    }
    o << "\n[origem]\n";
    o << "tipo = " << quote(d.origin.type) << "\n";
    o << "fabricante = " << quote(d.origin.manufacturer) << "\n";
    o << "url = " << quote(d.origin.url) << "\n";
    o << "licenca_informada = " << quote(d.origin.license) << "\n";
    for (const auto& v : d.variants) {
        o << "\n[[variantes]]\n";
        o << "id = " << quote(v.id) << "\n";
        o << "padrao = " << (v.isDefault ? "true" : "false") << "\n";
        o << "fabricante = " << quote(v.manufacturer) << "\n";
        o << "part_number = " << quote(v.partNumber) << "\n";
        o << "encapsulamento = " << quote(v.package) << "\n";
        o << "revisao_datasheet = " << quote(v.datasheetRevision) << "\n";
        o << "datasheet = " << quote(v.datasheet) << "\n";
        o << "footprint = " << quote(v.footprint) << "\n";
        if (!v.notInformed.empty()) {
            o << "nao_informados = [";
            for (size_t i = 0; i < v.notInformed.size(); ++i) o << (i ? ", " : "") << quote(v.notInformed[i]);
            o << "] # o datasheet não traz: o modelo usa o padrão do SPICE\n";
        }
        o << "\n[variantes.parametros]\n";
        for (const auto& [k, val] : v.parameters) o << k << " = " << number(val) << "\n";
        o << "\n[variantes.pinos] # pino do símbolo = pino do modelo\n";
        for (const auto& [k, val] : v.pinMap) o << quote(k) << " = " << quote(val) << "\n";
        if (!v.footprintPins.empty()) {
            o << "\n[variantes.footprint_pinos] # pino do símbolo = furo da placa\n";
            for (const auto& [k, val] : v.footprintPins) o << quote(k) << " = " << quote(val) << "\n";
        }
        if (!v.limits.empty()) {
            o << "\n[variantes.limites] # valores máximos do datasheet\n";
            for (const auto& [k, val] : v.limits) o << k << " = " << number(val) << "\n";
        }
        for (const auto& [k, pd] : v.details) {
            o << "\n[variantes.detalhes." << k << "]\n";
            if (pd.min) o << "min = " << number(*pd.min) << "\n";
            if (pd.max) o << "max = " << number(*pd.max) << "\n";
            if (!pd.condition.empty()) o << "condicao = " << quote(pd.condition) << "\n";
            if (!pd.source.empty()) o << "origem = " << quote(pd.source) << "\n";
        }
    }
    return o.str();
}

bool writeComponent(const ComponentDef& given, const fs::path& folder, std::string* error) {
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec) {
        if (error) *error = folder.string() + ": " + ec.message();
        return false;
    }
    ComponentDef def = given;
    // The initial program of a microcontroller goes inside the package, so
    // the folder (and its .zip) works on another computer.
    if (def.box && !def.box->program.empty() && fs::path(def.box->program).is_absolute() &&
        fs::exists(def.box->program, ec)) {
        const fs::path src = def.box->program;
        const fs::path dst = folder / src.filename();
        if (!fs::equivalent(src, dst, ec)) fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            if (error) *error = dst.string() + ": " + ec.message();
            return false;
        }
        def.box->program = src.filename().string();
    }
    std::ofstream out(folder / "componente.toml", std::ios::binary | std::ios::trunc);
    out << toToml(def);
    if (!out) {
        if (error) *error = (folder / "componente.toml").string() + ": " + translate("Core", "não foi possível gravar.");
        return false;
    }
    if (!def.modelFile.empty() && !def.modelText.empty() && fs::path(def.modelFile).is_relative()) {
        std::ofstream model(folder / def.modelFile, std::ios::binary | std::ios::trunc);
        model << def.modelText;
        if (def.modelText.back() != '\n') model << "\n";
        if (!model) {
            if (error) *error = (folder / def.modelFile).string() + ": " + translate("Core", "não foi possível gravar.");
            return false;
        }
    }
    for (const auto& v : def.variants) {
        if (v.footprintText.empty() || !v.hasFootprintFile()) continue;
        const fs::path file = folder / v.footprint;
        std::ofstream drawing(file, std::ios::binary | std::ios::trunc);
        drawing << v.footprintText;
        if (!drawing) {
            if (error) *error = file.string() + ": " + translate("Core", "não foi possível gravar.");
            return false;
        }
    }
    return true;
}

std::unique_ptr<Component> instantiate(const ComponentDef& def, const std::string& variantId,
                                       const std::string& reference) {
    auto c = ComponentFactory::create(def.base, reference);
    if (!c) return nullptr;
    if (auto* box = dynamic_cast<BoxPart*>(c.get()); box && def.box) {
        BoxDefinition b = *def.box;
        if (b.behavior == BoxDefinition::Behavior::Subcircuit) {
            b.modelName = def.modelName;
            b.modelText = def.modelText;
        } else if (!b.program.empty() && fs::path(b.program).is_relative() && !def.folder.empty()) {
            // A program shipped inside the package folder.
            b.program = (def.folder / b.program).string();
        }
        if (const Variant* v = def.variant(variantId); v && !v->footprint.empty()) {
            b.footprint = footprintOf(*v);
            b.footprintPins = v->footprintPins;
        }
        box->setDefinition(std::move(b));
    }
    const Variant* v = def.variant(variantId);
    std::vector<PrecisionLevel> levels;
    for (const auto& l : def.levels)
        if (const auto i = levelIndex(l)) levels.push_back(PrecisionLevel(*i));
    c->setSupportedLevels(levels);
    // Start at the highest level the component offers, up to intermediate
    // (advanced is a choice of the user).
    if (!levels.empty() && !c->supports(c->precision())) c->setPrecision(c->effectivePrecision());
    // An imported model is the advanced level: start there.
    if (!def.modelText.empty() && c->supports(PrecisionLevel::Advanced)) c->setPrecision(PrecisionLevel::Advanced);
    if (v) {
        for (const auto& [k, val] : v->parameters)
            if (v->informed(k)) c->setParameter(k, val);
        for (const auto& [k, val] : v->limits) c->setLimit(k, val);
        // Min/max from the datasheet: the range Monte Carlo draws from. With
        // only one corner, the typical value is the other.
        for (const auto& [k, det] : v->details) {
            if (!det.min && !det.max) continue;
            const auto typ = v->informed(k) ? v->parameter(k) : std::nullopt;
            const auto lo = det.min ? det.min : typ, hi = det.max ? det.max : typ;
            if (lo && hi && *hi > *lo) c->setSpread(k, *lo, *hi);
        }
        // Symbol-to-model pin map, when the variant gives one.
        if (!v->pinMap.empty()) {
            std::vector<int> order(c->pinCount(), -1);
            bool ok = true;
            for (const auto& [symbolPin, modelPin] : v->pinMap) {
                const int s = c->pinIndex(symbolPin);
                const int m = std::atoi(modelPin.c_str()) - 1;
                if (s < 0 || m < 0 || m >= c->pinCount()) ok = false;
                else order[m] = s;
            }
            if (ok) c->setModelPinOrder(order);
        }
    }
    if (!def.modelText.empty() && !def.modelName.empty())
        if (auto* s = dynamic_cast<Semiconductor*>(c.get()))
            s->setExternalModel(Semiconductor::ExternalModel{def.modelName, def.modelSubckt, def.modelText});
    c->setLibraryRef(def.id, v ? v->id : std::string());
    return c;
}

Library Library::load(const fs::path& root, bool readOnly) {
    Library lib;
    lib.root = root;
    lib.readOnly = readOnly;
    lib.name = root.filename().string();
    std::error_code ec;
    if (fs::exists(root / "biblioteca.toml", ec)) {
        try {
            const toml::table t = toml::parse_file((root / "biblioteca.toml").string());
            if (auto n = t["nome"].value<std::string>()) lib.name = *n;
            lib.description = str(t, "descricao");
            lib.license = str(t, "licenca");
        } catch (const toml::parse_error& e) {
            lib.problems.push_back((root / "biblioteca.toml").string() + ": " + std::string(e.description()));
        }
    }
    std::vector<fs::path> folders;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory() && fs::exists(it->path() / "componente.toml")) folders.push_back(it->path());
    std::sort(folders.begin(), folders.end());
    for (const auto& f : folders) {
        std::string err;
        if (auto d = readComponent(f, &err)) lib.components.push_back(std::move(*d));
        else lib.problems.push_back(err);
    }
    return lib;
}

Paths Paths::standard() {
    Paths p;
    const char* home = std::getenv("HOME");
    const fs::path homeDir = home ? fs::path(home) : fs::path("/tmp");
    const char* xdgData = std::getenv("XDG_DATA_HOME");
    const char* xdgConfig = std::getenv("XDG_CONFIG_HOME");
    p.userData = (xdgData && *xdgData ? fs::path(xdgData) : homeDir / ".local" / "share") / SIMC_APP_ID;
    p.config = (xdgConfig && *xdgConfig ? fs::path(xdgConfig) : homeDir / ".config") / SIMC_APP_ID / "bibliotecas.toml";

    // Basic library: environment override, next to an installed binary,
    // the install prefix, or the source tree (development builds).
    std::vector<fs::path> candidates;
    if (const char* env = std::getenv("SIMC_BASIC_LIBRARY")) candidates.emplace_back(env);
    char exe[4096];
    const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0) {
        exe[n] = '\0';
        candidates.push_back(fs::path(exe).parent_path().parent_path() / "share" / SIMC_APP_ID / "biblioteca-basica");
    }
    candidates.push_back(fs::path(SIMC_INSTALL_DATA_DIR) / SIMC_APP_ID / "biblioteca-basica");
    candidates.push_back(fs::path("/usr/share") / SIMC_APP_ID / "biblioteca-basica");
    candidates.push_back(fs::path(SIMC_SOURCE_DATA_DIR) / "biblioteca-basica");
    for (const auto& c : candidates) {
        std::error_code ec;
        if (fs::exists(c / "biblioteca.toml", ec)) {
            p.basicLibrary = c;
            break;
        }
    }
    if (p.basicLibrary.empty()) p.basicLibrary = candidates.back();
    return p;
}

// --- LibraryManager ----------------------------------------------------------

LibraryManager::LibraryManager(Paths paths) : paths_(std::move(paths)) {}

void LibraryManager::load() {
    libraries_.clear();
    struct Item { fs::path root; bool active; };
    std::vector<Item> items;
    bool basicListed = false;
    std::error_code ec;
    if (fs::exists(paths_.config, ec)) {
        try {
            const toml::table t = toml::parse_file(paths_.config.string());
            if (const auto* list = t["biblioteca"].as_array())
                for (const auto& node : *list)
                    if (const auto* bt = node.as_table()) {
                        std::string path = str(*bt, "caminho");
                        if (path == "basica") {
                            basicListed = true;
                            items.push_back({paths_.basicLibrary, (*bt)["ativa"].value_or(true)});
                        } else if (!path.empty()) {
                            items.push_back({fs::path(path), (*bt)["ativa"].value_or(true)});
                        }
                    }
        } catch (const toml::parse_error&) {
            items.clear(); // unreadable configuration: fall back to the defaults
        }
    }
    if (items.empty()) {
        items.push_back({paths_.userLibrary(), true});
        items.push_back({paths_.basicLibrary, true});
        basicListed = true;
    }
    if (!basicListed) items.push_back({paths_.basicLibrary, true});
    for (const auto& it : items) {
        const bool basic = it.root == paths_.basicLibrary;
        Library lib = fs::exists(it.root, ec) ? Library::load(it.root, basic) : Library{};
        lib.root = it.root;
        lib.readOnly = basic;
        lib.basic = basic;
        lib.active = it.active;
        if (lib.name.empty() || lib.name == it.root.filename().string()) {
            if (basic && lib.name.empty()) lib.name = "Básica (comunidade)";
            if (it.root == paths_.userLibrary()) lib.name = "Minha biblioteca";
            if (lib.name.empty()) lib.name = it.root.filename().string();
        }
        libraries_.push_back(std::move(lib));
    }
    ensureUserLibraryListed();
}

void LibraryManager::ensureUserLibraryListed() {
    for (const auto& l : libraries_)
        if (l.root == paths_.userLibrary()) return;
    Library mine;
    mine.root = paths_.userLibrary();
    mine.name = "Minha biblioteca";
    std::error_code ec;
    if (fs::exists(mine.root, ec)) {
        mine = Library::load(mine.root, false);
        mine.name = "Minha biblioteca";
    }
    libraries_.insert(libraries_.begin(), std::move(mine));
}

std::vector<LibraryManager::Resolved> LibraryManager::components() const {
    std::vector<Resolved> out;
    std::set<std::string> seen;
    for (int i = 0; i < int(libraries_.size()); ++i) {
        if (!libraries_[i].active) continue;
        for (const auto& c : libraries_[i].components)
            if (seen.insert(c.id).second) out.push_back({&c, i});
    }
    return out;
}

std::optional<LibraryManager::Resolved> LibraryManager::find(const std::string& id) const {
    for (int i = 0; i < int(libraries_.size()); ++i) {
        if (!libraries_[i].active) continue;
        for (const auto& c : libraries_[i].components)
            if (c.id == id) return Resolved{&c, i};
    }
    return std::nullopt;
}

std::vector<std::pair<std::string, int>> LibraryManager::shadowed() const {
    std::vector<std::pair<std::string, int>> out;
    std::set<std::string> seen;
    for (int i = 0; i < int(libraries_.size()); ++i) {
        if (!libraries_[i].active) continue;
        for (const auto& c : libraries_[i].components)
            if (!seen.insert(c.id).second) out.emplace_back(c.id, i);
    }
    return out;
}

void LibraryManager::setActive(int index, bool active) {
    if (index >= 0 && index < int(libraries_.size())) libraries_[index].active = active;
}

bool LibraryManager::move(int index, int delta) {
    const int to = index + delta;
    if (index < 0 || to < 0 || index >= int(libraries_.size()) || to >= int(libraries_.size())) return false;
    std::swap(libraries_[index], libraries_[to]);
    return true;
}

bool LibraryManager::createLibrary(const fs::path& root, const std::string& name, std::string* error) {
    std::error_code ec;
    if (fs::exists(root / "biblioteca.toml", ec)) return addExisting(root, error);
    fs::create_directories(root, ec);
    if (ec) {
        if (error) *error = root.string() + ": " + ec.message();
        return false;
    }
    std::ofstream out(root / "biblioteca.toml");
    out << "# Biblioteca do PiscaLab. Formato: docs/formato-biblioteca.md\n"
        << "formato = 1\nnome = " << quote(name) << "\ndescricao = \"\"\nlicenca = \"\"\n";
    if (!out) {
        if (error) *error = root.string() + ": " + translate("Core", "não foi possível criar a biblioteca.");
        return false;
    }
    out.close();
    insertBelowUserLibrary(Library::load(root, false));
    return true;
}

bool LibraryManager::addExisting(const fs::path& root, std::string* error) {
    std::error_code ec;
    if (!fs::is_directory(root, ec)) {
        if (error) *error = fillText(translate("Core", "%1 não é uma pasta."), {root.string()});
        return false;
    }
    for (const auto& l : libraries_)
        if (fs::equivalent(l.root, root, ec)) {
            if (error) *error = translate("Core", "Essa pasta já está na lista.");
            return false;
        }
    insertBelowUserLibrary(Library::load(root, false));
    return true;
}

void LibraryManager::insertBelowUserLibrary(Library lib) {
    // New libraries go right after "Minha biblioteca" (as in telas/Imagem 7).
    auto at = libraries_.begin();
    for (auto it = libraries_.begin(); it != libraries_.end(); ++it)
        if (it->root == paths_.userLibrary()) at = it + 1;
    libraries_.insert(at, std::move(lib));
}

bool LibraryManager::ensureUserLibraryFolder(std::string* error) {
    const fs::path root = paths_.userLibrary();
    std::error_code ec;
    if (fs::exists(root / "biblioteca.toml", ec)) return true;
    fs::create_directories(root, ec);
    std::ofstream out(root / "biblioteca.toml");
    out << "# Biblioteca do PiscaLab. Formato: docs/formato-biblioteca.md\n"
        << "formato = 1\nnome = \"Minha biblioteca\"\n"
        << "descricao = \"Componentes criados por você. Ficam só no seu computador.\"\nlicenca = \"\"\n";
    if (!out) {
        if (error) *error = root.string() + ": " + translate("Core", "não foi possível criar a pasta da Minha biblioteca.");
        return false;
    }
    return true;
}

void LibraryManager::reloadUserLibrary() {
    const fs::path root = paths_.userLibrary();
    for (auto& l : libraries_)
        if (l.root == root) {
            const bool active = l.active;
            l = Library::load(root, false);
            l.name = "Minha biblioteca";
            l.active = active;
        }
}

bool LibraryManager::removeFromList(int index) {
    if (index < 0 || index >= int(libraries_.size())) return false;
    if (libraries_[index].basic || libraries_[index].root == paths_.userLibrary()) return false;
    libraries_.erase(libraries_.begin() + index);
    return true;
}

bool LibraryManager::saveToUserLibrary(ComponentDef def, std::string* error) {
    const fs::path root = paths_.userLibrary();
    std::error_code ec;
    if (!ensureUserLibraryFolder(error)) return false;
    if (def.id.empty()) def.id = makeId(def.name);
    // Never overwrite: a new name gets -2, -3...
    std::string id = def.id;
    for (int n = 2; fs::exists(root / id, ec); ++n) id = def.id + "-" + std::to_string(n);
    def.id = id;
    if (!writeComponent(def, root / id, error)) return false;
    reloadUserLibrary();
    return true;
}

bool LibraryManager::saveToLibrary(ComponentDef def, int index, std::string* error, std::string* savedId) {
    if (index < 0 || index >= int(libraries_.size()) || libraries_[index].readOnly || libraries_[index].basic) {
        if (error) *error = translate("Core", "essa biblioteca é somente leitura");
        return false;
    }
    if (libraries_[index].root == paths_.userLibrary() && !ensureUserLibraryFolder(error)) return false;
    const fs::path root = libraries_[index].root;
    std::error_code ec;
    if (def.id.empty()) def.id = makeId(def.name);
    std::string id = def.id;
    for (int n = 2; fs::exists(root / id, ec); ++n) id = def.id + "-" + std::to_string(n);
    def.id = id;
    if (!writeComponent(def, root / id, error)) return false;
    if (savedId) *savedId = id;
    load();
    return true;
}

bool LibraryManager::saveConfig(std::string* error) const {
    std::error_code ec;
    fs::create_directories(paths_.config.parent_path(), ec);
    std::ofstream out(paths_.config, std::ios::trunc);
    out << "# Lista de bibliotecas do PiscaLab, em ordem de prioridade (1 = primeira).\nformato = 1\n";
    for (const auto& l : libraries_) {
        out << "\n[[biblioteca]]\ncaminho = " << quote(l.basic ? std::string("basica") : l.root.string())
            << "\nativa = " << (l.active ? "true" : "false") << "\n";
    }
    if (!out) {
        if (error) *error = paths_.config.string() + ": " + translate("Core", "não foi possível gravar.");
        return false;
    }
    return true;
}

} // namespace simc::library

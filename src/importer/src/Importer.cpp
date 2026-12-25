// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "simc/importer/Importer.h"

#include "simc/core/Text.h"

#include "simc/core/Circuit.h"
#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Sources.h"
#include "simc/sim/NgspiceEngine.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
#include <sstream>

namespace simc::importer {

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}
std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::toupper(c)); });
    return s;
}

std::vector<std::string> tokens(const std::string& line) {
    // Splits on blanks, commas and parentheses ("D(Is=1n" -> "D", "Is=1n").
    std::vector<std::string> out;
    std::string cur;
    for (char ch : line) {
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == '(' || ch == ')' || ch == ',') {
            if (!cur.empty()) out.push_back(cur), cur.clear();
        } else cur += ch;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

bool contains(const std::string& hay, const char* needle) { return hay.find(needle) != std::string::npos; }

// A physical line plus its "+" continuations, as one logical statement.
struct Statement {
    std::string text;               // joined, for parsing
    std::vector<std::string> lines; // as in the file
};
} // namespace

ScanResult scanSpice(const std::string& text) {
    ScanResult out;
    std::vector<Statement> stmts;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string low = lower(line);
        if (contains(low, "encrypt") || contains(low, "$cdnencstart")) out.encrypted = true;
        std::size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos) continue;
        if (line[first] == '*') {
            // Comments: does the vendor warn about the pin order?
            const bool pins = contains(low, "pin") || contains(low, "pino") || contains(low, "node");
            const bool order = contains(low, "order") || contains(low, "package") || contains(low, "pinout") ||
                               contains(low, "differ") || contains(low, "not ") || contains(low, "encapsul") ||
                               contains(low, "ordem");
            if (pins && order) out.pinNotes.push_back(line.substr(first + 1 == line.size() ? first : first + 1));
            if (!stmts.empty()) stmts.back().lines.push_back(line);
            continue;
        }
        if (line[first] == '+' && !stmts.empty()) {
            stmts.back().text += " " + line.substr(first + 1);
            stmts.back().lines.push_back(line);
            continue;
        }
        // Inline comments (";" and "$ ") are not part of the statement.
        std::string body = line.substr(first);
        for (const char* mark : {";", " $ "})
            if (auto p = body.find(mark); p != std::string::npos) body = body.substr(0, p);
        stmts.push_back({body, {line}});
    }

    // Walk the statements: top-level .model and .subckt ... .ends blocks.
    for (std::size_t i = 0; i < stmts.size(); ++i) {
        const auto t = tokens(stmts[i].text);
        if (t.empty()) continue;
        const std::string kw = lower(t[0]);
        if (kw == ".include" || kw == ".inc" || (kw == ".lib" && t.size() >= 2 && t.size() <= 3 &&
                                                  (contains(t[1], ".") || contains(t[1], "/")))) {
            out.includes.push_back(stmts[i].text);
            continue;
        }
        if (kw == ".model" && t.size() >= 3) {
            FoundModel m;
            m.kind = FoundModel::Kind::Model;
            m.name = t[1];
            m.type = upper(t[2]);
            m.lines = stmts[i].lines;
            out.models.push_back(std::move(m));
            continue;
        }
        if (kw == ".subckt" && t.size() >= 2) {
            FoundModel m;
            m.kind = FoundModel::Kind::Subckt;
            m.name = t[1];
            for (std::size_t k = 2; k < t.size(); ++k) {
                const std::string tl = lower(t[k]);
                if (tl == "params:" || contains(tl, "=")) break;
                m.nodes.push_back(t[k]);
            }
            int depth = 0;
            for (; i < stmts.size(); ++i) {
                const auto tt = tokens(stmts[i].text);
                const std::string k = tt.empty() ? std::string() : lower(tt[0]);
                for (const auto& l : stmts[i].lines) m.lines.push_back(l);
                if (k == ".subckt") ++depth;
                if (k == ".ends" && --depth == 0) break;
            }
            out.models.push_back(std::move(m));
        }
    }
    return out;
}

std::string modelText(const ScanResult& scan, int index) {
    if (index < 0 || index >= int(scan.models.size())) return {};
    std::vector<int> chosen{index};
    std::set<int> seen{index};
    // Blocks used by the chosen one (by name, any depth).
    for (std::size_t c = 0; c < chosen.size(); ++c) {
        std::set<std::string> used;
        for (const auto& l : scan.models[std::size_t(chosen[c])].lines)
            if (l.find_first_not_of(" \t") != std::string::npos && l[l.find_first_not_of(" \t")] != '*')
                for (const auto& tok : tokens(l)) used.insert(lower(tok));
        for (int k = 0; k < int(scan.models.size()); ++k)
            if (!seen.count(k) && used.count(lower(scan.models[std::size_t(k)].name))) {
                seen.insert(k);
                chosen.push_back(k);
            }
    }
    std::string out;
    // Dependencies first, the chosen block last.
    for (auto it = chosen.rbegin(); it != chosen.rend(); ++it)
        for (const auto& l : scan.models[std::size_t(*it)].lines) out += l + "\n";
    if (!out.empty()) out.pop_back();
    return out;
}

std::string suggestedBase(const FoundModel& m) {
    if (m.kind == FoundModel::Kind::Subckt) return {};
    const std::string t = m.type;
    if (t == "D") return "diode";
    if (t == "NPN") return "npn";
    if (t == "PNP") return "pnp";
    if (t == "NMOS" || t == "VDMOS") return "nmos";
    if (t == "PMOS") return "pmos";
    if (t == "NJF") return "njf";
    if (t == "PJF") return "pjf";
    return {};
}

namespace {
// Current into the anode-side pin with +volts through 1 kΩ, the other
// junction pin grounded. Pins of other kinds are tied to the driven pin.
std::optional<double> drive(const Component& part, const std::vector<std::string>& high, const std::string& low,
                            double volts, std::string* error) {
    Circuit c;
    auto& v = c.add<VoltageSource>("VT", DcWave{volts});
    auto& r = c.add<Resistor>("RT", 1e3);
    auto& g = c.add<Ground>();
    auto clone = part.clone();
    clone->setReference("DUT");
    clone->setPrecision(PrecisionLevel::Advanced);
    auto& d = c.adopt(std::move(clone));
    c.connect(v.pin(0), r.pin(0));
    c.connect(v.pin(1), g.pin(0));
    for (const auto& h : high) c.connect(r.pin(1), d.pin(h));
    c.connect(d.pin(low), g.pin(0));
    c.setNetLabel(r.pin(1), "drv");
    Diagnostics diag;
    const Netlist nl = NetlistGenerator::generate(c, OpAnalysis{}, diag);
    const auto res = NgspiceEngine::instance().run(nl);
    const auto vd = res.opVoltage("drv");
    if (!res.ok() || !vd) {
        if (error) {
            for (const auto& it : res.diagnostics.items())
                if (it.severity == Severity::Error) {
                    *error = it.detail.empty() ? it.subject : it.detail;
                    break;
                }
            if (error->empty()) {
                std::istringstream log(res.log);
                std::string l;
                while (std::getline(log, l))
                    if (lower(l).find("error") != std::string::npos) {
                        *error = l;
                        break;
                    }
            }
            if (error->empty()) *error = translate("Core", "o simulador não conseguiu rodar o modelo");
        }
        return std::nullopt;
    }
    return (volts - *vd) / 1e3;
}
} // namespace

PolarityResult polarityTest(const Component& part) {
    PolarityResult r;
    std::vector<std::string> high;
    std::string low;
    double sign = 1.0;
    const std::string t = part.typeId();
    if (t == "diode") {
        high = {"A"};
        low = "K";
    } else if (t == "npn" || t == "pnp") {
        high = {"B", "C"};
        low = "E";
        if (t == "pnp") sign = -1.0;
    } else {
        r.supported = false;
        return r;
    }
    std::string err;
    const auto fwd = drive(part, high, low, sign * 1.0, &err);
    const auto rev = fwd ? drive(part, high, low, -sign * 1.0, &err) : std::nullopt;
    if (!fwd || !rev) {
        r.error = err;
        return r;
    }
    r.ran = true;
    r.forward = std::fabs(*fwd);
    r.reverse = std::fabs(*rev);
    // Conducting: well above leakage (10 µA through 1 kΩ is 10 mV drop).
    r.ok = r.forward > 10e-6 && r.forward > 100 * r.reverse;
    r.reversed = r.reverse > 10e-6 && r.reverse > 100 * r.forward;
    return r;
}

} // namespace simc::importer

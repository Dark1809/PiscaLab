// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "simc/modelgen/DatasheetText.h"

#include "simc/core/Units.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <regex>

namespace simc::modelgen {

namespace {

// UTF-8 symbols to plain ASCII so the patterns stay simple.
std::string normalise(std::string s) {
    static const std::pair<const char*, const char*> map[] = {
        {"\xC2\xB5", "u"},     {"\xCE\xBC", "u"},     {"\xEF\x81\xAD", "u"},   {"\xCE\xA9", "Ohm"},
        {"\xE2\x84\xA6", "Ohm"}, {"\xEF\x81\x97", "Ohm"}, {"\xC2\xB0", "deg"},     {"\xC2\xBA", "deg"},
        {"\xE2\x84\x83", "degC"}, {"\xE2\x88\x92", "-"}, {"\xE2\x80\x93", "-"},   {"\xE2\x80\x94", "-"},
        {"\xE2\x80\xA6", " to "}, {"\xC2\xA0", " "},     {"\xEF\xBC\x9D", "="},   {"\t", " "}};
    for (const auto& [from, to] : map)
        for (std::size_t p = s.find(from); p != std::string::npos; p = s.find(from, p + std::strlen(to)))
            s.replace(p, std::strlen(from), to);
    return s;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// std::stod follows LC_NUMERIC (a pt_BR desktop expects a comma), so
// numbers go through the locale-independent parser of core.
std::optional<double> number(std::string t) {
    std::replace(t.begin(), t.end(), ',', '.');
    if (!t.empty() && t.front() == '+') t.erase(0, 1);
    // Forms people type but a PDF does not mean as a value: "4k7", "3V3" and
    // "E3" there are part numbers and names.
    static const std::regex plain(R"(^[-]?[0-9.]+([eE][-+]?[0-9]+)?[^0-9]*$)");
    if (!std::regex_match(t, plain)) return std::nullopt;
    return parseValue(t);
}

struct Unit {
    char base = 0; // 'V','A','W','C','F','s','O'
    double factor = 1;
};

std::optional<Unit> unitOf(const std::string& text) {
    static const std::regex re(R"(^(k|K|M|m|u|n|p)?(Ohms?|deg\.?\s?C|V|A|W|F|f|s|S|C|sec)(dc|DC|\(DC\)|rms)?[.,;]?$)");
    std::smatch m;
    if (!std::regex_match(text, m, re)) return std::nullopt;
    const std::string p = m[1], u = m[2];
    Unit r;
    if (u[0] == 'O') r.base = 'O';
    else if (u[0] == 'd' || u == "C") r.base = 'C';
    else if (u == "f") r.base = 'F';
    else if (u == "S" || u == "sec") r.base = 's';
    else r.base = u[0];
    // "S" alone is siemens and "f" alone is a frequency; as a time or a
    // capacitance they always carry a prefix.
    if (p.empty() && (u == "S" || u == "f")) return std::nullopt;
    if (r.base == 'C') return p.empty() ? std::optional<Unit>(r) : std::nullopt;
    if (p == "k" || p == "K") r.factor = 1e3;
    else if (p == "M") r.factor = 1e6;
    else if (p == "m") r.factor = 1e-3;
    else if (p == "u") r.factor = 1e-6;
    else if (p == "n") r.factor = 1e-9;
    else if (p == "p") r.factor = 1e-12;
    return r;
}

const char* const kNumber = R"([-+]?\s?\d+(?:[.,]\d+)?)";

struct Token {
    std::string text;
    double x0, y0, x1, y1;
    double cx() const { return 0.5 * (x0 + x1); }
    double cy() const { return 0.5 * (y0 + y1); }
    double h() const { return y1 - y0; }
};

struct Row {
    std::vector<Token> tokens;
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    double cy = 0, h = 0; // of the main (largest) text
};

std::string join(const std::vector<Token>& t, double from, double to) {
    std::string s;
    for (const auto& k : t)
        if (k.cx() >= from && k.cx() < to) s += (s.empty() ? "" : " ") + k.text;
    return s;
}

// Words to rows. A subscript is a smaller word slightly below and right
// next to its letter ("V" + "RRM"), so it is glued back: "VRRM".
std::vector<Row> makeRows(const std::vector<TextWord>& words) {
    std::vector<Token> all;
    for (const auto& w : words) {
        std::string t = normalise(w.text);
        t.erase(0, t.find_first_not_of(' ') == std::string::npos ? t.size() : t.find_first_not_of(' '));
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (!t.empty() && w.y1 > w.y0) all.push_back({t, w.x0, w.y0, w.x1, w.y1});
    }
    // Symbol fonts report boxes twice as tall as the text, which would pull
    // the rows above and below together: back to the usual height.
    std::vector<double> heights;
    for (const auto& t : all) heights.push_back(t.h());
    if (!heights.empty()) {
        std::nth_element(heights.begin(), heights.begin() + std::ptrdiff_t(heights.size() / 2), heights.end());
        const double usual = heights[heights.size() / 2];
        for (auto& t : all)
            if (t.h() > 1.6 * usual && t.text.size() <= 4) {
                const double c = t.cy();
                t.y0 = c - usual / 2;
                t.y1 = c + usual / 2;
            }
    }
    // Large text first: a row is placed by its main text, then subscripts join.
    std::vector<std::size_t> order(all.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) { return all[a].h() > all[b].h() + 0.8; });
    std::vector<Row> rows;
    for (std::size_t i : order) {
        const Token& t = all[i];
        Row* best = nullptr;
        double bestD = 1e9;
        for (auto& r : rows) {
            const double d = std::fabs(r.cy - t.cy());
            const double limit = t.h() < 0.85 * r.h ? 0.62 * r.h : 0.4 * std::min(r.h, t.h());
            if (d <= limit && d < bestD) best = &r, bestD = d;
        }
        if (!best) {
            rows.push_back({});
            best = &rows.back();
            best->cy = t.cy();
            best->h = t.h();
        }
        best->tokens.push_back(t);
    }
    for (auto& r : rows) {
        std::sort(r.tokens.begin(), r.tokens.end(), [](const Token& a, const Token& b) { return a.x0 < b.x0; });
        std::vector<Token> glued;
        for (const auto& t : r.tokens) {
            const bool sub = !glued.empty() && t.h() < 0.9 * r.h && t.x0 - glued.back().x1 < 0.16 * r.h &&
                             std::isalpha((unsigned char)glued.back().text.front()) && glued.back().text.size() <= 6;
            const bool same = !glued.empty() && t.x0 - glued.back().x1 < 0.04 * r.h && t.x0 - glued.back().x1 > -0.3 * r.h &&
                              glued.back().text.size() <= 3 && t.h() >= 0.9 * r.h && glued.back().h() < 0.9 * r.h;
            if (sub || same) {
                glued.back().text += t.text;
                glued.back().x1 = std::max(glued.back().x1, t.x1);
            } else {
                glued.push_back(t);
            }
        }
        r.tokens = std::move(glued);
        for (const auto& t : r.tokens) {
            r.x0 = std::min(r.x0, t.x0);
            r.x1 = std::max(r.x1, t.x1);
            r.y0 = std::min(r.y0, t.y0);
            r.y1 = std::max(r.y1, t.y1);
        }
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.cy < b.cy; });
    return rows;
}

enum class ColKind { Min, Typ, Max, Value, Part, Unit, Symbol, Other };
struct Column {
    ColKind kind;
    double x0, x1;
    std::string part;
    double cx() const { return 0.5 * (x0 + x1); }
};

bool looksLikePart(const std::string& t) {
    static const std::regex re(R"(^(?:[1-3]N\d{3,4}[A-Z]{0,4}|(?:BC|BD|BF|BS|BAT|BAV|BAS|BAW|BUZ|IRF|IRL|IRLZ|IRFZ|TIP|MJE?|MPSA?|PN|MMBT|MMBD|PMBT|SS|SB|SR|SK|UF|FR|HER|MUR|MBR|ES|US|RS|J|MPF|FDN|FQP|AO|SI|Si|DMN|NDS|FDV)\d{2,5}[A-Z]{0,4}(?:[/-][A-Z]{0,3}\d{0,4}[A-Z]{0,3})*)[,:;]?$)");
    return std::regex_match(t, re);
}

std::string cleanPart(std::string t) {
    while (!t.empty() && (t.back() == ',' || t.back() == ':' || t.back() == ';')) t.pop_back();
    return t;
}

std::optional<ColKind> headerWord(std::string t) {
    t = lower(t);
    while (!t.empty() && (t.back() == '.' || t.back() == ':' || t.back() == ')')) t.pop_back();
    if (t == "min" || t == "minimum") return ColKind::Min;
    if (t == "typ" || t == "typical" || t == "typ.(1") return ColKind::Typ;
    if (t == "max" || t == "maximum") return ColKind::Max;
    if (t == "value" || t == "values" || t == "rating" || t == "ratings" || t == "limit" || t == "limits") return ColKind::Value;
    if (t == "unit" || t == "units") return ColKind::Unit;
    if (t == "symbol" || t == "sym" || t == "symbols") return ColKind::Symbol;
    if (t == "parameter" || t == "parameters" || t == "characteristic" ||
        t == "characteristics" || t == "conditions" || t == "condition" || t == "test" || t == "part" || t == "type")
        return ColKind::Other;
    return std::nullopt;
}

// A header has the value columns and "Unit" (or a line with Min and Max).
std::vector<Column> headerOf(const Row& r) {
    std::vector<Column> cols;
    int minmax = 0, units = 0, value = 0, parts = 0, other = 0;
    for (const auto& t : r.tokens) {
        if (looksLikePart(t.text)) {
            cols.push_back({ColKind::Part, t.x0, t.x1, cleanPart(t.text)});
            ++parts;
            continue;
        }
        const auto k = headerWord(t.text);
        if (!k) {
            // A number in the row: data, not a header.
            if (std::regex_match(t.text, std::regex(std::string("^") + kNumber + "$"))) return {};
            continue;
        }
        cols.push_back({*k, t.x0, t.x1, {}});
        minmax += *k == ColKind::Min || *k == ColKind::Typ || *k == ColKind::Max;
        units += *k == ColKind::Unit;
        value += *k == ColKind::Value;
        other += *k == ColKind::Other || *k == ColKind::Symbol;
    }
    const bool ok = minmax >= 2 || (units && (minmax || value || parts)) || (parts >= 2 && other);
    if (!ok) return {};
    // "Rating" on the left is the name of the parameter ("Rating | Symbol | Value | Unit").
    if (value > 1 || (value && minmax))
        for (auto& c : cols)
            if (c.kind == ColKind::Value && (minmax || &c == &cols.front())) c.kind = ColKind::Other;
    // "Rating | Symbol | 1N4001 | 1N4002 | Unit": the part numbers are the columns.
    if (parts >= 2)
        for (auto& c : cols)
            if (c.kind == ColKind::Value) c.kind = ColKind::Other;
    if (parts && (minmax || value) && parts < 2)
        cols.erase(std::remove_if(cols.begin(), cols.end(), [](const Column& c) { return c.kind == ColKind::Part; }), cols.end());
    return cols;
}

struct Rule {
    const char* key;
    int rank; // lower is the better source of the key
    std::regex symbol, name;
    char unit;           // 0 = no unit
    double low, high;    // plausible range
    bool continues;      // rows below without a symbol are more conditions
    const char* current; // name of the current in the condition
    const char* voltage;
};

std::regex sym(const char* pattern) {
    // A symbol, not a test condition ("VR = 20 V").
    return std::regex(std::string("(?:^|[\\s,/(])(?:") + pattern + ")(?![A-Za-z(])(?!\\s*=)");
}
std::regex name(const char* pattern) { return std::regex(pattern, std::regex::icase); }

const std::vector<Rule>& rulesFor(DeviceKind kind) {
    static const Rule power = {"pmax", 0, sym(R"(P\s?(?:tot|TOT|D|d|C|V)|P\s?\(?AV\)?)"), name("power dissipation"), 'W', 1e-3, 2e3, false, "", ""};
    static const Rule tj = {"tjmax", 0, sym(R"(T\s?(?:j|J|JMAX|jmax|j\(max\)|J\(max\)))"), name("junction temperature"), 'C', 60, 400, false, "", ""};
    static const std::vector<Rule> diode = {
        {"vmax", 0, sym(R"(V\s?RRM)"), name("^(?!.*non.{0,3}repetitive).*repetitive (?:peak )?reverse voltage"), 'V', 1, 2e4, false, "", ""},
        {"vmax", 1, sym(R"(V\s?(?:RWM|RM|DC))"), name("working peak reverse"), 'V', 1, 2e4, false, "", ""},
        {"vmax", 2, sym(R"(V\s?R)"), name("^(?!.*(?:break|peak|rms|repet)).*reverse voltage"), 'V', 1, 2e4, false, "", ""},
        {"imax", 0, sym(R"(I\s?(?:F\s?\(?AV\)?|F\(AV\)|FAV|O|o))"), name("average.*(?:forward|rectified).*current"), 'A', 1e-3, 1e4, false, "", ""},
        {"imax", 1, sym(R"(I\s?F)"), name("(?:continuous|dc) forward current|forward (?:continuous|dc) current"), 'A', 1e-3, 1e4, false, "", ""},
        power, tj,
        {"cjo", 0, sym(R"(C\s?(?:d|D|j|J|T|t|tot|TOT|O))"), name("(?:diode|junction|total) capacitance"), 'F', 1e-14, 1e-6, true, "", "V\\s?R"},
        {"trr", 0, sym(R"([tT]\s?(?:rr|RR))"), name("reverse recovery time"), 's', 1e-11, 1e-3, true, "[Ii]\\s?F", "V\\s?R"},
        {"vf", 0, sym(R"([Vv]\s?(?:F|FM|f))"), name("forward voltage"), 'V', 0.05, 20, true, "[Ii]\\s?FM?", ""},
    };
    static const std::vector<Rule> bjt = {
        {"vmax", 0, sym(R"(V\s?CEO)"), name("^(?!.*(?:break|satur)).*collector.{0,3}emitter voltage"), 'V', 1, 5e3, false, "", ""},
        {"imax", 0, sym(R"(I\s?C)"), name("^(?!.*(?:peak|cut|base)).*collector current"), 'A', 1e-3, 1e3, false, "", ""},
        power, tj,
        {"hfe", 0, sym(R"([hH]\s?FE)"), name("dc current gain"), 0, 2, 5e4, true, "I\\s?C", "V\\s?CE"},
    };
    static const std::vector<Rule> mos = {
        {"vmax", 0, sym(R"(V\s?(?:DS|DSS))"), name("^(?!.*break).*drain.{0,3}source voltage"), 'V', 1, 5e3, false, "", ""},
        {"imax", 0, sym(R"(I\s?D)"), name("^(?!.*(?:puls|leak|zero)).*drain current"), 'A', 1e-3, 2e3, false, "", ""},
        power, tj,
        {"vth", 0, sym(R"(V\s?(?:GS\s?\(?(?:th|TH)\)?|th|TH|T))"), name("^(?!.*(?:temperature|coefficient)).*gate.{0,20}threshold"), 'V', -20, 20, true, "I\\s?D", "V\\s?DS"},
        {"rdson", 0, sym(R"([Rr]\s?DS\s?\(?(?:on|ON)\)?)"), name("on.{0,3}(?:state )?resistance"), 'O', 1e-5, 1e3, true, "I\\s?D", "V\\s?GS"},
    };
    static const std::vector<Rule> jfet = {
        {"vmax", 0, sym(R"(V\s?DS)"), name("^(?!.*break).*drain.{0,3}source voltage"), 'V', 1, 5e3, false, "", ""},
        power, tj,
        {"vth", 0, sym(R"(V\s?(?:GS\s?\(?(?:off|OFF)\)?|P))"), name("cut.?off voltage"), 'V', -20, 20, true, "I\\s?D", "V\\s?DS"},
    };
    switch (kind) {
    case DeviceKind::Bjt: return bjt;
    case DeviceKind::Mosfet: return mos;
    case DeviceKind::Jfet: return jfet;
    case DeviceKind::Diode: break;
    }
    return diode;
}

// "IF = 10 mA" inside a condition: 0.01. nullopt when not there.
std::optional<double> conditionValue(const std::string& text, const std::string& symbol, char base) {
    if (symbol.empty()) return std::nullopt;
    const std::regex re("(?:^|[^A-Za-z])" + symbol + R"(\s*=\s*(?:-?I\s?R\s*=\s*)?([-+]?\s?\d+(?:[.,]\d+)?)\s*(k|M|m|u|n|p)?\s*(V|A)(?:dc)?(?![A-Za-z]))");
    std::smatch m;
    if (!std::regex_search(text, m, re)) return std::nullopt;
    std::string num = m[1];
    num.erase(std::remove(num.begin(), num.end(), ' '), num.end());
    const auto v = number(num);
    const auto u = unitOf(m[2].str() + m[3].str());
    if (!v || !u || u->base != base) return std::nullopt;
    return std::fabs(*v * u->factor);
}

// Where the test condition starts: the first "X =" or "@".
std::string conditionOf(const std::string& left) {
    static const std::regex re(R"((?:^|[\s,;(])(@|[-+]?(?:[VIiTRf][A-Za-z]{0,4}(?:\([A-Za-z]+\))?|[VIiTRf]\s[A-Za-z]{1,3})\s?=))");
    std::smatch m;
    if (!std::regex_search(left, m, re)) return {};
    std::string c = left.substr(std::size_t(m.position(1)));
    if (c[0] == '@') c.erase(0, 1);
    c.erase(0, std::min(c.find_first_not_of(' '), c.size()));
    // "(VGS = 10 V, ID = 0.5 A) RDS(on)": the condition ends with its bracket.
    int depth = left[std::size_t(m.position(1)) ? std::size_t(m.position(1)) - 1 : 0] == '(' ? 1 : 0;
    if (depth)
        for (std::size_t i = 0; i < c.size(); ++i) {
            depth += c[i] == '(' ? 1 : c[i] == ')' ? -1 : 0;
            if (depth == 0) return c.substr(0, i);
        }
    return c;
}

struct Number {
    double value;
    double cx, x1;
    std::optional<Unit> unit; // printed right after the number
};

// The numbers of the value area of a row, with a unit glued ("100V") or next to them.
std::vector<Number> numbersIn(const std::vector<Token>& tokens, double from) {
    static const std::regex plain(std::string("^(") + kNumber + ")([A-Za-z]*)[*,;]?$");
    std::vector<Number> out;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const Token& t = tokens[i];
        if (t.cx() < from) continue;
        std::string text = t.text;
        // "-55 to +150" or "-55~150" in one word.
        for (std::size_t p; (p = text.find("to")) != std::string::npos && p > 0;) text.replace(p, 2, " ");
        std::replace(text.begin(), text.end(), '~', ' ');
        std::size_t start = 0;
        while (start < text.size()) {
            std::size_t end = text.find(' ', start);
            if (end == std::string::npos) end = text.size();
            const std::string piece = text.substr(start, end - start);
            start = end + 1;
            std::smatch m;
            if (!std::regex_match(piece, m, plain)) continue;
            std::optional<Unit> u;
            if (m[2].length()) {
                u = unitOf(m[2]);
                if (!u) continue; // "1N4148", "2x"
            }
            auto v = number(m[1]);
            if (!v) continue;
            // A minus set apart from its number ("- 55") is a dash of an empty
            // cell more often than a sign, so it is not joined.
            if (!u && i + 1 < tokens.size() && tokens[i + 1].x0 - t.x1 < 0.8 * t.h()) u = unitOf(tokens[i + 1].text);
            out.push_back({*v, t.cx(), t.x1, u});
        }
    }
    return out;
}

void place(Suggestion& s, ColKind k, double v) {
    if (k == ColKind::Min) s.min = v;
    else if (k == ColKind::Typ) s.typ = v;
    else s.max = v;
}

} // namespace

std::optional<double> Suggestion::value() const {
    if (typ) return typ;
    if (min && max) return std::nullopt;
    if (max) return max;
    return min;
}

std::vector<Suggestion> findDatasheetValues(const std::vector<TextWord>& words, DeviceKind kind, int page) {
    const auto rows = makeRows(words);
    const auto& rules = rulesFor(kind);
    std::vector<Suggestion> out;

    std::vector<Column> header;
    const Rule* previous = nullptr; // for rows with more conditions of the same symbol
    std::optional<Unit> previousUnit;
    std::string previousCondition;
    bool waiting = false; // the row of the symbol had no number: they are below it
    double previousY = 0;

    for (std::size_t ri = 0; ri < rows.size(); ++ri) {
        const Row& r = rows[ri];
        if (auto h = headerOf(r); !h.empty()) {
            header = std::move(h);
            previous = nullptr;
            waiting = false;
            continue;
        }

        // Where the value columns start and which one each number falls in.
        std::vector<const Column*> valueCols;
        const Column* unitCol = nullptr;
        const Column* symbolCol = nullptr;
        for (const auto& c : header) {
            if (c.kind == ColKind::Unit) unitCol = &c;
            else if (c.kind == ColKind::Symbol) symbolCol = &c;
            else if (c.kind != ColKind::Other) valueCols.push_back(&c);
        }
        double valuesFrom = 0;
        if (!valueCols.empty()) {
            const Column* first = valueCols.front();
            const Column* next = valueCols.size() > 1 ? valueCols[1] : unitCol;
            const double half = next ? 0.5 * std::fabs(next->cx() - first->cx()) : 20.0;
            valuesFrom = std::min(first->x0 - 2, first->cx() - std::min(half, 40.0));
        } else {
            // No header: the numbers after the last condition, at the end of the line.
            valuesFrom = r.x0;
        }

        std::string whole = join(r.tokens, -1e9, 1e9);
        if (whole.size() > 260) continue;
        // The symbol column may come after the conditions ("IF = 10 mA  VF"):
        // its text is kept apart, so it is not taken for part of them.
        std::string symbolText, left;
        for (std::size_t i = 0; i < r.tokens.size(); ++i) {
            const Token& t = r.tokens[i];
            if (!valueCols.empty() && t.cx() >= valuesFrom) continue;
            const bool condition = t.text.find('=') != std::string::npos ||
                                   (i + 1 < r.tokens.size() && r.tokens[i + 1].text.front() == '=');
            const bool inColumn = symbolCol && !valueCols.empty() && !condition && t.text.size() <= 12 &&
                                  t.x1 > symbolCol->x0 - 6 && t.x0 < symbolCol->x1 + 6 &&
                                  std::isalpha((unsigned char)t.text.front());
            std::string& to = inColumn ? symbolText : left;
            to += (to.empty() ? "" : " ") + t.text;
        }

        // Which quantity is this row?
        const Rule* rule = nullptr;
        const std::string cond = conditionOf(left);
        // The name and the symbol, without the condition (which names other symbols).
        std::string label = left;
        if (const auto at = cond.empty() ? std::string::npos : left.find(cond); at != std::string::npos)
            label = left.substr(0, at) + " " + left.substr(at + cond.size());
        if (!symbolText.empty()) label = symbolText + " " + label;
        for (const auto& k : rules)
            // With a symbol column, the letters elsewhere are conditions.
            if (std::regex_search(symbolText.empty() ? label : symbolText, k.symbol)) {
                rule = &k;
                break;
            }
        // Any other symbol means another quantity, whatever its name says.
        static const std::regex otherSymbol(R"((?:^|\s)(?:[VI](?:FRM|FSM|RSM|SM|CBO|EBO|CES|CEV|CEX|CM|DM|DSS|GSS?|R|RM|BM?|CE\(?sat\)?|BE\(?sat\)?|BE\(?on\)?|\(BR\)[A-Z]+|R\(?RMS\)?)|BV[A-Z]*|T(?:stg|STG|A|amb|L)|R(?:th|TH|\w*JA|\w*JC)\S*|C(?:iss|oss|rss|obo?|ibo?|cb)|f\s?T|Q\w{1,3})(?=\s|$))");
        // (Some makers print "VGS  Gate threshold voltage": there the name of a
        // characteristic is enough.)
        const bool hasOther = std::regex_search(symbolText.empty() ? label : symbolText, otherSymbol);
        if (!rule)
            for (const auto& k : rules)
                if ((!hasOther || k.continues) && std::regex_search(label, k.name)) {
                    rule = &k;
                    break;
                }
        const bool isOther = !rule && (hasOther || (!symbolText.empty() && !looksLikePart(symbolText)));
        // A breakdown voltage is a test result, not the rating; a coefficient is another quantity.
        static const std::regex notThis(R"(break.?down|coefficient|derat)", std::regex::icase);
        if (std::regex_search(label, notThis)) {
            if (rule) previous = nullptr;
            continue;
        }
        bool continued = false;
        std::string part;
        for (const auto& t : r.tokens)
            if (t.cx() < valuesFrom || valueCols.empty())
                if (looksLikePart(t.text)) part = cleanPart(t.text);
        if (!rule && previous && !isOther && r.cy - previousY < 3.2 * r.h && !valueCols.empty() &&
            (previous->continues || waiting || !part.empty())) {
            rule = previous;
            continued = true;
        }
        if (!rule) {
            // A blank or a wrapped name does not end the group; a new symbol does.
            if (isOther) previous = nullptr;
            continue;
        }

        // Numbers and unit.
        double from = valuesFrom;
        if (valueCols.empty()) {
            // Skip the numbers that belong to the conditions.
            for (std::size_t i = 0; i < r.tokens.size(); ++i)
                if (r.tokens[i].text.find('=') != std::string::npos) {
                    std::size_t j = i;
                    if (r.tokens[i].text.back() == '=' && j + 1 < r.tokens.size()) ++j;
                    if (j + 1 < r.tokens.size() && unitOf(r.tokens[j + 1].text)) ++j;
                    from = std::max(from, r.tokens[j].x1);
                }
        }
        auto nums = numbersIn(r.tokens, from);
        if (unitCol)
            nums.erase(std::remove_if(nums.begin(), nums.end(), [&](const Number& n) { return n.cx > unitCol->x1 + 10; }), nums.end());

        std::optional<Unit> unit;
        bool compound = false; // "mV/°C", "mW/°C"
        for (const auto& t : r.tokens)
            if (t.cx() >= from && (!unitCol || t.x0 < unitCol->x1 + 15)) {
                if (const auto u = unitOf(t.text)) unit = u;
                static const std::regex ratio(R"(^(?:[kmunp]?[VAW]/.*|%)$)");
                compound |= std::regex_match(t.text, ratio);
            }
        if (compound) continue;
        for (const auto& n : nums)
            if (n.unit) unit = n.unit;
        // Units centred between two rows of the same table, or printed once
        // for a group: take the row just below (or the group's).
        if (!unit && rule->unit && unitCol) {
            if (continued) unit = previousUnit;
            for (int d : {1, -1}) {
                const auto k = std::ptrdiff_t(ri) + d;
                if (unit || k < 0 || k >= std::ptrdiff_t(rows.size())) continue;
                const Row& n = rows[std::size_t(k)];
                if (std::fabs(n.cy - r.cy) > 1.6 * r.h) continue;
                for (const auto& t : n.tokens)
                    if (t.cx() > unitCol->x0 - 15 && !unit) unit = unitOf(t.text);
            }
        }
        // Old PDFs print the ohm of the Symbol font as "W".
        if (unit && rule->unit == 'O' && unit->base == 'W') unit->base = 'O';

        const bool freshSymbol = !continued;
        if (freshSymbol) {
            previous = rule;
            previousUnit = unit;
            previousCondition = cond;
        } else if (unit) {
            previousUnit = unit;
        }
        if (!cond.empty()) previousCondition = cond;
        previousY = r.cy;
        if (freshSymbol) waiting = nums.empty();
        if (nums.empty()) continue;
        if (valueCols.empty()) {
            // Without a header only a short line that says its unit is a value;
            // the labels of a graph are neither.
            if (!rule->unit || nums.size() > 4) continue;
            bool followed = false;
            for (std::size_t i = 0; i + 1 < r.tokens.size(); ++i)
                followed |= r.tokens[i].cx() == nums.back().cx && unitOf(r.tokens[i + 1].text);
            if (!followed && !nums.back().unit) continue;
        }
        if (rule->unit) {
            if (!unit || unit->base != rule->unit) continue;
        }

        Suggestion s;
        s.key = rule->key;
        s.part = part;
        s.page = page;
        s.line = whole;
        s.x0 = r.x0, s.y0 = r.y0, s.x1 = r.x1, s.y1 = r.y1;
        s.condition = cond.empty() && continued ? previousCondition : cond;
        s.atCurrent = conditionValue(s.condition, rule->current, 'A');
        s.atVoltage = conditionValue(s.condition, rule->voltage, 'V');
        // The Symbol font of older PDFs turns the micro sign into "m". Nobody
        // measures a threshold at 250 mA: there it is 250 uA.
        if (s.key == "vth" && s.atCurrent.value_or(0) >= 0.05) {
            static const std::regex milli(R"((\d\s?)mA)");
            s.condition = std::regex_replace(s.condition, milli, "$1uA");
            *s.atCurrent *= 1e-3;
        }
        auto scaled = [&](const Number& n) {
            const double f = n.unit ? n.unit->factor : unit ? unit->factor : 1.0;
            double v = rule->unit ? n.value * f : n.value;
            // A PNP or P-channel datasheet prints minus signs: limits are magnitudes.
            if (std::string(rule->key) != "vth" && std::string(rule->key) != "tjmax") v = std::fabs(v);
            return v;
        };
        auto plausible = [&](double v) { return v >= rule->low && v <= rule->high; };

        if (std::string(rule->key) == "tjmax") {
            // "-65 to +175": the largest one.
            for (const auto& n : nums)
                if (plausible(scaled(n))) s.max = std::max(s.max.value_or(0.0), scaled(n));
            if (s.max) out.push_back(s);
            continue;
        }
        const bool perPart = !valueCols.empty() && valueCols.front()->kind == ColKind::Part;
        if (perPart) {
            // One column per part number; a single number across them is for all.
            for (const auto& n : nums) {
                if (!plausible(scaled(n))) continue;
                Suggestion one = s;
                one.max = scaled(n);
                if (nums.size() > 1) {
                    const Column* best = valueCols.front();
                    for (const auto* c : valueCols)
                        if (std::fabs(c->cx() - n.cx) < std::fabs(best->cx() - n.cx)) best = c;
                    one.part = best->part;
                }
                out.push_back(one);
            }
            continue;
        }
        const bool isLimit = !rule->continues;
        if (valueCols.empty()) {
            // The last number of the line, in the unit of the row.
            for (auto it = nums.rbegin(); it != nums.rend(); ++it)
                if (plausible(scaled(*it)) && (!rule->unit || !it->unit || it->unit->base == rule->unit)) {
                    s.max = scaled(*it);
                    break;
                }
        } else {
            for (const auto& n : nums) {
                if (!plausible(scaled(n))) continue;
                const Column* best = valueCols.front();
                for (const auto* c : valueCols)
                    if (std::fabs(c->cx() - n.cx) < std::fabs(best->cx() - n.cx)) best = c;
                place(s, best->kind, scaled(n));
            }
        }
        if (isLimit && s.typ && !s.max) s.max = s.typ, s.typ.reset();
        // A forward voltage without its current says nothing.
        if (std::string(rule->key) == "vf" && !s.atCurrent) continue;
        if (s.min || s.typ || s.max) out.push_back(s);
    }

    return out;
}

std::vector<Suggestion> mergeSuggestions(std::vector<Suggestion> all) {
    std::vector<Suggestion> unique;
    auto same = [](const std::optional<double>& a, const std::optional<double>& b) {
        if (!a || !b) return !a && !b;
        return std::fabs(*a - *b) <= 1e-9 * std::max(std::fabs(*a), std::fabs(*b));
    };
    for (auto& s : all)
        if (std::none_of(unique.begin(), unique.end(), [&](const Suggestion& u) {
                return u.key == s.key && u.part == s.part && same(u.min, s.min) && same(u.typ, s.typ) && same(u.max, s.max) &&
                       same(u.atCurrent, s.atCurrent) && same(u.atVoltage, s.atVoltage);
            }))
            unique.push_back(std::move(s));
    static const char* const order[] = {"vmax", "imax", "pmax", "tjmax", "vf", "cjo", "trr", "hfe", "vth", "rdson"};
    auto pos = [](const std::string& k) { return std::find(std::begin(order), std::end(order), k) - std::begin(order); };
    // VRRM is a better reverse limit than VRWM or VR.
    auto rank = [](const Suggestion& s) {
        if (s.key == "vmax") {
            const std::string l = lower(s.line);
            if (l.find("vrrm") != std::string::npos || l.find("repetitive") != std::string::npos) return 0;
            return 1;
        }
        if (s.key == "imax") return lower(s.line).find("av") != std::string::npos ? 0 : 1;
        return s.typ ? 0 : 1;
    };
    std::stable_sort(unique.begin(), unique.end(), [&](const Suggestion& a, const Suggestion& b) {
        if (pos(a.key) != pos(b.key)) return pos(a.key) < pos(b.key);
        if (a.key == "vf") return a.atCurrent.value_or(0) < b.atCurrent.value_or(0);
        return rank(a) < rank(b);
    });
    return unique;
}

int partCoverage(const std::string& rowPart, const std::string& part) {
    static const std::regex segment(R"([A-Za-z0-9]+)");
    std::smatch lead;
    static const std::regex prefix(R"(^(\d?[A-Za-z]+))");
    const std::string letters = std::regex_search(rowPart, lead, prefix) ? lead[1].str() : "";
    int best = 0;
    for (auto it = std::sregex_iterator(rowPart.begin(), rowPart.end(), segment); it != std::sregex_iterator(); ++it) {
        std::string one = it->str();
        // "BC546/547B": the second one is BC547B.
        if (it->position() > 0 && std::isdigit((unsigned char)one[0]) && one.find_first_of("Nn") != 1) one = letters + one;
        if (part == one || part.rfind(one, 0) == 0) return 2;
        if (one.rfind(part, 0) == 0) best = 1;
    }
    return best;
}

DatasheetInfo findDatasheetInfo(const std::string& raw) {
    const std::string text = normalise(raw);
    static const std::pair<const char*, const char*> makers[] = {
        {R"(\bnexperia\b)", "Nexperia"}, {R"(\bvishay\b)", "Vishay"}, {R"(\bonsemi\b|\bon semiconductor\b)", "onsemi"},
        {R"(\bdiodes incorporated\b|\bdiodes\.com\b)", "Diodes Incorporated"}, {R"(\bfairchild\b)", "Fairchild"},
        {R"(\binfineon\b)", "Infineon"}, {R"(\bstmicroelectronics\b)", "STMicroelectronics"}, {R"(\brohm\b)", "ROHM"},
        {R"(\btoshiba\b)", "Toshiba"}, {R"(\btexas instruments\b)", "Texas Instruments"}, {R"(\bmicrochip\b|\bmicrosemi\b)", "Microchip"},
        {R"(\bnxp\b)", "NXP"}, {R"(\bphilips\b)", "Philips"}, {R"(\bmotorola\b)", "Motorola"}, {R"(\bdiotec\b)", "Diotec"},
        {R"(\bcentral semiconductor\b)", "Central Semiconductor"}, {R"(\bmicro commercial\b|\bmccsemi\b)", "MCC"},
        {R"(\btaiwan semiconductor\b)", "Taiwan Semiconductor"}, {R"(\binternational rectifier\b)", "International Rectifier"},
        {R"(\bgood-?ark\b)", "Good-Ark"}, {R"(\bmulticomp\b)", "Multicomp"}, {R"(\bpanjit\b)", "PANJIT"}, {R"(\brenesas\b)", "Renesas"}};
    DatasheetInfo info;
    const std::string low = lower(text);
    // The name that shows up most is the maker (others are mentioned once).
    std::ptrdiff_t bestCount = 0;
    for (const auto& [pattern, label] : makers) {
        const std::regex re(pattern);
        const auto n = std::distance(std::sregex_iterator(low.begin(), low.end(), re), std::sregex_iterator());
        if (n > bestCount) bestCount = n, info.manufacturer = label;
    }
    // The part numbers, the most frequent first.
    std::vector<std::pair<std::string, int>> parts;
    static const std::regex word(R"([A-Za-z0-9/-]+)");
    for (auto it = std::sregex_iterator(text.begin(), text.end(), word); it != std::sregex_iterator(); ++it) {
        const std::string t = it->str();
        if (!looksLikePart(t)) continue;
        const auto known = std::find_if(parts.begin(), parts.end(), [&](const auto& p) { return p.first == t; });
        if (known != parts.end()) ++known->second;
        else parts.emplace_back(t, 1);
    }
    std::stable_sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    for (const auto& p : parts) info.parts.push_back(p.first);

    // The kind of device: the family word that shows up most.
    static const std::pair<const char*, const char*> kinds[] = {
        {"schottky", R"(\bschottky\b)"}, {"zener", R"(\bzener\b|\bvoltage regulator diodes?\b)"},
        {"led", R"(\blight.emitting\b|\bleds?\b)"}, {"npn", R"(\bnpn\b)"}, {"pnp", R"(\bpnp\b)"},
        {"nmos", R"(\bn.channel\b)"}, {"pmos", R"(\bp.channel\b)"}};
    std::ptrdiff_t kindCount = 0;
    for (const auto& [kind, pattern] : kinds) {
        const std::regex re(pattern);
        const auto n = std::distance(std::sregex_iterator(low.begin(), low.end(), re), std::sregex_iterator());
        if (n > kindCount) kindCount = n, info.kind = kind;
    }
    if ((info.kind == "nmos" || info.kind == "pmos") && low.find("mosfet") == std::string::npos &&
        low.find("enhancement") == std::string::npos && std::regex_search(low, std::regex(R"(\bjfet\b|\bjunction field)")))
        info.kind = info.kind == "nmos" ? "njf" : "pjf";
    if (info.kind.empty() && std::regex_search(low, std::regex(R"(\bdiodes?\b|\brectifiers?\b)"))) info.kind = "diode";

    std::smatch m;
    static const std::regex rev(R"(\bRev(?:ision|\.)?[:\s]*(\d+(?:\.\d+)?|[A-Z])\b)", std::regex::icase);
    static const std::regex date(R"(\b(\d{1,2} (?:January|February|March|April|May|June|July|August|September|October|November|December) (?:19|20)\d{2}|(?:January|February|March|April|May|June|July|August|September|October|November|December),? (?:19|20)\d{2}|\d{2}-(?:Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)-\d{2,4})\b)");
    if (std::regex_search(text, m, rev)) info.revision = "Rev. " + m[1].str();
    if (std::regex_search(text, m, date)) info.revision += (info.revision.empty() ? "" : ", ") + m[1].str();
    return info;
}

std::optional<double> numberNear(const std::vector<TextWord>& words, double x, double y, double radius) {
    static const std::regex re(std::string("^") + kNumber + "$");
    const TextWord* best = nullptr;
    double bestD = radius;
    auto distance = [&](const TextWord& w) {
        const double dx = std::max({w.x0 - x, 0.0, x - w.x1}), dy = std::max({w.y0 - y, 0.0, y - w.y1});
        // Between two labels, the one centred on the tick wins.
        return std::hypot(dx, dy) + 0.15 * std::min(std::fabs(x - 0.5 * (w.x0 + w.x1)), std::fabs(y - 0.5 * (w.y0 + w.y1)));
    };
    auto isNumber = [&](const TextWord& w) { return std::regex_match(normalise(w.text), re); };
    // A raised, smaller number touching a "10" is its exponent.
    auto exponentOf = [&](const TextWord& ten) -> const TextWord* {
        if (normalise(ten.text) != "10") return nullptr;
        for (const auto& w : words)
            if (&w != &ten && isNumber(w) && w.x0 >= ten.x1 - 1.5 && w.x0 - ten.x1 < 2.5 && w.y1 - w.y0 < 0.95 * (ten.y1 - ten.y0) &&
                w.y1 > ten.y0 && 0.5 * (w.y0 + w.y1) < 0.5 * (ten.y0 + ten.y1))
                return &w;
        return nullptr;
    };
    for (const auto& w : words) {
        if (!isNumber(w)) continue;
        const double d = distance(w);
        if (d < bestD) best = &w, bestD = d;
    }
    if (!best) return std::nullopt;
    for (const auto& w : words)
        if (exponentOf(w) == best || &w == best)
            if (const auto* e = exponentOf(w))
                if (const auto p = number(normalise(e->text))) return std::pow(10.0, *p);
    return number(normalise(best->text));
}

bool AxisCalibration::valid() const {
    if (std::fabs(pixel1 - pixel2) < 1e-6 || value1 == value2) return false;
    if (log && (value1 <= 0 || value2 <= 0)) return false;
    return true;
}

double AxisCalibration::valueAt(double pixel) const {
    const double t = (pixel - pixel1) / (pixel2 - pixel1);
    if (log) return std::pow(10.0, std::log10(value1) + t * (std::log10(value2) - std::log10(value1)));
    return value1 + t * (value2 - value1);
}

double AxisCalibration::pixelAt(double value) const {
    double t;
    if (log) t = (std::log10(value) - std::log10(value1)) / (std::log10(value2) - std::log10(value1));
    else t = (value - value1) / (value2 - value1);
    return pixel1 + t * (pixel2 - pixel1);
}

} // namespace simc::modelgen

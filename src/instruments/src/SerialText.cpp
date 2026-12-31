// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/instruments/SerialText.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <locale>
#include <sstream>

namespace simc::instruments {
namespace {

bool isSpace(char c) { return c == ' ' || c == '\t'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }
// Bytes of accented letters, of the degree sign and of the ohm count too.
bool isLetter(char c) { return std::isalpha(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }

std::string trimmed(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && isSpace(s[a])) ++a;
    while (b > a && isSpace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

// A number at `at`, which then goes past it. No exponent without digits, no
// hexadecimal: "0x13" is an address, not a value.
bool number(const std::string& s, std::size_t& at, double& value) {
    std::size_t i = at;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) ++i;
    const std::size_t digits = i;
    int count = 0;
    while (i < s.size() && isDigit(s[i])) ++i, ++count;
    if (count == 1 && s[digits] == '0' && i < s.size() && (s[i] == 'x' || s[i] == 'X')) return false;
    if (i < s.size() && s[i] == '.') {
        ++i;
        while (i < s.size() && isDigit(s[i])) ++i, ++count;
    }
    if (count == 0) return false;
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        std::size_t e = i + 1;
        if (e < s.size() && (s[e] == '-' || s[e] == '+')) ++e;
        if (e < s.size() && isDigit(s[e])) {
            while (e < s.size() && isDigit(s[e])) ++e;
            i = e;
        }
    }
    std::istringstream in(s.substr(at, i - at));
    in.imbue(std::locale::classic()); // the point, whatever the system uses
    if (!(in >> value) || !std::isfinite(value)) return false;
    at = i;
    return true;
}

// "I (312) main: text" → "text"; false for what the chip says when it starts.
bool withoutLogMark(std::string& line) {
    if (line.size() < 6 || !std::strchr("EWIDV", line[0]) || line.compare(1, 2, " (") != 0) return true;
    std::size_t i = 3;
    while (i < line.size() && isDigit(line[i])) ++i;
    if (i == 3 || line.compare(i, 2, ") ") != 0) return true;
    const std::size_t tag = i + 2, end = line.find(": ", tag);
    if (end == std::string::npos) return true;
    const std::string name = line.substr(tag, end - tag);
    for (const char* own : {"boot", "esp_", "cpu_start", "heap_init", "spi_flash", "app_init", "main_task", "efuse_init",
                            "sleep", "octal_psram", "quad_psram", "coexist", "phy", "wifi", "gpio"})
        if (name.rfind(own, 0) == 0) return false;
    line = line.substr(end + 2);
    return true;
}

} // namespace

std::string SerialFilter::clean(const std::string& bytes) {
    std::string out;
    out.reserve(bytes.size());
    for (const char c : bytes) {
        const auto b = static_cast<unsigned char>(c);
        switch (state_) {
        case State::Text:
            if (b == 0x1B) state_ = State::Escape;
            else if (b >= 0x20 ? b != 0x7F : (c == '\n' || c == '\t')) out += c;
            break;
        case State::Escape: state_ = c == '[' ? State::Sequence : State::Text; break;
        case State::Sequence:
            if (b >= 0x40 && b <= 0x7E) state_ = State::Text;
            // A line end is never part of a code: this one was broken.
            else if (c == '\n') state_ = State::Text, out += c;
            break;
        }
    }
    return out;
}

std::vector<SerialValue> serialValues(const std::string& text) {
    std::string s = trimmed(text);
    if (!withoutLogMark(s)) return {};
    s = trimmed(s);
    std::vector<SerialValue> values;
    std::size_t i = 0;
    while (i < s.size()) {
        SerialValue v;
        std::size_t at = i;
        // A name, up to ':' or '='. It has a letter, or "12:30" would be one.
        const std::size_t mark = s.find_first_of(":=,;\t", i);
        const bool plain = number(s, at, v.value) && (at == s.size() || isSpace(s[at]) || s[at] == ',' || s[at] == ';' || isLetter(s[at]) || s[at] == '%');
        // After a plain number come its unit and a separator, not a mark.
        const bool named = mark != std::string::npos && (s[mark] == ':' || s[mark] == '=');
        if (named && (!plain || s.find_first_of(" \t", i) > mark)) {
            v.label = trimmed(s.substr(i, mark - i));
            if (std::none_of(v.label.begin(), v.label.end(), isLetter)) return {};
            at = mark + 1;
            while (at < s.size() && isSpace(s[at])) ++at;
            if (!number(s, at, v.value)) return {};
        } else if (!plain) {
            return {};
        }
        // A unit: up to three letters, close or after a space. Letters before
        // ':' or '=' are the next name instead.
        std::size_t u = at;
        if (u < s.size() && s[u] == ' ') ++u;
        const std::size_t first = u;
        int letters = 0;
        while (u < s.size() && (isLetter(s[u]) || s[u] == '%' || s[u] == '/')) {
            if ((static_cast<unsigned char>(s[u]) & 0xC0) != 0x80) ++letters;
            ++u;
        }
        if (u > first && letters <= 3 && (u == s.size() || isSpace(s[u]) || s[u] == ',' || s[u] == ';')) {
            std::size_t next = u;
            while (next < s.size() && isSpace(s[next])) ++next;
            if (next == s.size() || (s[next] != ':' && s[next] != '=')) at = u;
        }
        if (at < s.size() && !isSpace(s[at]) && s[at] != ',' && s[at] != ';') return {};
        while (at < s.size() && isSpace(s[at])) ++at;
        if (at < s.size() && (s[at] == ',' || s[at] == ';')) ++at;
        while (at < s.size() && isSpace(s[at])) ++at;
        values.push_back(std::move(v));
        i = at;
    }
    return values;
}

bool SerialSeries::add(double time, const std::string& text) {
    bool added = false;
    for (const char c : text) {
        if (c != '\n') {
            if (pending_.size() < 1000) pending_ += c; // longer is no data line
            continue;
        }
        added |= addLine(time, pending_);
        pending_.clear();
    }
    return added;
}

bool SerialSeries::addLine(double time, const std::string& line) {
    const auto values = serialValues(line);
    if (values.empty()) return false;
    const std::size_t before = times_.size();
    times_.push_back(time);
    int position = 0;
    bool any = false;
    for (const auto& v : values) {
        ++position;
        auto c = std::find_if(curves_.begin(), curves_.end(), [&](const Curve& k) {
            return k.label == v.label && (!v.label.empty() || k.position == position);
        });
        if (c == curves_.end()) {
            if (curves_.size() >= kMaxCurves) continue;
            curves_.push_back({v.label, position, std::vector<double>(before, v.value)});
            c = curves_.end() - 1;
        }
        if (c->y.size() == before) c->y.push_back(v.value); // the same name twice: the first one counts
        any = true;
    }
    if (!any) {
        times_.pop_back();
        return false;
    }
    for (auto& c : curves_)
        if (c.y.size() == before) c.y.push_back(c.y.back());
    // In blocks, because taking from the front moves everything.
    if (times_.size() > kMaxPoints + kMaxPoints / 4) {
        const auto extra = std::ptrdiff_t(times_.size() - kMaxPoints);
        times_.erase(times_.begin(), times_.begin() + extra);
        for (auto& c : curves_) c.y.erase(c.y.begin(), c.y.begin() + extra);
    }
    return true;
}

void SerialSeries::clear() {
    pending_.clear();
    times_.clear();
    curves_.clear();
}

} // namespace simc::instruments

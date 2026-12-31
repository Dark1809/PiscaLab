// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/core/Units.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <locale>
#include <sstream>

namespace simc {
namespace {

struct Prefix {
    std::string_view text;
    int exponent;
};

// Longest prefixes first so "meg" wins over "m". Upper and lower case only
// mean the same where there is nothing to confuse: M is mega and m is milli.
constexpr std::array<Prefix, 20> kPrefixes{{
    {"meg", 6}, {"Meg", 6}, {"MEG", 6},
    {"\xC2\xB5", -6}, // UTF-8 micro sign
    {"\xCE\xBC", -6}, // UTF-8 Greek mu
    {"T", 12}, {"G", 9}, {"M", 6}, {"k", 3}, {"K", 3},
    {"m", -3}, {"u", -6}, {"U", -6}, {"n", -9}, {"N", -9}, {"p", -12}, {"P", -12}, {"f", -15},
    // "4R7" and "3V3": the letter only marks the decimal point.
    {"R", 0}, {"V", 0},
}};

bool startsWith(std::string_view s, std::string_view p) {
    return s.substr(0, p.size()) == p;
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return out;
}

// Units we accept and ignore after the prefix, in lower case: "10uf" and
// "50 hz" are as clear as "10 uF" and "50 Hz".
bool isKnownUnit(std::string_view text) {
    static constexpr std::string_view units[]{
        "", "\xCE\xA9" /* Ω */, "\xE2\x84\xA6" /* Ohm sign */, "ohm", "ohms", "r",
        "f", "h", "v", "ev", "a", "hz", "s", "w", "db", "%", "rpm", "cm", "hpa", "lx",
        "\xC2\xB0", "\xC2\xB0" "c", "\xC2\xBA", "\xC2\xBA" "c" /* º, on Brazilian keyboards */, "c",
        "f/m", "v\xC2\xB7s/rad", "v.s/rad", "1/v", "a/v", "v/a", "a/v\xC2\xB2", "a/v2",
        "kg\xC2\xB7m\xC2\xB2", "kg.m2", "kgm2",
        "n\xC2\xB7m", "n.m", "nm", "n\xC2\xB7m\xC2\xB7s", "n.m.s", "nms", "n\xC2\xB7m/a", "n.m/a"};
    const std::string u = lower(text);
    for (auto k : units)
        if (u == k) return true;
    return false;
}

// Units nobody writes with a prefix: "0,5 %" and "9000 rpm", not "500 m%"
// and "9 krpm".
bool takesNoPrefix(std::string_view unit) {
    return unit == "%" || unit == "rpm" || unit == "cm" || unit == "hPa" || unit == "lx" || unit == "1/V" || unit == "\xC2\xB0" || unit == "\xC2\xB0" "C" ||
           unit == "kg\xC2\xB7m\xC2\xB2";
}

// Locale-independent "%g". Qt calls setlocale() at startup, so printf-style
// functions could print "3,3" under pt_BR and break the netlist.
std::string formatGeneral(double v, int precision) {
    char buf[64];
    auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::general, precision);
    return std::string(buf, r.ptr);
}

// A number without prefix: "0.5", "9000", and "1E-6" or "2.5E7" where the
// zeros would be hard to count.
std::string formatPlain(double v, int digits) {
    const double a = std::fabs(v);
    if (v == 0.0 || !std::isfinite(v) || (a >= 1e-3 && a < 1e6))
        return formatGeneral(v, a >= 1 && a < 1e6 ? std::max(digits, int(std::log10(a)) + 1) : digits);
    char buf[64];
    auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::scientific, std::max(digits, 1) - 1);
    const std::string text(buf, r.ptr);
    const size_t e = text.find('e');
    std::string mantissa = text.substr(0, e);
    if (mantissa.find('.') != std::string::npos) {
        while (mantissa.back() == '0') mantissa.pop_back();
        if (mantissa.back() == '.') mantissa.pop_back();
    }
    return mantissa + "E" + std::to_string(std::atoi(text.c_str() + e + 1));
}

// Reads the sign and the digits of an exponent. False: there is none.
bool readExponent(std::string_view text, size_t& i, int& exponent) {
    size_t j = i;
    int sign = 1;
    if (j < text.size() && (text[j] == '+' || text[j] == '-')) sign = text[j++] == '-' ? -1 : 1;
    else if (startsWith(text.substr(j), "\xE2\x88\x92")) { sign = -1; j += 3; } // UTF-8 minus sign
    int n = 0;
    const size_t first = j;
    for (; j < text.size() && isDigit(text[j]); ++j) n = std::min(n * 10 + (text[j] - '0'), 9999);
    if (j == first) return false;
    exponent = sign * n;
    i = j;
    return true;
}

} // namespace

std::optional<double> parseValue(std::string_view text, double plainFactor) {
    text = trim(text);

    // Sign and digits, with one decimal separator.
    std::string number;
    size_t i = 0;
    if (startsWith(text, "\xE2\x88\x92")) { number = "-"; i = 3; }
    else if (!text.empty() && (text[0] == '+' || text[0] == '-')) {
        if (text[0] == '-') number = "-";
        i = 1;
    }
    bool digits = false, separator = false;
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (isDigit(c)) { number += c; digits = true; }
        else if ((c == '.' || c == ',') && !separator) { number += '.'; separator = true; }
        else break;
    }
    auto skipSpaces = [&](size_t& k) { while (k < text.size() && isSpace(text[k])) ++k; };

    // Power of ten: "1E-3", "1 E-3", "E-3" (one times), "2x10^-3", "10^-3".
    int exponent = 0;
    bool hasExponent = false;
    size_t j = i;
    skipSpaces(j);
    if (j < text.size() && (text[j] == 'e' || text[j] == 'E') && (digits || !separator)) {
        if (readExponent(text, ++j, exponent)) {
            if (!digits) number += '1';
            digits = hasExponent = true;
            i = j;
        }
    } else if (digits && j < text.size()) {
        const bool power = text[j] == '^' && (number == "10" || number == "-10");
        size_t k = j;
        bool times = false;
        for (std::string_view sign : {"x", "X", "*", "\xC3\x97" /* × */, "\xC2\xB7" /* · */})
            if (startsWith(text.substr(k), sign)) { k += sign.size(); times = true; break; }
        if (times) {
            skipSpaces(k);
            times = startsWith(text.substr(k), "10^");
            k += 2;
        }
        if ((power || times) && readExponent(text, ++k, exponent)) {
            if (power) number.replace(number.size() - 2, 2, "1");
            hasExponent = true;
            i = k;
        }
    }
    if (!digits) return std::nullopt;

    // "4k7" and "3V3": the prefix stands where the decimal separator goes.
    bool plain = !hasExponent || trim(text.substr(i)).empty();
    std::string_view rest = text.substr(i);
    bool done = false;
    if (!separator && !hasExponent)
        for (const auto& p : kPrefixes) {
            const std::string_view after = rest.size() > p.text.size() ? rest.substr(p.text.size()) : std::string_view();
            if (!startsWith(rest, p.text) || after.empty() || !isDigit(after[0])) continue;
            size_t n = 0;
            while (n < after.size() && isDigit(after[n])) ++n;
            if (!isKnownUnit(trim(after.substr(n)))) return std::nullopt;
            number += '.';
            number += after.substr(0, n);
            exponent = p.exponent;
            plain = false;
            done = true;
            break;
        }
    rest = trim(rest);
    if (!done && !rest.empty()) {
        plain = false;
        for (const auto& p : kPrefixes)
            if (p.exponent != 0 && startsWith(rest, p.text) && isKnownUnit(trim(rest.substr(p.text.size())))) {
                exponent += p.exponent;
                done = true;
                break;
            }
        if (!done && !isKnownUnit(rest)) return std::nullopt;
    }

    // The power of ten goes in the text, so "10u" and "10E-6" are the very
    // same number, with no rounding from a multiplication.
    std::istringstream in(number + "e" + std::to_string(exponent));
    in.imbue(std::locale::classic());
    double value = 0;
    in >> value;
    if (in.fail() || !std::isfinite(value)) return std::nullopt;
    return plain && plainFactor != 1.0 ? value * plainFactor : value;
}

std::string formatValue(double value, std::string_view unit, int significantDigits,
                        char decimalSeparator) {
    struct P { double f; const char* s; };
    static constexpr P prefixes[] = {
        {1e12, "T"}, {1e9, "G"}, {1e6, "M"}, {1e3, "k"}, {1, ""},
        {1e-3, "m"}, {1e-6, "\xC2\xB5"}, {1e-9, "n"}, {1e-12, "p"}, {1e-15, "f"}};

    std::string prefix;
    std::string out;
    const double a = std::fabs(value);
    // A number without unit only gets a prefix when it is long: a gain is
    // "0.5" and "100 k", never "500 m".
    if (value == 0.0 || !std::isfinite(value) || takesNoPrefix(unit) || (unit.empty() && a < 1e4) || a < 1e-18 || a >= 1e15) {
        out = formatPlain(value, significantDigits);
    } else {
        // Rounded first: 999.96 with 4 digits is "1 k", not "1000".
        double rounded = a;
        std::istringstream in(formatGeneral(a, significantDigits));
        in.imbue(std::locale::classic());
        in >> rounded;
        double factor = 1;
        for (const auto& p : prefixes) {
            prefix = p.s;
            factor = p.f;
            if (rounded >= p.f * 0.9999999999) break;
        }
        out = formatGeneral(value / factor, significantDigits);
    }
    if (decimalSeparator != '.')
        for (char& c : out)
            if (c == '.') c = decimalSeparator;

    const std::string suffix = prefix + std::string(unit);
    if (!suffix.empty()) out += " " + suffix;
    return out;
}

std::string toSpiceNumber(double value) {
    return formatGeneral(value, 15);
}

} // namespace simc

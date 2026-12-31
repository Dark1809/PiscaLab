// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "simc/pcb/StrokeFont.h"

#include <map>

namespace simc::pcb {

namespace {

// Drawn for this program on a grid 4 wide and 6 tall: pairs of digits are
// points (x, y from the top) and a space lifts the pen.
const char* glyph(char c) {
    switch (c) {
    case 'A': return "0602204246 0444";
    case 'B': return "06003041423303 3344453606";
    case 'C': return "4130100105163645";
    case 'D': return "00062644422000";
    case 'E': return "40000646 0333";
    case 'F': return "400006 0333";
    case 'G': return "41301001051636454323";
    case 'H': return "0006 4046 0343";
    case 'I': return "1030 2026 1636";
    case 'J': return "4045361605";
    case 'K': return "0006 0440 1346";
    case 'L': return "000646";
    case 'M': return "0600234046";
    case 'N': return "06004640";
    case 'O': return "103041453616050110";
    case 'P': return "06003041423303";
    case 'Q': return "103041453616050110 2446";
    case 'R': return "06003041423303 2346";
    case 'S': return "413010010213334445361605";
    case 'T': return "0040 2026";
    case 'U': return "000516364540";
    case 'V': return "002640";
    case 'W': return "0016233640";
    case 'X': return "0046 4006";
    case 'Y': return "002340 2326";
    case 'Z': return "00400646";
    case '0': return "103041453616050110 0541";
    case '1': return "112026 1636";
    case '2': return "01103041420646";
    case '3': return "01103041423313 334445361605";
    case '4': return "36300444";
    case '5': return "400002324345361605";
    case '6': return "413010010516364544331304";
    case '7': return "004016";
    case '8': return "103041423344453616050413020110 1333";
    case '9': return "05163645413010010213 3342";
    case '-': return "1333";
    case '+': return "0343 2125";
    case '.': return "2526";
    case ',': return "2517";
    case '/': return "0640";
    case ':': return "2122 2425";
    case '_': return "0646";
    case '(': return "30212536";
    case ')': return "10212516";
    case '=': return "0242 0444";
    case '!': return "2024 2526";
    case '?': return "0110304142332324 2526";
    case '\'': return "2021";
    case '<': return "400346";
    case '>': return "004306";
    case '*': return "1234 1432 2125";
    case '#': return "1016 3036 0242 0444";
    case ' ': return "";
    default: return "0040460600"; // a box: no such letter here
    }
}

// Capital letters without accents.
std::string plain(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            out += c >= 'a' && c <= 'z' ? char(c - 32) : char(c);
            continue;
        }
        const unsigned char d = i + 1 < text.size() ? static_cast<unsigned char>(text[i + 1]) : 0;
        if (c == 0xC3) {
            static const char* const letters = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPS";
            out += letters[d & 0x1F] == 'x' ? 'X' : letters[d & 0x1F];
        } else if (c == 0xC2 && d == 0xB5) {
            out += 'U'; // micro
        } else if (c == 0xCE && d == 0xA9) {
            out += 'R'; // ohm
        } else {
            out += '\x01';
        }
        while (i + 1 < text.size() && (static_cast<unsigned char>(text[i + 1]) & 0xC0) == 0x80) ++i;
    }
    return out;
}

constexpr double kAdvance = 5.6;

} // namespace

Coord strokeWidth(const std::string& text, Coord height) {
    const std::size_t n = plain(text).size();
    return n == 0 ? 0 : Coord((double(n) * kAdvance - 1.6) * height / 6);
}

std::vector<std::vector<Pt>> strokeText(const std::string& text, Pt middle, Coord height, int rotation, bool mirrored) {
    std::vector<std::vector<Pt>> out;
    const double unit = height / 6.0;
    double x = -strokeWidth(text, height) / 2.0;
    for (char c : plain(text)) {
        std::vector<Pt> line;
        for (const char* g = glyph(c);; g += 2) {
            if (*g == ' ' || *g == 0) {
                if (line.size() > 1) out.push_back(line);
                line.clear();
                if (*g == 0) break;
                ++g;
            }
            Pt p{Coord(x + (g[0] - '0') * unit), Coord((g[1] - '3') * unit)};
            if (mirrored) p.x = -p.x;
            for (int i = 0; i < (rotation & 3); ++i) p = {-p.y, p.x};
            line.push_back(p + middle);
        }
        x += kAdvance * unit;
    }
    return out;
}

} // namespace simc::pcb

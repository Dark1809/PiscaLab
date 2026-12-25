// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#pragma once

#include <initializer_list>
#include <string>

namespace simc {

// Texts for the user that come from the modules without Qt. They are
// written in Portuguese, and the interface installs the function that looks
// up the translation. The name and the arguments follow Qt's translate(),
// so lupdate finds these texts too.
using TranslateFunction = std::string (*)(const char* context, const char* text);
inline TranslateFunction translateFunction = nullptr;

inline std::string translate(const char* context, const char* text) {
    return translateFunction ? translateFunction(context, text) : std::string(text);
}

// Puts the values in the places marked %1, %2...
inline std::string fillText(std::string text, std::initializer_list<std::string> values) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::size_t n = text[i] == '%' && i + 1 < text.size() ? std::size_t(text[i + 1] - '1') : values.size();
        if (n < values.size()) {
            out += *(values.begin() + n);
            ++i;
        } else {
            out += text[i];
        }
    }
    return out;
}

} // namespace simc

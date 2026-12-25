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

#include <array>
#include <cstdint>

namespace simc::displays {

// Drawing of a character of the usual text LCDs: 8 rows from the top, bit 4
// is the left dot. The characters 0x20 to 0x7D are ASCII, except 0x5C (yen);
// above them come arrows, the degree sign (0xDF) and some Greek letters and
// signs. The Japanese letters of the real chip are drawn as an outline box.
std::array<std::uint8_t, 8> glyph(std::uint8_t code);

} // namespace simc::displays

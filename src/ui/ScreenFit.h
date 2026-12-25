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

#include <QRect>
#include <QSize>

class QWidget;

namespace simc::ui {

// The free area (without the system panel) of the screen where `w`, or the
// window it belongs to, is or will open. With several monitors this is not
// always the primary one.
QRect screenArea(const QWidget* w);

// Gives the window its preferred size, reduced when the screen is smaller. A
// dialog whose contents need more than the screen has gets scroll bars, so
// that its buttons can always be reached.
void resizeToScreen(QWidget* window, QSize preferred);

} // namespace simc::ui

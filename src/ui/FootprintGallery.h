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

#include "Board3DWindow.h"

#include "simc/pcb/FootprintChoice.h"

#include <QDialog>

#include <vector>

class QLabel;
class QListWidget;
class QTimer;

namespace simc::ui {

// The ways a part is sold, side by side in 3D, to choose the one the user has.
class FootprintGallery : public QDialog {
    Q_OBJECT
public:
    // `part`: what is on the board now. `current`: its place in `choices`, or
    // -1 when it is not there.
    FootprintGallery(const pcb::BoardPart& part, const pcb::PartLook& look, std::vector<pcb::FootprintChoice> choices, int current, QWidget* parent);

    int chosen() const;
    QListWidget* list() const { return list_; }
    Board3DView* view() const { return view_; }
    bool ready() const { return next_ == int(choices_.size()); } // every picture is drawn

private:
    void build(int row);
    void drawNext();
    void showChoice(int row);

    pcb::BoardPart part_;
    pcb::PartLook look_;
    std::vector<pcb::FootprintChoice> choices_;
    std::vector<Scene3D> scenes_;
    QListWidget* list_;
    Board3DView* view_;
    QLabel* name_;
    QLabel* facts_;
    QTimer* work_;
    int next_ = 0;
    Renderer3D renderer_;
};

} // namespace simc::ui

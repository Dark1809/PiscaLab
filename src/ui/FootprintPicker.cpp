// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "FootprintPicker.h"

#include "BoardText.h"
#include "OwnFootprints.h"

#include <QInputDialog>

#include <algorithm>

namespace simc::ui {

std::string FootprintPicker::pick(QWidget* parent, const OwnFootprints& own, const std::string& current) {
    QStringList names, ids;
    for (const auto& id : own.ids()) {
        ids << QString::fromStdString(id);
        names << tr("%1 (meu)").arg(BoardWords::footprint(id));
    }
    auto offer = [&](const std::string& id) {
        ids << QString::fromStdString(id);
        names << QStringLiteral("%1 — %2").arg(ids.last(), BoardWords::footprint(id));
    };
    for (const auto& id : pcb::fixedFootprints()) offer(id);
    for (int n : {4, 6, 8, 14, 16, 18, 20, 24, 28, 40}) offer("DIP-" + std::to_string(n));
    for (int n : {8, 14, 16, 18, 20, 28, 40}) offer("DIP-" + std::to_string(n) + "S");
    for (int n : {8, 14, 16}) offer("SOIC-" + std::to_string(n));
    for (int n : {8, 16, 18, 20, 24, 28}) offer("SOIC-" + std::to_string(n) + "W");
    for (int n : {1, 2, 3, 4, 5, 6, 8, 10, 16}) offer("HEADER-" + std::to_string(n));
    for (int n : {1, 2, 3, 4, 5, 6, 8, 10, 16}) offer("SOCKET-" + std::to_string(n));
    for (int n : {6, 8, 10, 16, 20, 26, 40}) offer("HEADER2-" + std::to_string(n));
    for (int n : {6, 8, 10, 16, 20, 26, 40}) offer("SOCKET2-" + std::to_string(n));
    for (int n : {1, 2, 3, 4, 5, 6, 8, 10}) offer("HEADERA-" + std::to_string(n));
    for (int n : {2, 3, 4}) offer("TERMINAL-" + std::to_string(n));
    for (int n : {2, 3, 4}) offer("TERMINAL35-" + std::to_string(n));
    for (int n : {2, 3, 4, 5, 6}) offer("JST-XH-" + std::to_string(n));
    for (int n : {2, 3, 4, 5, 6}) offer("JST-PH-" + std::to_string(n));
    bool ok = false;
    const QString chosen = QInputDialog::getItem(parent, tr("Outro encapsulamento"), tr("Escolha o encapsulamento. Depois confira na tabela em que furo entra cada pino."),
                                               names, std::max(0, int(ids.indexOf(QString::fromStdString(current)))), false, &ok);
    const auto i = names.indexOf(chosen);
    return ok && i >= 0 ? ids[i].toStdString() : std::string();
}

} // namespace simc::ui

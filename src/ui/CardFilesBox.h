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

#include <QWidget>

class QTreeWidget;

namespace simc::ui {

class EditorDocument;

// The files on the SD card of a part, in the properties: see, save, put and
// take them away. The card stays in the project (EditorDocument::memory).
class CardFilesBox : public QWidget {
    Q_OBJECT
public:
    CardFilesBox(EditorDocument* doc, int partId, QWidget* parent = nullptr);

    // `card`: name on the card; `path`: on the computer. False, with the reason,
    // when it could not be done.
    bool put(const QString& path, QString* error);
    bool save(const QString& card, const QString& path, QString* error) const;
    void remove(const QString& card);
    void view(const QString& card);

private:
    QString chosen() const;

    EditorDocument* doc_;
    int partId_;
    QTreeWidget* list_ = nullptr;
};

} // namespace simc::ui

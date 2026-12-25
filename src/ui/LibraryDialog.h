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

#include <QCoreApplication>
#include <QDialog>

#include <string>
#include <vector>

class QLabel;
class QListWidget;
class QPushButton;
class QTableWidget;

namespace simc::library {
class LibraryManager;
}

namespace simc::ui {

// Texts shared by the library panel and dialog.
struct LibraryText {
    Q_DECLARE_TR_FUNCTIONS(LibraryText)

public:
    // Categories of the basic library, in the order of telas/Imagem 7.
    static std::vector<std::string> categoryOrder();
    // "Como simula" column: how a component of this base kind simulates.
    static QString howItSimulates(const std::string& base, bool generic);
    // Free licences (CC0, CC-BY, CC-BY-SA, MIT, BSD, GPL...).
    static bool isFreeLicense(const std::string& license);
    // Path with the home folder written as "~".
    static QString shortPath(const std::string& path);
};

// "Bibliotecas de componentes" (telas/Imagem 7): the ordered list of
// libraries on the left, details of the selected one on the right.
// Every button is an explicit user action; the list is saved right away.
class LibraryDialog : public QDialog {
    Q_OBJECT
public:
    explicit LibraryDialog(library::LibraryManager* libs, QWidget* parent = nullptr);

    QListWidget* list() const { return list_; }

signals:
    // Something changed (order, active, added, removed, imported).
    void librariesChanged();

private:
    void refresh(int select);
    void showDetails(int index);
    void changed(int select);
    int current() const;
    void createLibrary();
    void addExisting();
    void exportZip();
    void importZip();
    void removeFromList();
    void openFolder();

    library::LibraryManager* libs_;
    QListWidget* list_ = nullptr;
    QLabel* title_ = nullptr;
    QWidget* titleBadges_ = nullptr;
    QLabel* info_ = nullptr;
    QTableWidget* table_ = nullptr;
    QLabel* note_ = nullptr;
    QPushButton* up_ = nullptr;
    QPushButton* down_ = nullptr;
    QPushButton* remove_ = nullptr;
    QPushButton* export_ = nullptr;
    QPushButton* open_ = nullptr;
};

} // namespace simc::ui

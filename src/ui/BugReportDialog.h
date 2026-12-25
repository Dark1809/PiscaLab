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

#include "simc/core/Schematic.h"

#include <QByteArray>
#include <QDialog>
#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace simc::ui {

// What goes into a bug report. Nothing here is sent: it becomes a .zip that
// the person attaches to an issue by hand. The path of the home folder, which
// has the name of the user, is taken out of every text.
struct BugReport {
    QString happened, expected;
    QByteArray circuit;                    // .simc; empty = not included
    QList<QPair<QString, QString>> programs; // name inside the .zip, file on disk
    QString log, netlist;

    // The circuit and the chip programs it uses. In the copy, the program is
    // called by the name it has inside the .zip.
    void setCircuit(const Schematic& s, bool withPrograms);

    static QString version(); // "0.1.0 (a1b2c3d 2026-12-25 10:00)"
    static QString system();  // distribution, desktop and Qt
    static QString withoutHome(QString text);
    QString text() const;
    bool save(const QString& zipPath, QString* error) const;

    // Page of the form, already filled in, in the language of the interface.
    // Empty when the address of the project is not known.
    static QUrl formUrl(const QString& repository, const QString& language, const QString& happened,
                        const QString& expected);
};

// Ajuda → Relatar um defeito.
class BugReportDialog : public QDialog {
    Q_OBJECT
public:
    // `circuit` is null when no circuit is open.
    BugReportDialog(const Schematic* circuit, const QString& log, const QString& netlist, QWidget* parent = nullptr);

    BugReport report() const; // with only what the person left ticked
    bool savePackage(const QString& path);

private:
    void choosePackage();

    const Schematic* circuit_;
    QString logText_, netlistText_;
    QPlainTextEdit* happened_ = nullptr;
    QPlainTextEdit* expected_ = nullptr;
    QCheckBox* withCircuit_ = nullptr;
    QCheckBox* withPrograms_ = nullptr;
    QCheckBox* withLog_ = nullptr;
    QLabel* message_ = nullptr;
};

} // namespace simc::ui

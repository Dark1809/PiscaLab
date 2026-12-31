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

#include <QDateTime>
#include <QMap>
#include <QObject>
#include <QTimer>

namespace simc::ui {

// Tells when the programs of the chips are compiled again. It looks at the
// files now and then instead of asking the system to say it, because compilers
// replace the file, or write it in pieces: it waits until it stands still.
class ProgramWatch : public QObject {
    Q_OBJECT
public:
    static constexpr int kEvery = 400; // ms

    explicit ProgramWatch(QObject* parent = nullptr);
    void add(const QString& file, const QString& reference); // as it is now
    void clear();

signals:
    void changed(const QStringList& references); // the chips that run it

private:
    struct State {
        QDateTime time;
        qint64 size = -1;
        bool operator==(const State& o) const { return time == o.time && size == o.size; }
    };
    struct Watched {
        State used, seen;
        QStringList references;
    };
    static State look(const QString& file);
    void check();

    QTimer timer_;
    QMap<QString, Watched> files_;
};

} // namespace simc::ui

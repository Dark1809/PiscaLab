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

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkAccessManager;

namespace simc::ui {

// Asks GitHub, at most once a day, which is the latest release of the
// project (SIMC_REPOSITORY). Nothing is downloaded or installed: the window
// only shows a button that opens the page of the release. No answer (no
// internet, no release yet) is not an error and shows nothing.
class UpdateCheck : public QObject {
    Q_OBJECT
public:
    struct Release {
        QString version; // "0.2.0"
        QUrl page;
        bool isValid() const { return !version.isEmpty(); }
    };
    explicit UpdateCheck(QString repository, QObject* parent = nullptr);
    // The one of the application, for the repository in Brand.
    static UpdateCheck& instance();

    // The choice of the user (menu Ajuda), kept in inicio.ini.
    static bool enabled();
    void setEnabled(bool on);
    bool available() const { return !repository_.isEmpty(); }

    // Called by main() only, so that the tests never use the network.
    void start();
    // The release newer than this program, or an invalid one.
    Release newer() const;

    void setAddress(const QUrl& address) { address_ = address; } // for the tests
    static QUrl addressFor(const QString& repository);
    static bool isNewer(const QString& version, const QString& than);
    // An answer that is not a release of `repository` comes back invalid.
    static Release parse(const QByteArray& json, const QString& repository);

signals:
    void changed();

private:
    QString repository_;
    QUrl address_;
    Release latest_;
    QNetworkAccessManager* network_ = nullptr;
};

} // namespace simc::ui

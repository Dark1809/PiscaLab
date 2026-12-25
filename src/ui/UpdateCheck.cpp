// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "UpdateCheck.h"
#include "Brand.h"
#include "Language.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSettings>
#include <QVersionNumber>

namespace simc::ui {

namespace {

const QString kEnabled = QStringLiteral("atualizacao/avisar");
const QString kChecked = QStringLiteral("atualizacao/consulta");
const QString kVersion = QStringLiteral("atualizacao/versao");
const QString kPage = QStringLiteral("atualizacao/pagina");

// "v0.2.0" → 0.2.0; null when it is not a plain version number.
QVersionNumber number(QString text) {
    if (text.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) text.remove(0, 1);
    static const QRegularExpression plain(QStringLiteral("^[0-9]+(\\.[0-9]+)*$"));
    return plain.match(text).hasMatch() ? QVersionNumber::fromString(text).normalized() : QVersionNumber();
}

} // namespace

UpdateCheck::UpdateCheck(QString repository, QObject* parent)
    : QObject(parent), repository_(std::move(repository)), address_(addressFor(repository_)) {}

UpdateCheck& UpdateCheck::instance() {
    static auto* check = new UpdateCheck(Brand::repository(), QCoreApplication::instance());
    return *check;
}

bool UpdateCheck::enabled() { return appSettings().value(kEnabled, true).toBool(); }

void UpdateCheck::setEnabled(bool on) {
    appSettings().setValue(kEnabled, on);
    emit changed();
    if (on) start();
}

QUrl UpdateCheck::addressFor(const QString& repository) {
    const QString site = QStringLiteral("https://github.com/");
    if (!repository.startsWith(site)) return {};
    return QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(repository.mid(site.size())));
}

bool UpdateCheck::isNewer(const QString& version, const QString& than) {
    const QVersionNumber a = number(version), b = number(than);
    return !a.isNull() && !b.isNull() && a > b;
}

UpdateCheck::Release UpdateCheck::parse(const QByteArray& json, const QString& repository) {
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    QString version = o.value(QStringLiteral("tag_name")).toString();
    const QString page = o.value(QStringLiteral("html_url")).toString();
    // The button opens this address: only pages of the project itself.
    if (number(version).isNull() || !page.startsWith(repository + QStringLiteral("/releases/"), Qt::CaseInsensitive)) return {};
    if (version.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) version.remove(0, 1);
    return {version, QUrl(page)};
}

UpdateCheck::Release UpdateCheck::newer() const {
    return enabled() && isNewer(latest_.version, QStringLiteral(SIMC_VERSION)) ? latest_ : Release();
}

void UpdateCheck::start() {
    if (!enabled() || !available() || address_.isEmpty()) return;
    QSettings settings = appSettings();
    // What the last answer said, until there is a new one.
    const QString page = settings.value(kPage).toString();
    if (!latest_.isValid() && page.startsWith(repository_ + QStringLiteral("/releases/"), Qt::CaseInsensitive)) {
        latest_ = {settings.value(kVersion).toString(), QUrl(page)};
        emit changed();
    }
    const QDateTime last = settings.value(kChecked).toDateTime(), now = QDateTime::currentDateTimeUtc();
    if (last.isValid() && last <= now && last.secsTo(now) < 24 * 3600) return;

    if (!network_) network_ = new QNetworkAccessManager(this);
    QNetworkRequest request(address_);
    request.setHeader(QNetworkRequest::UserAgentHeader, Brand::name());
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(15000);
    QNetworkReply* reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 0) return; // no internet: tries again the next time
        QSettings settings = appSettings();
        settings.setValue(kChecked, QDateTime::currentDateTimeUtc());
        if (reply->error() != QNetworkReply::NoError) return;
        const Release found = parse(reply->readAll(), repository_);
        if (!found.isValid()) return;
        latest_ = found;
        settings.setValue(kVersion, found.version);
        settings.setValue(kPage, found.page.toString());
        emit changed();
    });
}

} // namespace simc::ui

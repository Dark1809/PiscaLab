// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "Language.h"

#include "simc/core/Text.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

namespace simc::ui {

namespace {
QString g_code = QStringLiteral("pt_BR");
QTranslator* g_texts = nullptr;
QTranslator* g_qtTexts = nullptr;

void replaceTranslator(QTranslator*& slot, QTranslator* next) {
    if (slot) {
        QCoreApplication::removeTranslator(slot);
        delete slot;
    }
    slot = next;
    if (next) QCoreApplication::installTranslator(next);
}
} // namespace

QSettings appSettings() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral(SIMC_APP_ID), QStringLiteral("inicio"));
}

QVector<Language::Info> Language::all() {
    return {{QStringLiteral("pt_BR"), QStringLiteral("Português")},
            {QStringLiteral("en"), QStringLiteral("English")},
            {QStringLiteral("zh_TW"), QStringLiteral("繁體中文")}};
}

QString Language::current() { return g_code; }

QString Language::preferred() {
    const QString saved = appSettings().value(QStringLiteral("aparencia/idioma")).toString();
    for (const auto& l : all())
        if (l.code == saved) return saved;
    switch (QLocale::system().language()) {
    case QLocale::Portuguese: return QStringLiteral("pt_BR");
    case QLocale::Chinese: return QStringLiteral("zh_TW");
    default: return QStringLiteral("en");
    }
}

void Language::apply(const QString& code) {
    g_code = QStringLiteral("pt_BR");
    for (const auto& l : all())
        if (l.code == code) g_code = code;

    QTranslator* texts = nullptr;
    if (g_code != QLatin1String("pt_BR")) {
        texts = new QTranslator;
        if (!texts->load(QStringLiteral(":/idiomas/piscalab_%1.qm").arg(g_code))) {
            delete texts;
            texts = nullptr;
        }
    }
    replaceTranslator(g_texts, texts);
    // Buttons and windows of Qt itself (file dialogs, "Cancelar").
    auto* qt = new QTranslator;
    if (!qt->load(QStringLiteral("qtbase_") + g_code, QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        delete qt;
        qt = nullptr;
    }
    replaceTranslator(g_qtTexts, qt);

    QLocale::setDefault(g_code == QLatin1String("en")      ? QLocale(QLocale::English, QLocale::UnitedStates)
                        : g_code == QLatin1String("zh_TW") ? QLocale(QLocale::Chinese, QLocale::TraditionalChineseScript, QLocale::Taiwan)
                                                           : QLocale(QLocale::Portuguese, QLocale::Brazil));
    simc::translateFunction = [](const char* context, const char* text) {
        return QCoreApplication::translate(context, text).toStdString();
    };
}

QChar Language::decimalPoint() { return QLatin1Char(g_code == QLatin1String("pt_BR") ? ',' : '.'); }

QString Language::libraryText(const std::string& text) {
    return text.empty() ? QString() : QCoreApplication::translate("Library", text.c_str());
}

QString Language::manualFile() {
    const QString language = current().startsWith(QLatin1String("pt")) ? QStringLiteral("pt")
                             : current().startsWith(QLatin1String("zh")) ? QStringLiteral("zh-TW")
                                                                         : QStringLiteral("en");
    const QString name = QStringLiteral("/PiscaLab-manual-%1.pdf").arg(language);
    for (const QString& folder : {QCoreApplication::applicationDirPath() + QStringLiteral("/../share/" SIMC_APP_ID "/manual"),
                                  QStringLiteral(SIMC_MANUAL_DIR)})
        if (const QFileInfo file(folder + name); file.isFile()) return file.canonicalFilePath();
    return {};
}

} // namespace simc::ui

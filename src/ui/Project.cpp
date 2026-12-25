// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "Project.h"

#include "Language.h"
#include "SchematicFile.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace simc::ui {

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Project) };
} // namespace

QString Project::defaultFolder() {
    QSettings s = appSettings();
    const QString last = s.value(QStringLiteral("projetos/pasta")).toString();
    if (!last.isEmpty()) return last;
    return QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(Text::tr("Circuitos"));
}

void Project::setDefaultFolder(const QString& folder) {
    QSettings s = appSettings();
    s.setValue(QStringLiteral("projetos/pasta"), folder);
}

QString Project::suggestedName(const QString& folder) {
    for (int n = 1;; ++n) {
        const QString name = Text::tr("Projeto %1").arg(n);
        if (!QFileInfo::exists(QDir(folder).filePath(name))) return name;
    }
}

QString Project::filePath(const QString& folder, const QString& name) {
    return QDir::cleanPath(folder.trimmed() + QLatin1Char('/') + name + QLatin1Char('/') + name + QLatin1String(".simc"));
}

QString Project::problem(const QString& folder, const QString& name) {
    if (name.trimmed().isEmpty()) return Text::tr("Dê um nome ao projeto.");
    if (name.contains(QLatin1Char('/'))) return Text::tr("O nome não pode ter a barra \"/\". Use um traço, por exemplo.");
    if (name.startsWith(QLatin1Char('.'))) return Text::tr("O nome não pode começar com ponto: a pasta ficaria escondida.");
    // Linux file names hold 255 bytes, ".simc" included.
    if (name.toUtf8().size() > 250) return Text::tr("O nome é comprido demais. Use um nome mais curto.");
    if (folder.trimmed().isEmpty()) return Text::tr("Escolha a pasta onde o projeto vai ficar.");
    if (!QDir::isAbsolutePath(folder.trimmed()))
        return Text::tr("Escreva o caminho completo da pasta, começando com \"/\", ou use o botão Escolher.");
    if (QFileInfo::exists(QDir(folder.trimmed()).filePath(name)))
        return Text::tr("Já existe \"%1\" nessa pasta. Escolha outro nome.").arg(name);
    return {};
}

bool Project::create(const QString& folder, const QString& name, const Schematic& s, QString* path, QString* error) {
    if (const QString why = problem(folder, name); !why.isEmpty()) {
        if (error) *error = why;
        return false;
    }
    const QString file = filePath(folder, name);
    const QString dir = QFileInfo(file).absolutePath();
    if (!QDir().mkpath(dir)) {
        if (error)
            *error = Text::tr("Não consegui criar a pasta %1. Veja se você tem permissão para gravar nela ou escolha outra.").arg(dir);
        return false;
    }
    if (!SchematicFile::save(s, file, error)) return false;
    setDefaultFolder(QDir::cleanPath(folder.trimmed()));
    if (path) *path = file;
    return true;
}

QVector<RecentProjects::Entry> RecentProjects::list() {
    QVector<Entry> out;
    QSettings s = appSettings();
    const int n = s.beginReadArray(QStringLiteral("recentes"));
    for (int i = 0; i < n && out.size() < kMax; ++i) {
        s.setArrayIndex(i);
        Entry e{s.value(QStringLiteral("arquivo")).toString(),
                QDateTime::fromString(s.value(QStringLiteral("aberto")).toString(), Qt::ISODate)};
        if (!e.path.isEmpty()) out.push_back(e);
    }
    s.endArray();
    return out;
}

void RecentProjects::write(const QVector<Entry>& entries) {
    QSettings s = appSettings();
    s.remove(QStringLiteral("recentes"));
    s.beginWriteArray(QStringLiteral("recentes"), int(entries.size()));
    for (int i = 0; i < entries.size(); ++i) {
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("arquivo"), entries[i].path);
        s.setValue(QStringLiteral("aberto"), entries[i].opened.toString(Qt::ISODate));
    }
    s.endArray();
}

void RecentProjects::add(const QString& path) {
    const QString full = QFileInfo(path).absoluteFilePath();
    QVector<Entry> all = list();
    all.removeIf([&](const Entry& e) { return e.path == full; });
    all.prepend({full, QDateTime::currentDateTime()});
    if (all.size() > kMax) all.resize(kMax);
    write(all);
}

void RecentProjects::remove(const QString& path) {
    QVector<Entry> all = list();
    all.removeIf([&](const Entry& e) { return e.path == path; });
    write(all);
}

} // namespace simc::ui

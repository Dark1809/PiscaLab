// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "BugReportDialog.h"
#include "Brand.h"
#include "Language.h"
#include "ScreenFit.h"
#include "SchematicFile.h"
#include "simc/library/Library.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace simc::ui {

namespace {

bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.flush();
}

} // namespace

void BugReport::setCircuit(const Schematic& s, bool withPrograms) {
    programs.clear();
    QJsonObject root = QJsonDocument::fromJson(SchematicFile::toJson(s)).object();
    // Every program is renamed, included or not: its folder is private.
    for (const QString& list : root.keys()) {
        if (!root.value(list).isArray()) continue;
        QJsonArray items = root.value(list).toArray();
        for (qsizetype i = 0; i < items.size(); ++i) {
            QJsonObject part = items[i].toObject();
            QJsonObject box = part.value(QStringLiteral("definicao")).toObject();
            const QString path = box.value(QStringLiteral("programa")).toString();
            if (path.isEmpty()) continue;
            QString name;
            for (const auto& p : programs)
                if (p.second == path) name = p.first;
            if (name.isEmpty()) {
                name = QFileInfo(path).fileName();
                for (const auto& p : programs)
                    if (p.first == name) name = QStringLiteral("%1-%2").arg(programs.size() + 1).arg(name);
                programs.append({name, path});
            }
            box[QStringLiteral("programa")] = name;
            part[QStringLiteral("definicao")] = box;
            items[i] = part;
        }
        root[list] = items;
    }
    if (!withPrograms) programs.clear();
    circuit = withoutHome(QString::fromUtf8(QJsonDocument(root).toJson())).toUtf8();
}

QString BugReport::version() {
    return QStringLiteral("%1 (%2)").arg(QStringLiteral(SIMC_VERSION), QStringLiteral(SIMC_BUILD_INFO));
}

QString BugReport::system() {
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    return QStringLiteral("%1, %2, Qt %3%4")
        .arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(), QString::fromLatin1(qVersion()),
             desktop.isEmpty() ? QString() : QStringLiteral(", ") + desktop);
}

QString BugReport::withoutHome(QString text) {
    const QString home = QDir::homePath();
    if (home.size() > 1) text.replace(home, QStringLiteral("~"));
    return text;
}

QString BugReport::text() const {
    return QStringLiteral("%1 %2\n%3\n\n== %4\n%5\n\n== %6\n%7\n")
        .arg(Brand::name(), version(), system(), BugReportDialog::tr("O que aconteceu?"), withoutHome(happened),
             BugReportDialog::tr("O que você esperava?"), withoutHome(expected));
}

bool BugReport::save(const QString& zipPath, QString* error) const {
    QTemporaryDir temp;
    const QString folder = temp.filePath(QStringLiteral("defeito"));
    bool ok = temp.isValid() && QDir().mkpath(folder);
    const auto put = [&](const char* name, const QByteArray& data) {
        if (ok && !data.isEmpty()) ok = writeFile(folder + QLatin1Char('/') + QString::fromLatin1(name), data);
    };
    put("relato.txt", text().toUtf8());
    put("circuito.simc", circuit);
    put("log.txt", withoutHome(log).toUtf8());
    put("netlist.cir", withoutHome(netlist).toUtf8());
    if (!ok) {
        if (error) *error = BugReportDialog::tr("Não foi possível preparar os arquivos do pacote.");
        return false;
    }
    for (const auto& [name, path] : programs)
        if (!QFile::copy(path, folder + QLatin1Char('/') + name)) {
            if (error)
                *error = BugReportDialog::tr("Não foi possível ler o programa %1. Desmarque o programa e salve de novo.").arg(path);
            return false;
        }
    std::string why;
    if (library::LibraryManager::exportZip(folder.toStdString(), zipPath.toStdString(), &why)) return true;
    if (error) *error = QString::fromStdString(why);
    return false;
}

QUrl BugReport::formUrl(const QString& repository, const QString& language, const QString& happened,
                        const QString& expected) {
    if (repository.isEmpty()) return {};
    // The files of .github/ISSUE_TEMPLATE and the ids of their fields.
    const QString form = language.startsWith(QLatin1String("pt"))   ? QStringLiteral("1-defeito.yml")
                         : language.startsWith(QLatin1String("zh")) ? QStringLiteral("3-bug-zh-TW.yml")
                                                                    : QStringLiteral("2-bug-en.yml");
    // Browsers and GitHub refuse very long addresses; the .zip has it all.
    const auto encoded = [](const QString& text) {
        return QString::fromLatin1(QUrl::toPercentEncoding(withoutHome(text).left(600)));
    };
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("template"), form);
    query.addQueryItem(QStringLiteral("version"), encoded(version()));
    query.addQueryItem(QStringLiteral("system"), encoded(system()));
    if (!happened.isEmpty()) query.addQueryItem(QStringLiteral("happened"), encoded(happened));
    if (!expected.isEmpty()) query.addQueryItem(QStringLiteral("expected"), encoded(expected));
    QUrl url(repository + QStringLiteral("/issues/new"));
    url.setQuery(query);
    return url;
}

BugReportDialog::BugReportDialog(const Schematic* circuit, const QString& log, const QString& netlist, QWidget* parent)
    : QDialog(parent), circuit_(circuit), logText_(log), netlistText_(netlist) {
    setWindowTitle(tr("Relatar um defeito"));
    auto* col = new QVBoxLayout(this);
    col->setContentsMargins(20, 18, 20, 16);
    col->setSpacing(10);
    const auto label = [&](const QString& text) {
        auto* l = new QLabel(text);
        l->setWordWrap(true);
        col->addWidget(l);
        return l;
    };
    const auto field = [&](const QString& title, const char* name, const QString& hint) {
        label(title)->setObjectName(QStringLiteral("panelTitle"));
        auto* edit = new QPlainTextEdit;
        edit->setObjectName(QString::fromLatin1(name));
        edit->setPlaceholderText(hint);
        edit->setTabChangesFocus(true);
        edit->setMinimumHeight(70);
        col->addWidget(edit, 1);
        return edit;
    };
    label(tr("O %1 não envia nada sozinho. Ele prepara um arquivo .zip, e você decide se quer publicar.").arg(Brand::name()));
    happened_ = field(tr("O que aconteceu?"), "bugHappened",
                      tr("Conte os passos. Exemplo: cliquei em Rodar e o LED ficou aceso o tempo todo."));
    expected_ = field(tr("O que você esperava?"), "bugExpected", tr("Exemplo: o LED devia piscar a cada segundo."));

    label(tr("O que vai no pacote"))->setObjectName(QStringLiteral("panelTitle"));
    label(tr("Versão: %1").arg(BugReport::version()) + QLatin1Char('\n') + tr("Sistema: %1").arg(BugReport::system()));
    QStringList names;
    if (circuit_) {
        BugReport all;
        all.setCircuit(*circuit_, true);
        for (const auto& p : all.programs) names << p.first;
    }
    withCircuit_ = new QCheckBox(tr("O circuito aberto"));
    withCircuit_->setObjectName(QStringLiteral("bugCircuit"));
    withCircuit_->setEnabled(circuit_);
    withCircuit_->setChecked(circuit_);
    withPrograms_ = new QCheckBox(names.isEmpty() ? tr("O programa do chip") : tr("O programa do chip: %1").arg(names.join(QStringLiteral(", "))));
    withPrograms_->setObjectName(QStringLiteral("bugPrograms"));
    withPrograms_->setEnabled(!names.isEmpty());
    withPrograms_->setChecked(!names.isEmpty());
    withLog_ = new QCheckBox(tr("O log do simulador e a netlist"));
    withLog_->setObjectName(QStringLiteral("bugLog"));
    const bool hasLog = !logText_.isEmpty() || !netlistText_.isEmpty();
    withLog_->setEnabled(hasLog);
    withLog_->setChecked(hasLog);
    for (auto* box : {withCircuit_, withPrograms_, withLog_}) col->addWidget(box);
    // The program only makes sense together with the circuit that runs it.
    connect(withCircuit_, &QCheckBox::toggled, this, [this, any = !names.isEmpty()](bool on) {
        withPrograms_->setEnabled(on && any);
        if (!on) withPrograms_->setChecked(false);
    });

    const bool known = !Brand::repository().isEmpty();
    label(known ? tr("1. Salve o pacote. 2. Abra o formulário e arraste o .zip para dentro dele. É preciso ter uma conta no GitHub, "
                     "que é grátis. O que você escrever e anexar ali fica público.")
                : tr("Salve o pacote e anexe o .zip numa issue nova, na página do projeto no GitHub. O que você escrever e anexar "
                     "ali fica público."));
    message_ = label(QString());
    message_->setObjectName(QStringLiteral("bugMessage"));
    message_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* row = new QHBoxLayout;
    auto* close = new QPushButton(tr("Fechar"));
    auto* save = new QPushButton(tr("Salvar pacote…"));
    save->setObjectName(QStringLiteral("primaryButton"));
    row->addWidget(close);
    row->addStretch(1);
    row->addWidget(save);
    for (auto* b : {close, save}) b->setAutoDefault(false);
    if (known) {
        auto* open = new QPushButton(tr("Abrir o formulário"));
        open->setObjectName(QStringLiteral("bugOpenForm"));
        open->setAutoDefault(false);
        row->addWidget(open);
        connect(open, &QPushButton::clicked, this, [this] {
            const QUrl url = BugReport::formUrl(Brand::repository(), Language::current(), happened_->toPlainText(),
                                                expected_->toPlainText());
            if (!QDesktopServices::openUrl(url))
                message_->setText(tr("Não foi possível abrir o navegador. O endereço é: %1").arg(Brand::repository() + QStringLiteral("/issues")));
        });
    }
    col->addLayout(row);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &BugReportDialog::choosePackage);
    resizeToScreen(this, {620, 640});
}

BugReport BugReportDialog::report() const {
    BugReport r;
    r.happened = happened_->toPlainText().trimmed();
    r.expected = expected_->toPlainText().trimmed();
    if (circuit_ && withCircuit_->isChecked()) r.setCircuit(*circuit_, withPrograms_->isChecked());
    if (withLog_->isChecked()) {
        r.log = logText_;
        r.netlist = netlistText_;
    }
    return r;
}

bool BugReportDialog::savePackage(const QString& path) {
    QString error;
    const bool ok = report().save(path, &error);
    message_->setText(ok ? tr("Pacote salvo em %1").arg(path) : error);
    return ok;
}

void BugReportDialog::choosePackage() {
    QString folder = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (!QFileInfo(folder).isDir()) folder = QDir::homePath();
    const QString name = QStringLiteral("%1-%2-%3.zip")
                             .arg(Brand::name(), tr("defeito", "file name"),
                                  QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmm")));
    QString path = QFileDialog::getSaveFileName(this, tr("Salvar pacote"), folder + QLatin1Char('/') + name,
                                                tr("Arquivo zip (*.zip)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) path += QStringLiteral(".zip");
    savePackage(path);
}

} // namespace simc::ui

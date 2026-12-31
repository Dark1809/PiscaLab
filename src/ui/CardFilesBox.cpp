// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "CardFilesBox.h"

#include "EditorDocument.h"

#include "simc/core/CardDisk.h"

#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace simc::ui {
namespace {
constexpr int kMostShown = 200000; // bytes, in the window that shows a file

CardDisk diskOf(const EditorDocument* doc, int partId) {
    const ChipMemory* kept = doc->memory(partId);
    return kept ? CardDisk(*kept) : CardDisk();
}
} // namespace

CardFilesBox::CardFilesBox(EditorDocument* doc, int partId, QWidget* parent) : QWidget(parent), doc_(doc), partId_(partId) {
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    auto* title = new QLabel(tr("Arquivos no cartão"));
    title->setObjectName("help");
    title->setToolTip(tr("O que o programa grava aparece aqui depois de Parar, e fica no projeto quando você salva."));
    v->addWidget(title);

    const CardDisk disk = diskOf(doc_, partId_);
    const auto files = disk.files();
    auto* note = new QLabel;
    note->setObjectName("help");
    note->setWordWrap(true);
    list_ = new QTreeWidget;
    list_->setObjectName("cardFiles");
    list_->setHeaderHidden(true);
    list_->setRootIsDecorated(false);
    list_->setColumnCount(2);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    for (const auto& f : files) {
        auto* item = new QTreeWidgetItem(list_, {QString::fromStdString(f.path), QLocale().formattedDataSize(f.size, 0)});
        item->setToolTip(0, QLocale().toString(QDateTime(QDate(f.year, f.month, f.day), QTime(f.hour, f.minute)), QLocale::ShortFormat));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    }
    list_->setFixedHeight(std::clamp(int(files.size()), 2, 6) * 24 + 6);
    if (list_->topLevelItemCount() > 0) list_->setCurrentItem(list_->topLevelItem(0));
    list_->setVisible(!files.empty());
    note->setVisible(files.empty());
    note->setText(disk.readable() ? tr("O cartão está vazio, já formatado em FAT16.")
                                  : tr("O programa formatou o cartão de outro jeito, e o PiscaLab só mostra arquivos em FAT16."));
    v->addWidget(list_);
    v->addWidget(note);

    auto* buttons = new QGridLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    const auto button = [&](const QString& text, const char* name, int row, int column, bool enabled, auto fn) {
        auto* b = new QPushButton(text);
        b->setObjectName(name);
        b->setEnabled(enabled);
        connect(b, &QPushButton::clicked, this, fn);
        buttons->addWidget(b, row, column);
        return b;
    };
    button(tr("Ver"), "cardView", 0, 0, !files.empty(), [this] { view(chosen()); });
    button(tr("Salvar como…"), "cardSave", 0, 1, !files.empty(), [this] {
        const QString card = chosen(), folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString path = QFileDialog::getSaveFileName(this, tr("Salvar arquivo do cartão"), folder + QLatin1Char('/') + QFileInfo(card).fileName());
        QString error;
        if (!path.isEmpty() && !save(card, path, &error)) QMessageBox::warning(this, tr("Salvar arquivo do cartão"), error);
    })->setToolTip(tr("Copia o arquivo do cartão para o seu computador."));
    button(tr("Pôr arquivo…"), "cardPut", 1, 0, disk.readable(), [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Pôr um arquivo no cartão"));
        QString error;
        if (!path.isEmpty() && !put(path, &error)) QMessageBox::warning(this, tr("Pôr um arquivo no cartão"), error);
    })->setToolTip(tr("Copia um arquivo do computador para o cartão. O nome fica com até 8 letras e 3 de extensão, "
                      "como a biblioteca SD do Arduino espera."));
    button(tr("Tirar"), "cardRemove", 1, 1, !files.empty(), [this] { remove(chosen()); })->setToolTip(tr("Apaga este arquivo do cartão."));
    v->addLayout(buttons);
    if (doc_->memory(partId_)) {
        auto* format = new QPushButton(tr("Formatar o cartão"));
        format->setObjectName("cardFormat");
        format->setToolTip(tr("Apaga tudo e deixa o cartão como novo."));
        connect(format, &QPushButton::clicked, this, [this] { doc_->setMemory(partId_, {}); });
        v->addWidget(format);
    }
}

QString CardFilesBox::chosen() const {
    const auto* item = list_->currentItem();
    return item ? item->text(0) : QString();
}

bool CardFilesBox::put(const QString& path, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = tr("Não consegui ler %1: %2").arg(path, f.errorString());
        return false;
    }
    CardDisk disk = diskOf(doc_, partId_);
    const QFileInfo info(path);
    const QString full = tr("%1 não cabe no cartão, que tem 64 MB.").arg(info.fileName());
    if (info.size() > qint64(CardDisk::kSectors) * 512) {
        *error = full;
        return false;
    }
    const QByteArray data = f.readAll();
    const QDateTime when = info.lastModified();
    CardDisk::File file{CardDisk::shortName(info.fileName().toStdString()), std::uint32_t(data.size()), std::max(1980, when.date().year()),
                        when.date().month(), when.date().day(), when.time().hour(), when.time().minute()};
    if (!disk.put(file, {data.begin(), data.end()})) {
        *error = full;
        return false;
    }
    doc_->setMemory(partId_, disk.memory());
    return true;
}

bool CardFilesBox::save(const QString& card, const QString& path, QString* error) const {
    const auto data = diskOf(doc_, partId_).content(card.toStdString());
    QSaveFile f(path);
    if (data && f.open(QIODevice::WriteOnly) && f.write(reinterpret_cast<const char*>(data->data()), qint64(data->size())) == qint64(data->size()) &&
        f.commit())
        return true;
    *error = tr("Não consegui gravar %1: %2").arg(path, f.errorString());
    return false;
}

void CardFilesBox::remove(const QString& card) {
    CardDisk disk = diskOf(doc_, partId_);
    if (disk.remove(card.toStdString())) doc_->setMemory(partId_, disk.memory());
}

void CardFilesBox::view(const QString& card) {
    const auto data = diskOf(doc_, partId_).content(card.toStdString());
    if (!data) return;
    auto* dialog = new QDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("cardText");
    dialog->setWindowTitle(card);
    dialog->resize(520, 420);
    auto* v = new QVBoxLayout(dialog);
    const auto shown = QByteArray(reinterpret_cast<const char*>(data->data()), qsizetype(std::min<std::size_t>(data->size(), kMostShown)));
    auto* text = new QPlainTextEdit;
    text->setReadOnly(true);
    text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    // Something that is not text: byte by byte.
    if (shown.contains('\0')) text->setPlainText(QString::fromLatin1(shown.left(4096).toHex(' ').toUpper()));
    else text->setPlainText(QString::fromUtf8(shown));
    v->addWidget(text);
    if (data->size() > kMostShown) v->addWidget(new QLabel(tr("Só o começo do arquivo. Use Salvar como… para ter tudo.")));
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
    v->addWidget(buttons);
    dialog->show();
}

} // namespace simc::ui

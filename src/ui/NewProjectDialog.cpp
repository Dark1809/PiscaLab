// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "NewProjectDialog.h"
#include "ScreenFit.h"
#include "SheetDialog.h"
#include "Language.h"

#include "Project.h"
#include "SchematicView.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace simc::ui {

NewProjectDialog::NewProjectDialog(const QVector<ExampleInfo>& examples, QWidget* parent)
    : QDialog(parent), examples_(examples) {
    setWindowTitle(tr("Novo projeto"));
    resizeToScreen(this, {720, 540});
    auto* col = new QVBoxLayout(this);
    col->setContentsMargins(20, 18, 20, 16);
    col->setSpacing(10);

    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(10);
    folder_ = new QLineEdit(Project::defaultFolder());
    folder_->setObjectName(QStringLiteral("projectFolder"));
    name_ = new QLineEdit(Project::suggestedName(folder_->text()));
    name_->setObjectName(QStringLiteral("projectName"));
    name_->selectAll();
    auto* browse = new QPushButton(tr("Escolher…"));
    browse->setAutoDefault(false);
    grid->addWidget(new QLabel(tr("Nome")), 0, 0);
    grid->addWidget(name_, 0, 1, 1, 2);
    grid->addWidget(new QLabel(tr("Salvar em")), 1, 0);
    grid->addWidget(folder_, 1, 1);
    grid->addWidget(browse, 1, 2);
    col->addLayout(grid);
    message_ = new QLabel;
    message_->setWordWrap(true);
    col->addWidget(message_);

    auto* title = new QLabel(tr("Começar com"));
    title->setObjectName(QStringLiteral("panelTitle"));
    col->addWidget(title);
    start_ = new QListWidget;
    start_->setObjectName(QStringLiteral("projectStart"));
    start_->setViewMode(QListView::IconMode);
    start_->setMovement(QListView::Static);
    start_->setResizeMode(QListView::Adjust);
    start_->setIconSize({192, 100});
    start_->setGridSize({212, 144});
    start_->setWordWrap(true);
    auto add = [&](const QString& text, const Schematic& s) {
        QIcon icon;
        const QPixmap pm = SchematicView::picture(s, start_->iconSize(), devicePixelRatioF());
        icon.addPixmap(pm, QIcon::Normal);
        icon.addPixmap(pm, QIcon::Selected); // no colour wash on the picture
        start_->addItem(new QListWidgetItem(icon, text));
    };
    add(tr("Em branco"), Schematic());
    for (const auto& ex : examples_) add(ex.title, ex.build());
    start_->setCurrentRow(0);
    col->addWidget(start_, 1);
    sheet_ = new QCheckBox(tr("Desenhar numa folha para imprimir, com moldura e legenda"));
    sheet_->setObjectName(QStringLiteral("projectSheet"));
    sheet_->setChecked(appSettings().value(QStringLiteral("folha/projeto_novo"), false).toBool());
    connect(this, &QDialog::accepted, this, [this] { appSettings().setValue(QStringLiteral("folha/projeto_novo"), sheet_->isChecked()); });
    col->addWidget(sheet_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
    buttons->button(QDialogButtonBox::Cancel)->setIcon({});
    create_ = buttons->addButton(tr("Criar projeto"), QDialogButtonBox::AcceptRole);
    create_->setObjectName(QStringLiteral("primaryButton"));
    create_->setDefault(true);
    col->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(start_, &QListWidget::itemDoubleClicked, this, [this] {
        if (create_->isEnabled()) accept();
    });
    connect(name_, &QLineEdit::textChanged, this, &NewProjectDialog::check);
    connect(folder_, &QLineEdit::textChanged, this, &NewProjectDialog::check);
    connect(browse, &QPushButton::clicked, this, [this] {
        // Start from the nearest folder that exists.
        QString from = folder();
        while (!from.isEmpty() && from != QLatin1String("/") && !QFileInfo::exists(from)) from = QFileInfo(from).path();
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Pasta dos projetos"), from);
        if (!dir.isEmpty()) folder_->setText(dir);
    });
    name_->setFocus();
    check();
}

QString NewProjectDialog::name() const { return name_->text().trimmed(); }

QString NewProjectDialog::folder() const { return folder_->text().trimmed(); }

Schematic NewProjectDialog::startingCircuit() const {
    const int row = start_->currentRow();
    Schematic s = row > 0 ? examples_[row - 1].build() : Schematic();
    if (sheet_->isChecked()) s.setSheet(SheetDialog::suggested(s, name()));
    return s;
}

bool NewProjectDialog::startsLive() const {
    const int row = start_->currentRow();
    return row > 0 && examples_[row - 1].live;
}

void NewProjectDialog::check() {
    const QString why = Project::problem(folder(), name());
    create_->setEnabled(why.isEmpty());
    message_->setObjectName(why.isEmpty() ? QStringLiteral("help") : QStringLiteral("error"));
    message_->setStyleSheet(QString()); // picks the colour of the new name
    message_->setText(why.isEmpty() ? tr("Vai criar %1").arg(Project::filePath(folder(), name())) : why);
}

} // namespace simc::ui

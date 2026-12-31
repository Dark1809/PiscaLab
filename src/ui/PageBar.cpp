// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "PageBar.h"

#include "EditorDocument.h"
#include "Icons.h"
#include "UiText.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QTabBar>
#include <QToolButton>

namespace simc::ui {

namespace {
int placeOf(const Schematic& s, int slot) {
    for (int i = 0; i < int(s.pages().size()); ++i)
        if (s.pages()[i].slot == slot) return i;
    return 0;
}

// A name shown only by its place would change when the sheets change places.
void nameAll(Schematic& s) {
    for (int i = 0; i < int(s.pages().size()); ++i)
        if (s.pages()[i].name.empty()) s.renamePage(s.pages()[i].slot, UiText::pageName(s, i).toStdString());
}
} // namespace

PageBar::PageBar(EditorDocument* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    setObjectName(QStringLiteral("pageBar"));
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(4, 0, 4, 0);
    row->setSpacing(4);
    tabs_ = new QTabBar;
    tabs_->setObjectName(QStringLiteral("pageTabs"));
    tabs_->setShape(QTabBar::RoundedSouth);
    tabs_->setExpanding(false);
    tabs_->setDrawBase(false);
    tabs_->setUsesScrollButtons(true);
    tabs_->setElideMode(Qt::ElideMiddle);
    tabs_->setFocusPolicy(Qt::NoFocus);
    tabs_->setContextMenuPolicy(Qt::CustomContextMenu);
    tabs_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    row->addWidget(tabs_);
    add_ = new QToolButton;
    add_->setObjectName(QStringLiteral("newPage"));
    add_->setText(QStringLiteral("+"));
    add_->setToolTip(tr("Nova folha neste projeto"));
    add_->setFocusPolicy(Qt::NoFocus);
    row->addWidget(add_);
    row->addStretch(1);
    link_ = new QToolButton;
    link_->setObjectName(QStringLiteral("linkPages"));
    link_->setText(tr("Ligar folhas"));
    link_->setIcon(lineIcon(QStringLiteral("link")));
    link_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    link_->setPopupMode(QToolButton::InstantPopup);
    link_->setFocusPolicy(Qt::NoFocus);
    link_->setToolTip(tr("Folhas ligadas são um circuito só: rodam juntas, e os rótulos com o mesmo nome se conectam."));
    auto* menu = new QMenu(link_);
    link_->setMenu(menu);
    row->addWidget(link_);

    connect(tabs_, &QTabBar::currentChanged, this, [this](int tab) {
        if (!filling_ && tab >= 0) doc_->setPage(slotAt(tab));
    });
    connect(tabs_, &QTabBar::tabBarDoubleClicked, this, [this](int tab) {
        if (tab >= 0 && add_->isEnabled()) emit propertiesRequested();
    });
    connect(tabs_, &QWidget::customContextMenuRequested, this, &PageBar::tabMenu);
    connect(add_, &QToolButton::clicked, this, &PageBar::addPage);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        const Schematic& s = doc_->schematic();
        const int here = doc_->page();
        menu->addAction(tr("%1 ligada com:").arg(UiText::pageName(s, placeOf(s, here))))->setEnabled(false);
        menu->addSeparator();
        for (int i = 0; i < int(s.pages().size()); ++i) {
            const int slot = s.pages()[i].slot;
            if (slot == here) continue;
            QAction* a = menu->addAction(UiText::pageName(s, i));
            a->setCheckable(true);
            a->setChecked(s.linked(here, slot));
            connect(a, &QAction::toggled, this, [this, slot](bool on) { link(slot, on); });
        }
        menu->addSeparator();
        connect(menu->addAction(tr("Ligar todas")), &QAction::triggered, this, &PageBar::linkAll);
    });
    setDocument(doc);
}

int PageBar::slotAt(int tab) const { return tabs_->tabData(tab).toInt(); }

void PageBar::setDocument(EditorDocument* doc) {
    disconnect(doc_, nullptr, this, nullptr);
    doc_ = doc;
    connect(doc_, &EditorDocument::changed, this, &PageBar::refresh);
    connect(doc_, &EditorDocument::pageChanged, this, &PageBar::refresh);
    refresh();
}

void PageBar::setSimulating(bool on) {
    add_->setEnabled(!on);
    link_->setEnabled(!on);
}

void PageBar::refresh() {
    filling_ = true;
    const Schematic& s = doc_->schematic();
    const int n = int(s.pages().size());
    while (tabs_->count() > n) tabs_->removeTab(tabs_->count() - 1);
    while (tabs_->count() < n) tabs_->addTab({});
    for (int i = 0; i < n; ++i) {
        const int slot = s.pages()[i].slot;
        const QString name = UiText::pageName(s, i);
        tabs_->setTabData(i, slot);
        tabs_->setTabText(i, QString(name).replace('&', QLatin1String("&&")));
        // The chain on the ones that run together with the sheet in front.
        const bool together = n > 1 && slot != doc_->page() && s.linked(slot, doc_->page());
        tabs_->setTabIcon(i, together ? lineIcon(QStringLiteral("link")) : QIcon());
        tabs_->setTabToolTip(i, together ? tr("%1 está ligada a esta folha.").arg(name) : tr("Dois cliques mudam o nome e as propriedades."));
        if (slot == doc_->page()) tabs_->setCurrentIndex(i);
    }
    link_->setVisible(n > 1);
    filling_ = false;
}

void PageBar::tabMenu(QPoint at) {
    const int tab = tabs_->tabAt(at);
    if (tab < 0 || !add_->isEnabled()) return;
    const int slot = slotAt(tab), n = tabs_->count();
    doc_->setPage(slot);
    QMenu menu(this);
    menu.addAction(tr("Renomear…"), this, [this, slot] { renamePage(slot); });
    menu.addAction(tr("Propriedades da folha…"), this, [this] { emit propertiesRequested(); });
    menu.addSeparator();
    auto move = [&](const QString& text, int to) {
        menu.addAction(text, this, [this, tab, to] { doc_->edit(tr("Mudar a ordem das folhas"), [&](Schematic& s) { nameAll(s); return s.movePage(tab, to); }); })
            ->setEnabled(to >= 0 && to < n);
    };
    move(tr("Mover para a esquerda"), tab - 1);
    move(tr("Mover para a direita"), tab + 1);
    menu.addSeparator();
    menu.addAction(tr("Apagar folha"), this, [this, slot] { removePage(slot); })->setEnabled(n > 1);
    menu.exec(tabs_->mapToGlobal(at));
}

void PageBar::addPage() {
    doc_->edit(tr("Nova folha"), [&](Schematic& s) {
        nameAll(s);
        QString name;
        for (int k = int(s.pages().size()) + 1;; ++k) {
            name = tr("Folha %1").arg(k);
            bool taken = false;
            for (const auto& p : s.pages()) taken |= p.name == name.toStdString();
            if (!taken) break;
        }
        DrawingSheet like = s.sheet(doc_->page());
        like.place = like.total = 0;
        s.addPage(name.toStdString(), like);
        return true;
    });
}

void PageBar::removePage(int slot, bool ask) {
    const Schematic& s = doc_->schematic();
    if (s.pages().size() < 2 || !s.page(slot)) return;
    const QString name = UiText::pageName(s, placeOf(s, slot));
    if (ask && !s.only({slot}).empty() &&
        QMessageBox::question(this, tr("Apagar folha"), tr("Apagar a folha %1 com tudo o que está nela? Ctrl+Z traz de volta.").arg(name)) != QMessageBox::Yes)
        return;
    doc_->edit(tr("Apagar a folha %1").arg(name), [&](Schematic& all) {
        nameAll(all);
        return all.removePage(slot);
    });
}

void PageBar::renamePage(int slot) {
    const Schematic& s = doc_->schematic();
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Nome da folha"), tr("Nome da folha (ex.: Alimentação):"), QLineEdit::Normal,
                                               UiText::pageName(s, placeOf(s, slot)), &ok).trimmed().left(60);
    if (!ok || name.isEmpty()) return;
    doc_->edit(tr("Renomear a folha para %1").arg(name), [&](Schematic& all) { return all.renamePage(slot, name.toStdString()); });
}

void PageBar::link(int slot, bool on) {
    const int here = doc_->page();
    const Schematic& s = doc_->schematic();
    if (!s.page(slot)) return;
    const QString a = UiText::pageName(s, placeOf(s, here)), b = UiText::pageName(s, placeOf(s, slot));
    doc_->edit((on ? tr("Ligar %1 com %2") : tr("Separar %1 de %2")).arg(a, b), [&](Schematic& all) { return all.setLinked(here, slot, on); });
}

void PageBar::linkAll() {
    doc_->edit(tr("Ligar todas as folhas"), [&](Schematic& s) {
        bool any = false;
        const auto pages = s.pages();
        for (const auto& p : pages) any |= s.setLinked(doc_->page(), p.slot, true);
        return any;
    });
}

} // namespace simc::ui

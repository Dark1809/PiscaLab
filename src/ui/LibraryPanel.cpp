// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "LibraryPanel.h"
#include "Language.h"

#include "EditorDocument.h"
#include "Icons.h"
#include "LibraryPicker.h"
#include "SchematicView.h"
#include "UiText.h"

#include "simc/core/Component.h"
#include "simc/library/Library.h"

#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QTreeWidget>
#include <QUndoView>
#include <QVBoxLayout>

#include <map>

namespace simc::ui {

namespace {
constexpr int kTypeRole = Qt::UserRole;      // int ItemType, or -1 for a group
constexpr int kIdRole = Qt::UserRole + 1;    // item id; for a group, the first part of the type
}

LibraryPanel::LibraryPanel(EditorDocument* doc, SchematicView* view, library::LibraryManager* libs, QWidget* parent)
    : QWidget(parent), doc_(doc), view_(view), libs_(libs) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    open_ = new QPushButton(lineIcon(QStringLiteral("library")), tr("Biblioteca (A)"));
    open_->setIconSize(QSize(22, 22));
    open_->setObjectName("libraryButton");
    open_->setToolTip(tr("Abre a janela para escolher um componente (tecla A)."));
    layout->addWidget(open_);

    auto* split = new QSplitter(Qt::Vertical);
    auto* top = new QWidget;
    auto* tv = new QVBoxLayout(top);
    tv->setContentsMargins(0, 0, 0, 0);
    tv->setSpacing(2);
    count_ = new QLabel;
    count_->setObjectName("sectionTitle");
    tv->addWidget(count_);
    circuit_ = new QTreeWidget;
    circuit_->setHeaderHidden(true);
    circuit_->setIndentation(12);
    circuit_->setRootIsDecorated(true);
    tv->addWidget(circuit_, 1);
    help_ = new QLabel;
    help_->setWordWrap(true);
    help_->setObjectName("help");
    tv->addWidget(help_);
    split->addWidget(top);

    auto* bottom = new QWidget;
    auto* bv = new QVBoxLayout(bottom);
    bv->setContentsMargins(0, 0, 0, 0);
    bv->setSpacing(2);
    auto* hist = new QLabel(tr("Histórico (desfazer)"));
    hist->setObjectName("sectionTitle");
    bv->addWidget(hist);
    history_ = new QUndoView(doc_->undoStack());
    history_->setEmptyLabel(tr("Circuito aberto"));
    bv->addWidget(history_, 1);
    split->addWidget(bottom);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    layout->addWidget(split, 1);

    picker_ = new LibraryPicker(libs_, view_, this);
    connect(picker_, &LibraryPicker::manageRequested, this, &LibraryPanel::manageRequested);
    connect(open_, &QPushButton::clicked, this, &LibraryPanel::focusSearch);
    connect(view_, &SchematicView::addComponentRequested, this, &LibraryPanel::focusSearch);
    connect(circuit_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item) {
        const int type = item->data(0, kTypeRole).toInt();
        if (type < 0) {
            placeLike(item->data(0, kIdRole).toInt());
            return;
        }
        view_->setTool(SchematicView::Tool::Select);
        view_->setSelection({ItemRef{static_cast<ItemType>(type), item->data(0, kIdRole).toInt()}});
    });
    connect(doc_, &EditorDocument::changed, this, &LibraryPanel::refreshCircuitList);
    setSimulating(false);
    refreshCircuitList();
}

void LibraryPanel::setDocument(EditorDocument* doc) {
    disconnect(doc_, nullptr, this, nullptr);
    doc_ = doc;
    connect(doc_, &EditorDocument::changed, this, &LibraryPanel::refreshCircuitList);
    history_->setStack(doc_->undoStack());
    refreshCircuitList();
}

void LibraryPanel::reloadLibrary() {
    picker_->reloadLibrary();
    refreshCircuitList();
}

void LibraryPanel::setSimulating(bool on) {
    simulating_ = on;
    picker_->setSimulating(on);
    help_->setText(on ? tr("Simulando: pare a simulação (Parar) para colocar componentes.")
                      : tr("Clique num tipo para colocar outro igual; clique num item para selecioná-lo."));
}

void LibraryPanel::focusSearch() { picker_->open(); }

void LibraryPanel::placeLike(int partId) {
    if (simulating_) return;
    const Part* p = doc_->schematic().part(partId);
    if (!p) return;
    // A copy with the same values, like picking it again from the library.
    auto proto = p->component->clone();
    QString name = UiText::kindName(p->component->kindId());
    if (!p->component->libraryId().empty() && libs_)
        if (const auto r = libs_->find(p->component->libraryId())) name = Language::libraryText(r->def->name);
    view_->startPlacingComponent(std::move(proto), name);
    view_->setFocus();
}

void LibraryPanel::refreshCircuitList() {
    // Keep which groups were open.
    std::map<QString, bool> expanded;
    for (int i = 0; i < circuit_->topLevelItemCount(); ++i)
        expanded[circuit_->topLevelItem(i)->text(0).section(QStringLiteral("  ("), 0, 0)] =
            circuit_->topLevelItem(i)->isExpanded();
    circuit_->clear();
    const Schematic& s = doc_->schematic();
    std::map<QString, QTreeWidgetItem*> groups;
    std::vector<QString> order;
    auto group = [&](const QString& name, int firstPart) {
        auto it = groups.find(name);
        if (it != groups.end()) return it->second;
        auto* g = new QTreeWidgetItem(circuit_, {name});
        g->setData(0, kTypeRole, firstPart ? -1 : -2);
        g->setData(0, kIdRole, firstPart);
        QFont f = g->font(0);
        f.setBold(true);
        g->setFont(0, f);
        g->setToolTip(0, firstPart ? tr("Clique para colocar outro igual") : QString());
        groups[name] = g;
        order.push_back(name);
        return g;
    };
    auto add = [&](QTreeWidgetItem* g, const QString& text, ItemRef ref) {
        auto* item = new QTreeWidgetItem(g, {text});
        item->setData(0, kTypeRole, static_cast<int>(ref.type));
        item->setData(0, kIdRole, ref.id);
        if (s.pages().size() > 1)
            for (int i = 0; i < int(s.pages().size()); ++i)
                if (s.pages()[i].slot == s.slotOf(ref)) item->setToolTip(0, tr("Está na folha %1").arg(UiText::pageName(s, i)));
    };
    for (const auto& p : s.parts()) {
        const Component& c = *p.component;
        QString kind = UiText::kindName(c.kindId());
        if (!c.libraryId().empty() && libs_)
            if (const auto r = libs_->find(c.libraryId())) kind = Language::libraryText(r->def->name);
        const QString value = UiText::valueText(c);
        add(group(kind, p.id), QStringLiteral("%1%2").arg(QString::fromStdString(c.reference()),
                                                           value.isEmpty() ? QString() : QStringLiteral(" · ") + value),
            {ItemType::Part, p.id});
    }
    int ch = 1;
    for (const auto& pr : s.probes()) {
        QTreeWidgetItem* g = group(tr("Pontas de prova"), 0);
        if (pr.kind == ProbeKind::DmmPlus) add(g, tr("DMM+ · ponta vermelha do multímetro"), {ItemType::Probe, pr.id});
        else if (pr.kind == ProbeKind::DmmMinus) add(g, tr("DMM− · ponta preta do multímetro"), {ItemType::Probe, pr.id});
        else
            add(g, pr.kind == ProbeKind::Voltage ? tr("CH%1 · ponta de tensão").arg(ch++)
                                                 : tr("CH%1 · ponta de corrente · %2").arg(ch++).arg(QString::fromStdString(pr.partReference)),
                {ItemType::Probe, pr.id});
    }
    for (auto& [name, g] : groups) {
        g->setText(0, QStringLiteral("%1  (%2)").arg(name).arg(g->childCount()));
        const auto e = expanded.find(name);
        g->setExpanded(e == expanded.end() ? true : e->second);
    }
    count_->setText(tr("No circuito (%1)").arg(s.parts().size() + s.probes().size()));
}

} // namespace simc::ui

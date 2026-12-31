// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.


#include "LibraryPicker.h"
#include "Language.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "LibraryDialog.h"
#include "SchematicView.h"
#include "SymbolPainter.h"
#include "UiText.h"

#include "simc/core/Component.h"
#include "simc/core/ComponentFactory.h"
#include "simc/core/Schematic.h"
#include "simc/library/Library.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace simc::ui {

namespace {

constexpr int kKeyRole = Qt::UserRole;
constexpr int kCategoryRole = Qt::UserRole + 1;
constexpr int kDescriptionRole = Qt::UserRole + 2;

// Without accents and in lower case, so "memoria" finds "Memória".
QString plain(const QString& text) {
    QString out;
    for (const QChar c : text.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing) out += c.toLower();
    return out;
}

// Every word of the search is somewhere in the text, in any order.
bool matches(const QString& text, const QString& search) {
    const QString in = plain(text);
    for (const QString& word : plain(search).split(QLatin1Char(' '), Qt::SkipEmptyParts))
        if (!in.contains(word)) return false;
    return true;
}

// Draws the symbol of the selected component, centred.
class SymbolPreview : public QWidget {
public:
    std::unique_ptr<Component> part;
    SymbolPreview() { setMinimumSize(200, 160); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), themed(0x0b0f17));
        p.setPen(themed(0x262d3a));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        if (!part) {
            p.setPen(themed(0x9aa4b5));
            p.drawText(rect(), Qt::AlignCenter, QCoreApplication::translate("LibraryPicker", "Escolha um componente"));
            return;
        }
        const SymbolShape s = symbolShape(*part);
        QRectF all(s.bodyMin.x, s.bodyMin.y, s.bodyMax.x - s.bodyMin.x, s.bodyMax.y - s.bodyMin.y);
        for (const auto& pin : s.pins) {
            all.setLeft(std::min(all.left(), double(pin.x))), all.setRight(std::max(all.right(), double(pin.x)));
            all.setTop(std::min(all.top(), double(pin.y))), all.setBottom(std::max(all.bottom(), double(pin.y)));
        }
        const double w = all.width() + 2, h = all.height() + 2;
        const double u = std::min(22.0, std::min(width() / w, height() / h));
        p.translate(QRectF(rect()).center() - all.center() * u);
        p.setPen(QPen(themed(0x7fa8f5), std::max(1.5, u / 9)));
        SymbolPainter::draw(p, part->kindId(), u, part.get(), false);
        // Pin ends.
        p.setBrush(themed(0xf5a524));
        p.setPen(Qt::NoPen);
        for (const auto& pin : s.pins) p.drawEllipse(QPointF(pin.x * u, pin.y * u), 3, 3);
    }
};

} // namespace

LibraryPicker::LibraryPicker(library::LibraryManager* libs, SchematicView* view, QWidget* parent)
    : QDialog(parent), libs_(libs), view_(view) {
    setWindowTitle(tr("Escolher componente"));
    resizeToScreen(this, {980, 600});

    auto* top = new QVBoxLayout(this);
    search_ = new QLineEdit;
    search_->setPlaceholderText(tr("Buscar: resistor, pulso, LED, motor…"));
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);
    top->addWidget(search_);

    // Three columns that the user can widen: categories, the list and the
    // preview. The list always keeps room to read the names.
    auto* row = new QSplitter(Qt::Horizontal);
    row->setChildrenCollapsible(false);
    categories_ = new QListWidget;
    categories_->setMinimumWidth(150);
    categories_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_ = new QTreeWidget;
    list_->setColumnCount(2);
    list_->setHeaderLabels({tr("Componente"), tr("Biblioteca")});
    list_->setRootIsDecorated(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list_->setMinimumWidth(300);
    auto* sideHost = new QWidget;
    sideHost->setMinimumWidth(260);
    auto* side = new QVBoxLayout(sideHost);
    side->setContentsMargins(0, 0, 0, 0);
    auto* symbolView = new SymbolPreview;
    symbolView->setMinimumHeight(220);
    symbol_ = symbolView;
    title_ = new QLabel;
    title_->setStyleSheet(QStringLiteral("font-weight: bold;"));
    title_->setWordWrap(true);
    details_ = new QLabel;
    details_->setWordWrap(true);
    details_->setObjectName("help");
    details_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    side->addWidget(symbolView);
    side->addWidget(title_);
    side->addWidget(details_, 1);
    row->addWidget(categories_);
    row->addWidget(list_);
    row->addWidget(sideHost);
    row->setStretchFactor(0, 0);
    row->setStretchFactor(1, 1);
    row->setStretchFactor(2, 1);
    row->setSizes({180, 420, 340});
    top->addWidget(row, 1);

    auto* buttons = new QHBoxLayout;
    auto* manage = new QPushButton(tr("Bibliotecas…"));
    manage->setToolTip(tr("Suas bibliotecas: ordem, ativar, criar, importar e exportar .zip."));
    auto* help = new QLabel(tr("Duplo clique ou Enter coloca. Cada clique na tela põe uma cópia; Esc termina."));
    help->setObjectName("help");
    placeButton_ = new QPushButton(tr("Colocar"));
    placeButton_->setDefault(true);
    auto* close = new QPushButton(tr("Fechar"));
    buttons->addWidget(manage);
    buttons->addWidget(help, 1);
    buttons->addWidget(placeButton_);
    buttons->addWidget(close);
    top->addLayout(buttons);

    connect(manage, &QPushButton::clicked, this, &LibraryPicker::manageRequested);
    connect(close, &QPushButton::clicked, this, &QDialog::hide);
    connect(placeButton_, &QPushButton::clicked, this, [this] { place(list_->currentItem()); });
    connect(search_, &QLineEdit::textChanged, this, &LibraryPicker::filter);
    connect(categories_, &QListWidget::currentRowChanged, this, &LibraryPicker::filter);
    connect(list_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) { preview(item); });
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) { place(item); });
    connect(search_, &QLineEdit::returnPressed, this, [this] {
        // Enter: the first match, preferring a name match over a match in
        // the description only.
        const QString t = search_->text().trimmed();
        QTreeWidgetItem* best = nullptr;
        for (int i = 0; i < list_->topLevelItemCount() && !best; ++i) {
            auto* item = list_->topLevelItem(i);
            if (!item->isHidden() && matches(item->text(0), t)) best = item;
        }
        if (!best && list_->currentItem() && !list_->currentItem()->isHidden()) best = list_->currentItem();
        for (int i = 0; i < list_->topLevelItemCount() && !best; ++i)
            if (!list_->topLevelItem(i)->isHidden()) best = list_->topLevelItem(i);
        place(best);
    });
    reloadLibrary();
}

void LibraryPicker::open() {
    show();
    raise();
    activateWindow();
    search_->setFocus();
    search_->selectAll();
}

std::unique_ptr<Component> LibraryPicker::prototype(const QString& key) const {
    if (key.startsWith(QLatin1String("kind:"))) return ComponentFactory::create(key.mid(5).toStdString(), "X");
    if (key.startsWith(QLatin1String("lib:")) && libs_)
        if (const auto r = libs_->find(key.mid(4).toStdString())) return library::instantiate(*r->def, std::string(), "X");
    return nullptr;
}

void LibraryPicker::reloadLibrary() {
    const QString keepCategory = categories_->currentItem() ? categories_->currentItem()->text() : QString();
    list_->clear();
    categories_->clear();
    QStringList cats;
    auto add = [&](const QString& name, const QString& lib, const QString& cat, const QString& key, const QString& desc,
                   bool user) {
        auto* item = new QTreeWidgetItem(list_, {name, lib});
        item->setData(0, kKeyRole, key);
        item->setData(0, kCategoryRole, cat);
        item->setData(0, kDescriptionRole, desc);
        item->setToolTip(0, desc);
        if (user) item->setForeground(0, themed(0x8fb8ff));
        if (!cats.contains(cat)) cats << cat;
    };

    auto comps = libs_ ? libs_->components() : std::vector<library::LibraryManager::Resolved>{};
    auto kindIndex = [](const std::string& base) {
        const auto& kinds = ComponentFactory::kinds();
        for (size_t i = 0; i < kinds.size(); ++i)
            if (kinds[i].id == base) return int(i);
        return int(kinds.size());
    };
    // Categories in the order of telas/Imagem 7, user libraries first inside each.
    std::vector<std::string> order = LibraryText::categoryOrder();
    for (const auto& r : comps)
        if (std::find(order.begin(), order.end(), r.def->category) == order.end()) order.push_back(r.def->category);
    std::stable_sort(comps.begin(), comps.end(), [&](const auto& a, const auto& b) {
        const auto ca = std::find(order.begin(), order.end(), a.def->category) - order.begin();
        const auto cb = std::find(order.begin(), order.end(), b.def->category) - order.begin();
        if (ca != cb) return ca < cb;
        const bool ua = !libs_->libraries()[a.library].basic, ub = !libs_->libraries()[b.library].basic;
        if (ua != ub) return ua;
        const int ka = kindIndex(a.def->base), kb = kindIndex(b.def->base);
        if (ka != kb) return ka < kb;
        return a.def->name < b.def->name;
    });
    bool instruments = false;
    auto addInstruments = [&] {
        for (const auto& k : ComponentFactory::kinds())
            if (k.group == "instruments")
                add(UiText::kindName(k.id), tr("embutido"), tr("Instrumentos"), QStringLiteral("kind:") + QString::fromStdString(k.id),
                    tr("Instrumento ligado no circuito, como na bancada (Imagem 2)."), false);
        instruments = true;
    };
    std::string lastCat;
    for (const auto& r : comps) {
        if (!lastCat.empty() && lastCat != r.def->category && lastCat == "Fontes e terra") addInstruments();
        lastCat = r.def->category;
        const auto& lib = libs_->libraries()[r.library];
        QString desc = Language::libraryText(r.def->description);
        if (!r.def->license.empty()) desc += QStringLiteral("\n") + tr("Licença: %1").arg(QString::fromStdString(r.def->license));
        QString shown = Language::libraryText(r.def->name);
        if (r.def->origin.type == "fabricante") {
            // telas/Imagem 5: imported models carry the "do fabricante" tag.
            shown += tr("  · do fabricante");
            desc += QStringLiteral("\n") + tr("Modelo do fabricante: fica só no seu computador.");
        }
        add(shown, Language::libraryText(lib.name), Language::libraryText(r.def->category),
            QStringLiteral("lib:") + QString::fromStdString(r.def->id), desc, !lib.basic);
    }
    if (!instruments) addInstruments();
    if (comps.empty()) {
        // No library found: the built-in parts still work.
        for (const auto& k : ComponentFactory::kinds())
            if (k.group != "instruments")
                add(UiText::kindName(k.id), tr("embutido"), tr("Embutidos"), QStringLiteral("kind:") + QString::fromStdString(k.id),
                    tr("Biblioteca básica não encontrada; componente embutido."), false);
    }
    categories_->addItem(tr("Todas"));
    for (const auto& c : cats) categories_->addItem(c);
    const auto found = categories_->findItems(keepCategory, Qt::MatchExactly);
    categories_->setCurrentRow(found.isEmpty() ? 0 : categories_->row(found.front()));
    filter();
}

void LibraryPicker::setSimulating(bool on) {
    simulating_ = on;
    placeButton_->setEnabled(!on);
    placeButton_->setToolTip(on ? tr("Pare a simulação (Parar) para colocar componentes.") : QString());
}

void LibraryPicker::filter() {
    const QString t = search_->text().trimmed();
    const int row = categories_->currentRow();
    const QString cat = row > 0 ? categories_->item(row)->text() : QString();
    QTreeWidgetItem* first = nullptr;
    for (int i = 0; i < list_->topLevelItemCount(); ++i) {
        auto* item = list_->topLevelItem(i);
        const bool inCat = cat.isEmpty() || item->data(0, kCategoryRole).toString() == cat;
        const bool match = matches(item->text(0) + QLatin1Char('\n') + item->data(0, kDescriptionRole).toString() +
                                       QLatin1Char('\n') + item->data(0, kCategoryRole).toString(), t);
        item->setHidden(!(inCat && match));
        if (!item->isHidden() && !first) first = item;
    }
    if (!list_->currentItem() || list_->currentItem()->isHidden()) list_->setCurrentItem(first);
    if (!first) preview(nullptr);
}

void LibraryPicker::preview(QTreeWidgetItem* item) {
    auto* p = static_cast<SymbolPreview*>(symbol_);
    p->part = item ? prototype(item->data(0, kKeyRole).toString()) : nullptr;
    p->update();
    title_->setText(item ? item->text(0) : QString());
    details_->setText(item ? item->data(0, kDescriptionRole).toString() + QStringLiteral("\n\n") +
                                 tr("Categoria: %1").arg(item->data(0, kCategoryRole).toString())
                           : QString());
}

void LibraryPicker::place(QTreeWidgetItem* item) {
    if (!item || simulating_) return;
    const QString key = item->data(0, kKeyRole).toString();
    auto proto = prototype(key);
    if (!proto) return;
    hide();
    if (key.startsWith(QLatin1String("kind:"))) view_->startPlacing(key.mid(5));
    else view_->startPlacingComponent(std::move(proto), item->text(0));
    view_->setFocus();
    emit picked(key);
}

} // namespace simc::ui

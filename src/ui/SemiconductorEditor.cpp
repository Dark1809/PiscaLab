// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "SemiconductorEditor.h"
#include "Language.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "CurveView.h"
#include "DatasheetDialog.h"
#include "GeneratorDialog.h"
#include "ImportDialog.h"
#include "UiText.h"

#include "simc/core/ComponentFactory.h"
#include "simc/core/DeviceCurves.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Units.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace simc::ui {

namespace {
enum class Family { None, Diode, Bjt, Mos, Jfet };

Family familyOf(const std::string& base) {
    const auto c = ComponentFactory::create(base, "X");
    if (!c || !dynamic_cast<const Semiconductor*>(c.get())) return Family::None;
    const std::string t = c->typeId();
    if (t == "diode") return Family::Diode;
    if (t == "npn" || t == "pnp") return Family::Bjt;
    if (t == "nmos" || t == "pmos") return Family::Mos;
    if (t == "njf" || t == "pjf") return Family::Jfet;
    return Family::None;
}

const char* kLevelNames[] = {"basico", "intermediario", "avancado"};
const char* kLimitKeys[] = {"vmax", "imax", "pmax", "tjmax"};
const char* kLimitUnits[] = {"V", "A", "W", "\xC2\xB0" "C"};

QString limitLabel(Family f, int i) {
    switch (i) {
    case 0: return f == Family::Diode ? QObject::tr("Vr máx.") : f == Family::Bjt ? QObject::tr("Vce máx.") : QObject::tr("Vds máx.");
    case 1: return f == Family::Diode ? QObject::tr("If médio") : f == Family::Bjt ? QObject::tr("Ic máx.") : QObject::tr("Id máx.");
    case 2: return QObject::tr("Potência");
    default: return QObject::tr("Junção máx.");
    }
}

QString limitText(int i, double v) {
    if (i == 3) return QStringLiteral("%1 °C").arg(QString::number(v, 'g', 4).replace(QLatin1Char('.'), Language::decimalPoint()));
    return UiText::format(v, kLimitUnits[i], 3);
}

QString variantLabel(const library::Variant& v) {
    QString s = QString::fromStdString(v.partNumber.empty() ? v.id : v.partNumber);
    if (!v.manufacturer.empty()) s += QStringLiteral(" · ") + QString::fromStdString(v.manufacturer);
    if (!v.package.empty()) s += QStringLiteral(" · ") + QString::fromStdString(v.package);
    if (v.isDefault) s += QObject::tr(" (padrão)");
    return s;
}

QString num(double v, const std::string& unit, int digits = 4) { return UiText::format(v, unit, digits); }

std::optional<double> parseCell(const QString& text) {
    const QString t = text.trimmed();
    if (t.isEmpty() || t.startsWith(QObject::tr("não informado"))) return std::nullopt;
    return parseValue(t.toStdString());
}
} // namespace

SemiconductorEditor::SemiconductorEditor(library::LibraryManager* libs, const Component* part, QWidget* parent)
    : QDialog(parent), libs_(libs) {
    setWindowTitle(tr("Editar modelo de semicondutor"));

    // --- entries: the part of the circuit first, then every library semiconductor
    if (part && familyOf(part->kindId()) != Family::None) {
        Entry e;
        const library::ComponentDef* src = nullptr;
        if (libs_ && !part->libraryId().empty())
            if (const auto r = libs_->find(part->libraryId())) src = r->def;
        if (src) e.original = *src;
        else {
            e.original.name = UiText::kindName(part->kindId()).toStdString();
            e.original.base = part->kindId();
            e.original.category = "Meus componentes";
            for (int i = 0; i < 3; ++i)
                if (part->supports(PrecisionLevel(i))) e.original.levels.push_back(kLevelNames[i]);
            library::Variant v;
            v.id = "padrao";
            v.isDefault = true;
            e.original.variants = {v};
        }
        e.original.base = part->kindId();
        e.work = e.original;
        // The values on the part win: they may have been edited in the panel.
        library::Variant* v = nullptr;
        for (auto& cand : e.work.variants)
            if (cand.id == part->variantId()) v = &cand;
        if (!v) v = &e.work.variants.front();
        v->parameters.clear();
        for (const auto& info : part->parameters())
            if (part->parameterLevel(info.key) && part->choices(info.key).empty())
                if (const auto val = part->parameter(info.key);
                    val && std::find(v->notInformed.begin(), v->notInformed.end(), info.key) == v->notInformed.end())
                    v->parameters.emplace_back(info.key, *val);
        for (const auto& [k, val] : part->limits()) v->limits[k] = val;
        e.fromPart = true;
        entries_.push_back(std::move(e));
        hasPart_ = true;
        currentVariant_ = int(v - &entries_.back().work.variants.front());
    }
    if (libs_)
        for (const auto& r : libs_->components())
            if (familyOf(r.def->base) != Family::None) entries_.push_back({*r.def, *r.def, false});

    // --- left: search, chips, list
    auto* left = new QWidget;
    left->setFixedWidth(230);
    auto* lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 8, 0);
    auto* leftTitle = new QLabel(tr("Semicondutores"));
    leftTitle->setObjectName("panelTitle");
    lv->addWidget(leftTitle);
    search_ = new QLineEdit;
    search_->setPlaceholderText(tr("Buscar pelo nome ou código"));
    search_->setClearButtonEnabled(true);
    lv->addWidget(search_);
    auto* chipBox = new QWidget;
    auto* chipGrid = new QGridLayout(chipBox);
    chipGrid->setContentsMargins(0, 0, 0, 0);
    chipGrid->setSpacing(4);
    chips_ = new QButtonGroup(this);
    const QString chipNames[] = {tr("Todos"), tr("Diodo"), tr("BJT"), tr("MOSFET"), tr("JFET")};
    for (int i = 0; i < 5; ++i) {
        auto* b = new QPushButton(chipNames[i]);
        b->setCheckable(true);
        b->setChecked(i == 0);
        chips_->addButton(b, i);
        chipGrid->addWidget(b, i < 3 ? 0 : 1, i < 3 ? i : i - 3);
    }
    lv->addWidget(chipBox);
    list_ = new QListWidget;
    list_->setWordWrap(true);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    lv->addWidget(list_, 1);
    auto* importBtn = new QPushButton(tr("Importar .lib / .model do fabricante"));
    importBtn->setToolTip(tr("Usa o arquivo SPICE que o fabricante oferece. Ele fica só no seu computador."));
    lv->addWidget(importBtn);

    // --- header
    title_ = new QLabel;
    QFont tf = title_->font();
    tf.setPixelSize(22);
    tf.setBold(true);
    title_->setFont(tf);
    subtitle_ = new QLabel;
    subtitle_->setObjectName("help");
    subtitle_->setWordWrap(true);
    auto* gen = new QPushButton(tr("Gerar a partir do datasheet"));
    gen->setToolTip(tr("Você digita alguns pontos da curva Vf × If do datasheet e o app calcula Is, N e Rs (diodos)."));
    genButton_ = gen;
    auto* pdfBtn = new QPushButton(tr("Ler datasheet em PDF…"));
    pdfBtn->setToolTip(tr("Abre o PDF que você baixou: o app sugere os valores das tabelas e você clica nos pontos do gráfico."));
    auto* restoreBtn = new QPushButton(tr("Restaurar valores do datasheet"));
    restoreBtn->setToolTip(tr("Desfaz o que você mudou nesta variante e volta aos números da biblioteca."));
    auto* saveBtn = new QPushButton(tr("Salvar como meu componente"));
    saveBtn->setToolTip(tr("Guarda este modelo, com todas as variantes, na Minha biblioteca. A biblioteca original não muda."));
    auto* header = new QHBoxLayout;
    auto* titles = new QVBoxLayout;
    titles->addWidget(title_);
    titles->addWidget(subtitle_);
    header->addLayout(titles, 1);
    header->addWidget(pdfBtn, 0, Qt::AlignBottom);
    header->addWidget(gen, 0, Qt::AlignBottom);
    header->addWidget(restoreBtn, 0, Qt::AlignBottom);
    header->addWidget(saveBtn, 0, Qt::AlignBottom);

    // --- variant row
    variant_ = new QComboBox;
    variant_->setMinimumWidth(260);
    variant_->setToolTip(tr("Cada variante é um datasheet: fabricante, código completo, encapsulamento e revisão. "
                            "Cada uma tem os próprios números."));
    auto* newVar = new QPushButton(tr("Nova variante"));
    newVar->setToolTip(tr("Copia a variante atual para você digitar os números de outro datasheet."));
    auto* cmp = new QPushButton(tr("Comparar variantes"));
    cmp->setToolTip(tr("Mostra duas variantes lado a lado e destaca o que muda."));
    auto* varRow = new QHBoxLayout;
    varRow->addWidget(new QLabel(tr("Variante")));
    varRow->addWidget(variant_);
    varRow->addWidget(newVar);
    varRow->addWidget(cmp);
    varRow->addSpacing(16);
    varRow->addWidget(new QLabel(tr("Níveis:")));
    const QString levelText[] = {tr("Básico"), tr("Intermediário"), tr("Avançado")};
    for (int i = 0; i < 3; ++i) {
        levels_[i] = new QCheckBox(levelText[i]);
        varRow->addWidget(levels_[i]);
    }
    levels_[0]->setToolTip(tr("Ideal ou valores padrão do SPICE: simula rápido."));
    levels_[1]->setToolTip(tr("Os parâmetros principais do datasheet (Rs, capacitâncias, Early…)."));
    levels_[2]->setToolTip(tr("Temperatura, sorteio de tolerâncias (Monte Carlo) e parâmetros térmicos."));
    varRow->addStretch(1);

    // --- tabs
    auto* tabs = new QTabWidget;
    params_ = new QTableWidget(0, 7);
    params_->setHorizontalHeaderLabels({tr("Parâmetro"), tr("Nome"), tr("Valor"), tr("Mín."), tr("Máx."),
                                        tr("Condição"), tr("O que muda no circuito")});
    params_->verticalHeader()->hide();
    params_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    params_->horizontalHeader()->setStretchLastSection(true);
    params_->setColumnWidth(0, 150);
    params_->setColumnWidth(1, 44);
    params_->setColumnWidth(2, 76);
    params_->setColumnWidth(3, 58);
    params_->setColumnWidth(4, 58);
    params_->setColumnWidth(5, 84);
    params_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    params_->setWordWrap(true);
    params_->setToolTip(tr("Apague o valor para marcar \"não informado\": o modelo usa o padrão do SPICE e o app avisa."));
    tabs->addTab(params_, tr("Parâmetros SPICE"));

    auto* sheet = new QWidget;
    auto* sf = new QFormLayout(sheet);
    const QString sheetNames[] = {tr("Fabricante"), tr("Código completo (part number)"), tr("Encapsulamento"),
                                  tr("Revisão do datasheet"), tr("Datasheet (link ou arquivo)"), tr("Footprint")};
    for (int i = 0; i < 6; ++i) {
        sheet_[i] = new QLineEdit;
        sf->addRow(sheetNames[i], sheet_[i]);
    }
    auto* sheetHelp = new QLabel(tr("O mesmo componente muda conforme o fabricante, o sufixo, o encapsulamento e a revisão. "
                                    "Por isso cada variante guarda de onde vieram os números."));
    sheetHelp->setObjectName("help");
    sheetHelp->setWordWrap(true);
    sf->addRow(sheetHelp);
    tabs->addTab(sheet, tr("Datasheet"));

    auto* thermal = new QWidget;
    auto* thf = new QFormLayout(thermal);
    const QString limitNames[] = {tr("Tensão máxima (reversa ou entre os terminais)"), tr("Corrente média máxima"),
                                  tr("Potência máxima"), tr("Temperatura máxima da junção")};
    for (int i = 0; i < 4; ++i) {
        limitEdits_[i] = new QLineEdit;
        limitEdits_[i]->setPlaceholderText(tr("não informado"));
        limitEdits_[i]->setMaximumWidth(140);
        thf->addRow(limitNames[i], limitEdits_[i]);
    }
    auto* thermalHelp = new QLabel(tr("São os \"limites absolutos\" do datasheet. Se a simulação passar de um deles, "
                                      "o componente fica vermelho no esquema, como se tivesse queimado. "
                                      "A temperatura em que o componente trabalha (temp) fica nos parâmetros, no nível Avançado."));
    thermalHelp->setObjectName("help");
    thermalHelp->setWordWrap(true);
    thf->addRow(thermalHelp);
    tabs->addTab(thermal, tr("Térmico"));

    pins_ = new QTableWidget(0, 3);
    pins_->setHorizontalHeaderLabels({tr("Pino do símbolo"), tr("Nome"), tr("Pino do modelo")});
    pins_->verticalHeader()->hide();
    pins_->horizontalHeader()->setStretchLastSection(true);
    auto* pinsBox = new QWidget;
    auto* pv = new QVBoxLayout(pinsBox);
    pv->addWidget(pins_, 1);
    auto* pinsHelp = new QLabel(tr("A pinagem pertence à variante: encapsulamentos diferentes podem trocar os pinos. "
                                   "\"Pino do modelo\" é a ordem dos nós no SPICE (1, 2, 3…)."));
    pinsHelp->setObjectName("help");
    pinsHelp->setWordWrap(true);
    pv->addWidget(pinsHelp);
    tabs->addTab(pinsBox, tr("Símbolo e pinos"));

    // --- right column: curve, .model, limits
    auto* curveBox = new QGroupBox;
    auto* cv = new QVBoxLayout(curveBox);
    auto* curveHead = new QHBoxLayout;
    curveTitle_ = new QLabel;
    curveTitle_->setStyleSheet(QStringLiteral("font-weight: bold;"));
    temperature_ = new QSpinBox;
    temperature_->setRange(-55, 200);
    temperature_->setValue(27);
    temperature_->setSuffix(QStringLiteral(" °C"));
    temperature_->setToolTip(tr("Só muda o desenho da curva. Para simular quente, use o parâmetro temp (nível Avançado)."));
    curveHead->addWidget(curveTitle_, 1);
    curveHead->addWidget(new QLabel(tr("Temperatura")));
    curveHead->addWidget(temperature_);
    cv->addLayout(curveHead);
    curve_ = new CurveView;
    cv->addWidget(curve_, 1);
    model_ = new QPlainTextEdit;
    model_->setReadOnly(true);
    model_->setMaximumHeight(64);
    model_->setStyleSheet(QStringLiteral("font-family: monospace; font-size: 11px;"));
    model_->setToolTip(tr("O texto SPICE que o app gera sozinho. Você não precisa escrever nada disso."));
    cv->addWidget(model_);

    auto* limitsBox = new QGroupBox(tr("Limites do datasheet"));
    auto* lb = new QVBoxLayout(limitsBox);
    auto* tiles = new QHBoxLayout;
    for (auto& t : limitTiles_) {
        t = new QLabel;
        t->setObjectName("infoBox");
        t->setTextFormat(Qt::RichText);
        t->setMinimumWidth(80);
        tiles->addWidget(t, 1);
    }
    lb->addLayout(tiles);
    auto* limitsHelp = new QLabel(tr("Passou de um limite durante a simulação, o componente fica vermelho no esquema "
                                     "e aparece um aviso, como se tivesse queimado."));
    limitsHelp->setObjectName("help");
    limitsHelp->setWordWrap(true);
    lb->addWidget(limitsHelp);

    auto* rightCol = new QWidget;
    auto* rv = new QVBoxLayout(rightCol);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->addWidget(curveBox, 1);
    rv->addWidget(limitsBox);

    auto* split = new QSplitter(Qt::Horizontal);
    split->addWidget(tabs);
    split->addWidget(rightCol);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    split->setChildrenCollapsible(false);
    split->setSizes({720, 400});

    warning_ = new QLabel;
    warning_->setObjectName("error");
    warning_->setWordWrap(true);

    auto* buttons = new QDialogButtonBox;
    if (hasPart_) {
        useButton_ = buttons->addButton(tr("Usar no circuito"), QDialogButtonBox::AcceptRole);
        useButton_->setToolTip(tr("Troca o modelo do componente do circuito por este (Ctrl+Z desfaz)."));
        buttons->addButton(tr("Cancelar"), QDialogButtonBox::RejectRole);
    } else {
        buttons->addButton(tr("Fechar"), QDialogButtonBox::RejectRole);
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* right = new QVBoxLayout;
    right->addLayout(header);
    right->addLayout(varRow);
    right->addWidget(split, 1);
    auto* bottom = new QHBoxLayout;
    bottom->addWidget(warning_, 1);
    bottom->addWidget(buttons);
    right->addLayout(bottom);

    auto* root = new QHBoxLayout(this);
    root->addWidget(left);
    root->addLayout(right, 1);

    // --- behaviour
    connect(search_, &QLineEdit::textChanged, this, &SemiconductorEditor::filterList);
    connect(chips_, &QButtonGroup::idClicked, this, &SemiconductorEditor::filterList);
    connect(list_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (filling_ || row < 0) return;
        showEntry(list_->item(row)->data(Qt::UserRole).toInt());
    });
    connect(variant_, &QComboBox::activated, this, &SemiconductorEditor::selectVariant);
    connect(newVar, &QPushButton::clicked, this, &SemiconductorEditor::newVariant);
    connect(cmp, &QPushButton::clicked, this, &SemiconductorEditor::compareDialog);
    connect(restoreBtn, &QPushButton::clicked, this, &SemiconductorEditor::restore);
    connect(gen, &QPushButton::clicked, this, &SemiconductorEditor::generate);
    connect(pdfBtn, &QPushButton::clicked, this, &SemiconductorEditor::readPdf);
    connect(importBtn, &QPushButton::clicked, this, &SemiconductorEditor::importModel);
    connect(saveBtn, &QPushButton::clicked, this, &SemiconductorEditor::saveAsMine);
    connect(temperature_, &QSpinBox::valueChanged, this, &SemiconductorEditor::refreshPreview);
    for (int i = 0; i < 3; ++i)
        connect(levels_[i], &QCheckBox::toggled, this, [this] {
            if (filling_ || currentEntry_ < 0) return;
            auto& lv = entries_[std::size_t(currentEntry_)].work.levels;
            lv.clear();
            for (int k = 0; k < 3; ++k)
                if (levels_[k]->isChecked()) lv.push_back(kLevelNames[k]);
            refresh();
        });
    connect(params_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (filling_ || currentEntry_ < 0) return;
        const std::string key = params_->item(item->row(), 0)->data(Qt::UserRole).toString().toStdString();
        auto& v = variant();
        if (item->column() == 2) {
            const auto val = parseCell(item->text());
            if (!val && !item->text().trimmed().isEmpty() && !item->text().startsWith(tr("não informado"))) {
                rejectText(item->text());
                return;
            }
            setValue(key, val);
            return;
        }
        if (item->column() == 3 || item->column() == 4) {
            const auto val = parseCell(item->text());
            if (!val && !item->text().trimmed().isEmpty()) {
                rejectText(item->text());
                return;
            }
            (item->column() == 3 ? v.details[key].min : v.details[key].max) = val;
        } else if (item->column() == 5) {
            v.details[key].condition = item->text().trimmed().toStdString();
        }
    });
    for (int i = 0; i < 6; ++i)
        connect(sheet_[i], &QLineEdit::editingFinished, this, [this, i] {
            if (filling_ || currentEntry_ < 0) return;
            auto& v = variant();
            std::string* fields[] = {&v.manufacturer, &v.partNumber, &v.package, &v.datasheetRevision, &v.datasheet, &v.footprint};
            *fields[i] = sheet_[i]->text().trimmed().toStdString();
            variant_->setItemText(currentVariant_, variantLabel(v));
        });
    for (int i = 0; i < 4; ++i)
        connect(limitEdits_[i], &QLineEdit::editingFinished, this, [this, i] {
            if (filling_ || currentEntry_ < 0) return;
            auto& v = variant();
            // The field shows 3 digits: untouched, it changes nothing.
            const QString text = limitEdits_[i]->text().trimmed();
            const auto old = v.limits.find(kLimitKeys[i]);
            if (old != v.limits.end() && text == limitText(i, old->second)) return;
            if (const auto val = parseCell(text)) {
                v.limits[kLimitKeys[i]] = *val;
                limitEdits_[i]->setText(limitText(i, *val));
            } else if (text.isEmpty()) {
                v.limits.erase(kLimitKeys[i]);
            } else {
                rejectText(text);
                return;
            }
            refreshPreview();
        });
    connect(pins_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (filling_ || currentEntry_ < 0 || item->column() != 2) return;
        auto& v = variant();
        v.pinMap.clear();
        for (int r = 0; r < pins_->rowCount(); ++r)
            v.pinMap[pins_->item(r, 1)->text().toStdString()] = pins_->item(r, 2)->text().trimmed().toStdString();
        refreshPreview();
    });

    fillList();
    if (!entries_.empty()) {
        const int keepVariant = currentVariant_;
        showEntry(0);
        if (hasPart_) selectVariant(keepVariant);
    }

    // Fits a 1366×768 notebook.
    resizeToScreen(this, {1320, 740});
}

library::Variant& SemiconductorEditor::variant() {
    return entries_.at(std::size_t(currentEntry_)).work.variants.at(std::size_t(currentVariant_));
}
const library::Variant& SemiconductorEditor::variant() const {
    return entries_.at(std::size_t(currentEntry_)).work.variants.at(std::size_t(currentVariant_));
}

void SemiconductorEditor::fillList() {
    filling_ = true;
    list_->clear();
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const auto& d = entries_[i].work;
        QString line2 = UiText::kindName(d.base);
        if (const auto* v = d.variant(""))
            for (const char* k : {"vmax", "imax"})
                if (auto it = v->limits.find(k); it != v->limits.end())
                    line2 += QStringLiteral(" · ") + UiText::format(it->second, k[0] == 'v' ? "V" : "A", 3);
        QString name = Language::libraryText(d.name);
        if (entries_[i].fromPart) name = tr("%1 (no circuito)").arg(name);
        auto* item = new QListWidgetItem(name + QLatin1Char('\n') + line2);
        item->setData(Qt::UserRole, int(i));
        item->setData(Qt::UserRole + 1, int(familyOf(d.base)));
        list_->addItem(item);
    }
    filling_ = false;
    filterList();
}

void SemiconductorEditor::filterList() {
    const int chip = chips_->checkedId();
    const QString q = search_->text().trimmed();
    for (int r = 0; r < list_->count(); ++r) {
        QListWidgetItem* item = list_->item(r);
        const auto& d = entries_[std::size_t(item->data(Qt::UserRole).toInt())].work;
        bool show = chip <= 0 || item->data(Qt::UserRole + 1).toInt() == chip;
        if (show && !q.isEmpty()) {
            QString hay = item->text() + Language::libraryText(d.description);
            for (const auto& v : d.variants) hay += QString::fromStdString(" " + v.partNumber + " " + v.manufacturer);
            show = hay.contains(q, Qt::CaseInsensitive);
        }
        item->setHidden(!show);
    }
}

void SemiconductorEditor::showEntry(int index) {
    if (index < 0 || index >= int(entries_.size())) return;
    currentEntry_ = index;
    currentVariant_ = 0;
    const auto& d = entries_[std::size_t(index)].work;
    for (std::size_t i = 0; i < d.variants.size(); ++i)
        if (d.variants[i].isDefault) currentVariant_ = int(i);
    filling_ = true;
    for (int r = 0; r < list_->count(); ++r)
        if (list_->item(r)->data(Qt::UserRole).toInt() == index) list_->setCurrentRow(r);
    for (int i = 0; i < 3; ++i)
        levels_[i]->setChecked(std::find(d.levels.begin(), d.levels.end(), kLevelNames[i]) != d.levels.end() ||
                               (d.levels.empty() && i == 0));
    filling_ = false;
    warning_->clear();
    refresh();
}

void SemiconductorEditor::selectVariant(int index) {
    if (currentEntry_ < 0) return;
    const auto& d = entries_[std::size_t(currentEntry_)].work;
    if (index < 0 || index >= int(d.variants.size())) return;
    currentVariant_ = index;
    refresh();
}

std::unique_ptr<Component> SemiconductorEditor::build() const {
    if (currentEntry_ < 0) return nullptr;
    const auto& d = entries_[std::size_t(currentEntry_)].work;
    auto c = library::instantiate(d, variant().id, "D1");
    if (!c) return nullptr;
    // Show everything the highest level offers.
    for (int i = 2; i >= 0; --i)
        if (c->supports(PrecisionLevel(i))) {
            c->setPrecision(PrecisionLevel(i));
            break;
        }
    return c;
}

std::unique_ptr<Component> SemiconductorEditor::result(const std::string& reference) const {
    if (currentEntry_ < 0) return nullptr;
    auto c = library::instantiate(entries_[std::size_t(currentEntry_)].work, variant().id, reference);
    return c;
}

// Puts the values back and says why. The message goes last: refresh()
// writes its own.
void SemiconductorEditor::rejectText(const QString& text) {
    refresh();
    warning_->setText(tr("\"%1\" não é um valor válido. Exemplos: 2,52n  1,75  4p  1E-9. "
                         "Deixe vazio para \"não informado\".").arg(text));
}

void SemiconductorEditor::refresh() {
    if (currentEntry_ < 0) return;
    const auto& entry = entries_[std::size_t(currentEntry_)];
    const auto& d = entry.work;
    const auto& v = variant();
    const Family fam = familyOf(d.base);
    filling_ = true;

    title_->setText(v.partNumber.empty() ? Language::libraryText(d.name) : QString::fromStdString(v.partNumber));
    QStringList sub{UiText::kindName(d.base)};
    if (!v.package.empty()) sub << tr("encapsulamento %1").arg(QString::fromStdString(v.package));
    if (!v.manufacturer.empty()) sub << QString::fromStdString(v.manufacturer);
    sub << (d.origin.type == "fabricante" ? tr("modelo do fabricante (só no seu computador)")
            : d.origin.type == "usuario"  ? tr("modelo seu")
                                          : tr("modelo genérico"));
    subtitle_->setText(sub.join(QStringLiteral(" · ")));

    variant_->clear();
    for (const auto& cand : d.variants) variant_->addItem(variantLabel(cand));
    variant_->setCurrentIndex(currentVariant_);

    const auto c = build();
    params_->setRowCount(0);
    int top = 0;
    for (int i = 0; i < 3; ++i)
        if (levels_[i]->isChecked()) top = i;
    if (c) {
        for (const auto& info : c->parameters()) {
            const auto lv = c->parameterLevel(info.key);
            if (!lv || !c->choices(info.key).empty()) continue;
            const int r = params_->rowCount();
            params_->insertRow(r);
            auto* name = new QTableWidgetItem(UiText::parameterName(info.key));
            name->setData(Qt::UserRole, QString::fromStdString(info.key));
            name->setFlags(name->flags() & ~Qt::ItemIsEditable);
            auto* spice = new QTableWidgetItem(UiText::spiceName(info.key));
            spice->setFlags(spice->flags() & ~Qt::ItemIsEditable);
            spice->setFont(QFont(QStringLiteral("monospace")));
            QTableWidgetItem* value;
            if (v.informed(info.key) && v.parameter(info.key)) {
                value = new QTableWidgetItem(num(*v.parameter(info.key), info.unit));
            } else if (!v.informed(info.key)) {
                const double def = c->parameter(info.key).value_or(0.0);
                value = new QTableWidgetItem(tr("não informado"));
                value->setForeground(themed(0xf2c46d));
                value->setToolTip(tr("O datasheet não traz este número. O modelo usa o padrão do SPICE (%1).")
                                      .arg(num(def, info.unit, 3)));
            } else {
                // Not in the variant: the SPICE default.
                value = new QTableWidgetItem(num(c->parameter(info.key).value_or(0.0), info.unit));
                value->setForeground(themed(0x9aa4b5));
                value->setToolTip(tr("Valor padrão do SPICE (a variante não define)."));
            }
            const library::ParamDetail det = v.details.count(info.key) ? v.details.at(info.key) : library::ParamDetail{};
            auto* mn = new QTableWidgetItem(det.min ? num(*det.min, info.unit, 3) : QString());
            auto* mx = new QTableWidgetItem(det.max ? num(*det.max, info.unit, 3) : QString());
            auto* cond = new QTableWidgetItem(QString::fromStdString(det.condition));
            if (!det.source.empty()) cond->setToolTip(tr("Origem: %1").arg(QString::fromStdString(det.source)));
            auto* effect = new QTableWidgetItem(UiText::parameterEffect(info.key));
            effect->setFlags(effect->flags() & ~Qt::ItemIsEditable);
            const QString levelName[] = {tr("básico"), tr("intermediário"), tr("avançado")};
            const bool unused = int(*lv) > top;
            for (QTableWidgetItem* it : {name, spice, value, mn, mx, cond, effect}) {
                if (unused) it->setForeground(themed(0x5d6778));
                if (it->toolTip().isEmpty())
                    it->setToolTip(unused ? tr("Nível %1: não é usado, porque esse nível não está marcado.").arg(levelName[int(*lv)])
                                          : tr("Nível %1.").arg(levelName[int(*lv)]));
            }
            params_->setItem(r, 0, name);
            params_->setItem(r, 1, spice);
            params_->setItem(r, 2, value);
            params_->setItem(r, 3, mn);
            params_->setItem(r, 4, mx);
            params_->setItem(r, 5, cond);
            params_->setItem(r, 6, effect);
        }
        params_->resizeRowsToContents();

        // Pins.
        pins_->setRowCount(0);
        for (int i = 0; i < c->pinCount(); ++i) {
            const auto& pin = c->pins()[std::size_t(i)];
            pins_->insertRow(i);
            auto* num = new QTableWidgetItem(QString::fromStdString(pin.number));
            num->setFlags(num->flags() & ~Qt::ItemIsEditable);
            auto* nm = new QTableWidgetItem(QString::fromStdString(pin.name));
            nm->setFlags(nm->flags() & ~Qt::ItemIsEditable);
            const auto& order = c->modelPinOrder();
            int modelPin = i + 1;
            for (std::size_t m = 0; m < order.size(); ++m)
                if (order[m] == i) modelPin = int(m) + 1;
            pins_->setItem(i, 0, num);
            pins_->setItem(i, 1, nm);
            pins_->setItem(i, 2, new QTableWidgetItem(QString::number(modelPin)));
        }
    }

    const std::string fields[] = {v.manufacturer, v.partNumber, v.package, v.datasheetRevision, v.datasheet, v.footprint};
    for (int i = 0; i < 6; ++i) sheet_[i]->setText(QString::fromStdString(fields[i]));
    for (int i = 0; i < 4; ++i) {
        auto it = v.limits.find(kLimitKeys[i]);
        limitEdits_[i]->setText(it == v.limits.end() ? QString() : limitText(i, it->second));
    }
    genButton_->setEnabled(fam == Family::Diode);
    genButton_->setToolTip(fam == Family::Diode
                               ? tr("Você digita alguns pontos da curva Vf × If do datasheet e o app calcula Is, N e Rs.")
                               : tr("Por enquanto o gerador faz só diodos. Para transistores, digite os números na tabela "
                                    "ou importe o modelo do fabricante."));
    curveTitle_->setText(fam == Family::Diode ? tr("Curva corrente × tensão")
                         : fam == Family::Bjt  ? tr("Curvas Ic × Vce (uma por corrente de base)")
                                               : tr("Curvas Id × Vds (uma por tensão de gate)"));
    filling_ = false;
    refreshPreview();
}

void SemiconductorEditor::refreshPreview() {
    if (currentEntry_ < 0) return;
    const auto c = build();
    if (!c) return;
    const Family fam = familyOf(entries_[std::size_t(currentEntry_)].work.base);
    const double t = temperature_->value();
    curve_->setCurve(deviceCurve(*c, t));
    std::optional<QPointF> marker;
    if (fam == Family::Diode) {
        const double i = c->kindId() == "led" ? 20e-3 : 10e-3;
        if (const auto vf = diodeVoltageAt(*c, i, t)) marker = QPointF(*vf, i);
    }
    curve_->setMarker(marker);
    QStringList lines;
    for (const auto& l : c->spiceModelLines()) lines << QString::fromStdString(l);
    model_->setPlainText(lines.join(QLatin1Char('\n')));

    const auto& v = variant();
    for (int i = 0; i < 4; ++i) {
        auto it = v.limits.find(kLimitKeys[i]);
        const QString value = it == v.limits.end()
                                  ? themedCss(QStringLiteral("<span style='color:#f2c46d'>%1</span>")).arg(tr("não informado"))
                                  : QStringLiteral("<span style='font-family:monospace;font-size:15px'>%1</span>").arg(limitText(i, it->second));
        limitTiles_[i]->setText(themedCss(QStringLiteral("<span style='color:#9aa4b5;font-size:11px'>%1</span><br>%2"))
                                    .arg(limitLabel(fam, i), value));
    }

    // Warnings: missing numbers, an unchecked level.
    QStringList warn;
    if (!v.notInformed.empty()) {
        QStringList names;
        for (const auto& k : v.notInformed) names << UiText::spiceName(k);
        warn << tr("Não informado no datasheet: %1 (usa o padrão do SPICE).").arg(names.join(QStringLiteral(", ")));
    }
    if (!entries_[std::size_t(currentEntry_)].work.modelText.empty())
        warn << tr("Modelo do fabricante (%1): é ele que simula no nível Avançado. A curva e a tabela mostram os "
                   "parâmetros usados nos outros níveis.")
                    .arg(QString::fromStdString(entries_[std::size_t(currentEntry_)].work.modelName));
    bool anyLevel = false;
    for (auto* b : levels_) anyLevel |= b->isChecked();
    if (!anyLevel) warn << tr("Marque pelo menos um nível de precisão.");
    warning_->setText(warn.join(QStringLiteral("  ")));
}

void SemiconductorEditor::setValue(const std::string& key, std::optional<double> value) {
    if (currentEntry_ < 0) return;
    auto& v = variant();
    auto& ni = v.notInformed;
    auto it = std::find_if(v.parameters.begin(), v.parameters.end(), [&](const auto& p) { return p.first == key; });
    if (value) {
        if (it != v.parameters.end()) it->second = *value;
        else v.parameters.emplace_back(key, *value);
        ni.erase(std::remove(ni.begin(), ni.end(), key), ni.end());
    } else {
        if (it != v.parameters.end()) v.parameters.erase(it);
        if (std::find(ni.begin(), ni.end(), key) == ni.end()) ni.push_back(key);
    }
    refresh();
}

void SemiconductorEditor::addVariant(const QString& partNumber) {
    if (currentEntry_ < 0) return;
    auto& d = entries_[std::size_t(currentEntry_)].work;
    library::Variant v = variant();
    v.isDefault = false;
    v.partNumber = partNumber.trimmed().toStdString();
    std::string base = library::makeId(v.partNumber.empty() ? "variante" : v.partNumber);
    std::string id = base;
    for (int n = 2; std::any_of(d.variants.begin(), d.variants.end(), [&](const auto& x) { return x.id == id; }); ++n)
        id = base + "-" + std::to_string(n);
    v.id = id;
    d.variants.push_back(std::move(v));
    currentVariant_ = int(d.variants.size()) - 1;
    refresh();
}

void SemiconductorEditor::newVariant() {
    bool ok = false;
    const QString pn = QInputDialog::getText(this, tr("Nova variante"),
                                             tr("Código completo da nova variante (ex.: com o sufixo do encapsulamento).\n"
                                                "Ela começa com os números da variante atual: depois mude o que o datasheet dela diz."),
                                             QLineEdit::Normal, QString(), &ok);
    if (ok) addVariant(pn);
}

std::vector<library::VariantDiff> SemiconductorEditor::comparison(int a, int b) const {
    const auto& d = entries_.at(std::size_t(currentEntry_)).work;
    return library::compareVariants(d.variants.at(std::size_t(a)), d.variants.at(std::size_t(b)));
}

void SemiconductorEditor::compareDialog() {
    if (currentEntry_ < 0) return;
    const auto& d = entries_[std::size_t(currentEntry_)].work;
    if (d.variants.size() < 2) {
        warning_->setText(tr("Para comparar, crie outra variante com \"Nova variante\"."));
        return;
    }
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Comparar variantes"));
    auto* lay = new QVBoxLayout(&dlg);
    auto* row = new QHBoxLayout;
    auto* a = new QComboBox;
    auto* b = new QComboBox;
    for (const auto& v : d.variants) {
        a->addItem(variantLabel(v));
        b->addItem(variantLabel(v));
    }
    a->setCurrentIndex(currentVariant_);
    b->setCurrentIndex(currentVariant_ == 0 ? 1 : 0);
    row->addWidget(a, 1);
    row->addWidget(new QLabel(tr("×")));
    row->addWidget(b, 1);
    lay->addLayout(row);
    auto* table = new QTableWidget(0, 3);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    lay->addWidget(table, 1);
    auto* note = new QLabel(tr("Em destaque: o que muda de uma variante para a outra."));
    note->setObjectName("help");
    lay->addWidget(note);
    const auto proto = build();
    auto unitOf = [&](const std::string& key) -> std::string {
        if (key.rfind("limite:", 0) == 0) {
            for (int i = 0; i < 4; ++i)
                if (key.substr(7) == kLimitKeys[i]) return kLimitUnits[i];
            return {};
        }
        if (proto)
            for (const auto& info : proto->parameters())
                if (info.key == key) return info.unit;
        return {};
    };
    auto fill = [&, table, a, b] {
        auto shortName = [&](int i) {
            const auto& v = d.variants[std::size_t(i)];
            return QString::fromStdString(v.partNumber.empty() ? v.id : v.partNumber);
        };
        table->setHorizontalHeaderLabels({tr("Parâmetro"), shortName(a->currentIndex()), shortName(b->currentIndex())});
        const auto rows = comparison(a->currentIndex(), b->currentIndex());
        table->setRowCount(int(rows.size()));
        for (int r = 0; r < int(rows.size()); ++r) {
            const auto& x = rows[std::size_t(r)];
            const bool isLimit = x.key.rfind("limite:", 0) == 0;
            QString name = isLimit ? tr("Limite: %1").arg(limitLabel(familyOf(d.base), [&] {
                for (int i = 0; i < 4; ++i)
                    if (x.key.substr(7) == kLimitKeys[i]) return i;
                return 0;
            }()))
                                   : UiText::parameterName(x.key);
            const std::string unit = unitOf(x.key);
            auto cell = [&](const std::optional<double>& val) {
                return new QTableWidgetItem(val ? num(*val, unit) : tr("não informado"));
            };
            QTableWidgetItem* items[] = {new QTableWidgetItem(name), cell(x.a), cell(x.b)};
            for (int col = 0; col < 3; ++col) {
                if (x.differs) {
                    items[col]->setBackground(themed(0x3a2c10));
                    items[col]->setForeground(themed(0xf2c46d));
                }
                table->setItem(r, col, items[col]);
            }
        }
    };
    connect(a, &QComboBox::currentIndexChanged, &dlg, fill);
    connect(b, &QComboBox::currentIndexChanged, &dlg, fill);
    fill();
    auto* close = new QDialogButtonBox;
    close->addButton(tr("Fechar"), QDialogButtonBox::RejectRole);
    connect(close, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(close);
    dlg.resize(640, 480);
    dlg.exec();
}

void SemiconductorEditor::generate() {
    if (currentEntry_ < 0) return;
    GeneratorDialog dlg(libs_, Language::libraryText(entries_[std::size_t(currentEntry_)].work.name), true, this);
    connect(&dlg, &GeneratorDialog::librarySaved, this, &SemiconductorEditor::librarySaved);
    if (dlg.exec() != QDialog::Accepted) return;
    dlg.applyTo(variant());
    warning_->setText(tr("Valores gerados dos pontos do datasheet postos nesta variante."));
    refresh();
}

void SemiconductorEditor::readPdf() {
    if (currentEntry_ < 0) return;
    const auto& entry = entries_[std::size_t(currentEntry_)].work;
    DatasheetDialog dlg(DatasheetDialog::Purpose::Variant, entry.base, libs_, this);
    dlg.setVariantInfo(QString::fromStdString(variant().manufacturer), QString::fromStdString(variant().partNumber));
    if (dlg.exec() != QDialog::Accepted) return;
    if (dlg.wantsNewVariant()) addVariant(dlg.partNumber());
    dlg.applyTo(variant());
    QString done = tr("Valores do PDF postos nesta variante. Confira a tabela e o quadro Limites.");
    if (dlg.points().size() >= 3) {
        // The points of the graph go through the generator, to be reviewed there.
        GeneratorDialog gen(libs_, Language::libraryText(entry.name), true, this);
        connect(&gen, &GeneratorDialog::librarySaved, this, &SemiconductorEditor::librarySaved);
        gen.setTemperature(dlg.graphTemperature());
        gen.setSource(dlg.graphSource());
        gen.setPoints(dlg.points());
        if (gen.exec() == QDialog::Accepted) {
            gen.applyTo(variant());
            done += tr(" A curva veio dos pontos do gráfico.");
        }
    }
    refresh();
    warning_->setText(done);
}

void SemiconductorEditor::importModel() {
    ImportDialog dlg(libs_, this);
    QString id;
    connect(&dlg, &ImportDialog::imported, this, [&id](const QString& i) { id = i; });
    if (dlg.exec() != QDialog::Accepted || !libs_) return;
    emit librarySaved();
    // Show the imported component in the list.
    for (const auto& r : libs_->components())
        if (r.def->origin.type == "fabricante" &&
            std::none_of(entries_.begin(), entries_.end(), [&](const Entry& e) { return e.original.id == r.def->id; })) {
            entries_.push_back({*r.def, *r.def, false});
            fillList();
            showEntry(int(entries_.size()) - 1);
            warning_->setText(tr("Modelo importado para a Minha biblioteca."));
        }
}

void SemiconductorEditor::restore() {
    if (currentEntry_ < 0) return;
    auto& e = entries_[std::size_t(currentEntry_)];
    const std::string id = variant().id;
    for (const auto& v : e.original.variants)
        if (v.id == id) {
            variant() = v;
            warning_->setText(tr("Valores do datasheet restaurados nesta variante."));
            refresh();
            return;
        }
    warning_->setText(tr("Esta variante é nova: não há valores de biblioteca para restaurar."));
}

void SemiconductorEditor::saveAsMine() {
    if (currentEntry_ < 0 || !libs_) return;
    auto def = entries_[std::size_t(currentEntry_)].work;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Salvar como meu componente"),
                                               tr("Nome do componente (é como ele vai aparecer na lista):"), QLineEdit::Normal,
                                               tr("%1 (meu)").arg(Language::libraryText(def.name)), &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) return;
    def.id.clear();
    def.folder.clear();
    def.name = name.toStdString();
    def.author.clear();
    def.license.clear();
    def.origin.type = "usuario";
    if (def.category.empty()) def.category = "Meus componentes";
    std::string err;
    if (!libs_->saveToUserLibrary(def, &err)) {
        warning_->setText(tr("Não consegui salvar: %1").arg(QString::fromStdString(err)));
        return;
    }
    warning_->setText(tr("\"%1\" salvo na Minha biblioteca, com %n variante(s).", nullptr, int(def.variants.size())).arg(name));
    emit librarySaved();
}

} // namespace simc::ui

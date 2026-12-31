// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "LibraryDialog.h"
#include "Language.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "simc/core/ComponentFactory.h"
#include "simc/core/Digital.h"
#include "simc/library/Library.h"

#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFontMetrics>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cctype>
#include <map>

namespace simc::ui {

namespace fs = std::filesystem;
using library::LibraryManager;

std::vector<std::string> LibraryText::categoryOrder() {
    return {"Passivos", "Fontes e terra", "Portas lógicas", "Codificadores e decodificadores", "Mux e demux", "Aritmética", "Memória",
            "Contadores e registradores", "Blocos digitais",
            "Chaves", "Conectores", "Semicondutores genéricos", "Circuitos integrados (ideais)", "Motores", "Sensores", "Displays", "Entradas e saídas digitais", "Microcontroladores"};
}

QString LibraryText::howItSimulates(const std::string& base, bool generic) {
    static const std::map<std::string, int> group{
        {"resistor", 0}, {"capacitor", 0}, {"inductor", 0}, {"potentiometer", 0},
        {"vdc", 1}, {"vac", 1}, {"vpulse", 1}, {"idc", 1}, {"ground", 1},
        {"and2", 2}, {"or2", 2}, {"not", 2}, {"nand2", 2}, {"nor2", 2}, {"xor2", 2}, {"xnor2", 2}, {"buffer", 2},
        {"srlatch", 2}, {"dff", 2}, {"jkff", 2}, {"tff", 2}, {"counter4", 2},
        {"and3", 2}, {"and4", 2}, {"or3", 2}, {"or4", 2}, {"nand3", 2}, {"nand4", 2}, {"nor3", 2}, {"nor4", 2}, {"mux2", 3},
        {"switch", 4}, {"button", 4}, {"joystick", 15}, {"keypad4x4", 4}, {"hcsr04", 20}, {"dht11", 20},
        {"bmp280", 21}, {"mpu6050", 21}, {"bh1750", 21}, {"ds3231", 21}, {"eeprom24c32", 21}, {"sdcard", 22},
        {"diode", 5}, {"npn", 5}, {"nmos", 5}, {"zener", 5}, {"schottky", 5}, {"pnp", 5}, {"pmos", 5},
        {"njf", 5}, {"pjf", 5}, {"bridge", 5}, {"led", 7}, {"scr", 8}, {"triac", 8}, {"diac", 8},
        {"opamp", 9}, {"regulator", 9}, {"transformer", 0}, {"ecap", 0}, {"lamp", 0}, {"crystal", 0}, {"spdt", 4},
        {"funcgen", 1}, {"battery", 1}, {"vterm", 1}, {"vgen", 1}, {"iac", 1}, {"ipulse", 1}, {"vcvs", 10}, {"vccs", 10}, {"cccs", 10},
        {"ccvs", 10}, {"motor-dc", 11}, {"motor-dcp", 12}, {"servo", 11}, {"stepper", 12}, {"stepper-uni", 12},
        {"seg7", 16}, {"seg7x4", 16}, {"lcd1602", 17}, {"lcd2004", 17}, {"lcd1602i2c", 17}, {"lcd2004i2c", 17}, {"oled12864", 17},
        {"oled12864spi", 17}, {"tft240x320", 17}, {"tft128x160", 17}, {"tft240x240", 17}, {"matrix8x8", 17}, {"matrix32x8", 17},
        {"conn-header", 18}, {"conn-header2", 18}, {"conn-socket", 18}, {"conn-socket2", 18}, {"conn-screw", 18}, {"conn-jst", 18},
        {"conn-icsp", 18}, {"conn-audio", 18}, {"conn-dc", 19}, {"conn-usbc", 19},
        {"clock", 6}, {"lswitch", 6}, {"lled", 6}, {"lhex", 6}, {"mcu", 13}, {"subckt", 14}};
    const auto it = group.find(base);
    switch (it != group.end() ? it->second : LogicBlock::spec(base) ? 3 : -1) {
    case 0: return tr("elementos ideais do SPICE");
    case 1: return tr("fontes ideais do SPICE");
    case 2: return tr("modelos digitais genéricos");
    case 3: return tr("blocos feitos com as portas");
    case 4: return tr("ideal, com aberto e fechado");
    case 5: return generic ? tr("parâmetros padrão do SPICE") : tr("parâmetros da variante (datasheet)");
    case 6: return tr("entrada ou saída lógica");
    case 7: return tr("diodo com tensão direta típica da cor");
    case 8: return tr("modelo de dois transistores (aproximado)");
    case 9: return tr("bloco ideal (fonte comportamental)");
    case 15: return tr("dois potenciômetros e um botão ideais");
    case 16: return tr("um LED por segmento, com a tensão típica da cor");
    case 17: return tr("consumo elétrico aproximado, e o display entende os comandos do programa");
    case 18: return tr("só junta fios: não muda nada na simulação");
    case 19: return tr("fonte ideal enquanto a fonte está ligada nele");
    case 20: return tr("consumo elétrico aproximado, com os pulsos do datasheet");
    case 21: return tr("responde por I²C com os registradores do datasheet");
    case 22: return tr("responde por SPI como um cartão de verdade, com arquivos");
    case 10: return tr("fontes controladas do SPICE");
    case 11: return tr("motor ideal: só os dados de placa");
    case 12: return tr("modelo elétrico + mecânico com parâmetros do datasheet");
    case 13: return tr("programa rodando no simulador do chip, ligado ao circuito (co-simulação)");
    case 14: return tr("subcircuito SPICE do usuário (.subckt)");
    default: return tr("tipo desconhecido: %1").arg(QString::fromStdString(base));
    }
}

bool LibraryText::isFreeLicense(const std::string& license) {
    std::string l = license;
    std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    for (const char* f : {"CC0", "CC-BY", "MIT", "BSD", "GPL", "LGPL", "APACHE", "MPL", "ISC"})
        if (l.rfind(f, 0) == 0) return true;
    return false;
}

QString LibraryText::shortPath(const std::string& path) {
    QString p = QString::fromStdString(path);
    const QString home = QDir::homePath();
    if (p == home || p.startsWith(home + QLatin1Char('/'))) p = QLatin1Char('~') + p.mid(home.size());
    return p;
}

namespace {

QLabel* badge(const QString& text, const char* kind) {
    auto* b = new QLabel(text);
    b->setObjectName(kind); // badgeOk, badgeWarn, badgeInfo, badge
    return b;
}

} // namespace

LibraryDialog::LibraryDialog(LibraryManager* libs, QWidget* parent) : QDialog(parent), libs_(libs) {
    setWindowTitle(tr("Bibliotecas de componentes"));
    resizeToScreen(this, {1100, 600});
    auto* root = new QHBoxLayout(this);

    // Left: "Suas bibliotecas".
    auto* left = new QVBoxLayout;
    auto* leftTitle = new QLabel(tr("Suas bibliotecas"));
    leftTitle->setObjectName("panelTitle");
    auto* leftHelp = new QLabel(tr("Quando o mesmo componente existe em duas bibliotecas, vale a de número menor."));
    leftHelp->setObjectName("help");
    leftHelp->setWordWrap(true);
    list_ = new QListWidget;
    list_->setSpacing(3);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    left->addWidget(leftTitle);
    left->addWidget(leftHelp);
    left->addWidget(list_, 1);

    auto* order = new QHBoxLayout;
    up_ = new QPushButton(tr("▲ Subir"));
    down_ = new QPushButton(tr("▼ Descer"));
    up_->setToolTip(tr("Mais prioridade: vence quando o mesmo componente está em outra biblioteca."));
    down_->setToolTip(tr("Menos prioridade."));
    remove_ = new QPushButton(tr("Tirar da lista"));
    remove_->setToolTip(tr("Tira a biblioteca da lista. Os arquivos dela continuam onde estão."));
    order->addWidget(up_);
    order->addWidget(down_);
    order->addStretch(1);
    order->addWidget(remove_);
    left->addLayout(order);

    auto* adds = new QHBoxLayout;
    auto* create = new QPushButton(tr("+ Nova biblioteca"));
    auto* add = new QPushButton(tr("+ Adicionar pasta existente"));
    adds->addWidget(create);
    adds->addWidget(add);
    adds->addStretch(1);
    left->addLayout(adds);

    auto* zips = new QHBoxLayout;
    export_ = new QPushButton(tr("Exportar .zip…"));
    export_->setToolTip(tr("Gera um .zip com a biblioteca selecionada, para levar a outro computador ou compartilhar."));
    auto* import = new QPushButton(tr("Importar .zip…"));
    import->setToolTip(tr("Uma biblioteca inteira vira uma biblioteca nova; componentes soltos entram na Minha biblioteca. "
                          "Nada que você já tem é substituído."));
    open_ = new QPushButton(tr("Abrir pasta"));
    auto* reload = new QPushButton(tr("Recarregar"));
    reload->setToolTip(tr("Lê de novo as pastas, se você editou algum arquivo fora do programa."));
    zips->addWidget(export_);
    zips->addWidget(import);
    zips->addWidget(open_);
    zips->addStretch(1);
    zips->addWidget(reload);
    left->addLayout(zips);

    auto* leftBox = new QWidget;
    leftBox->setLayout(left);
    leftBox->setMinimumWidth(430);
    root->addWidget(leftBox, 4);

    // Right: details.
    auto* right = new QVBoxLayout;
    auto* head = new QHBoxLayout;
    title_ = new QLabel;
    title_->setObjectName("panelTitle");
    titleBadges_ = new QWidget;
    auto* tb = new QHBoxLayout(titleBadges_);
    tb->setContentsMargins(0, 0, 0, 0);
    head->addWidget(title_);
    head->addStretch(1);
    head->addWidget(titleBadges_);
    info_ = new QLabel;
    info_->setObjectName("infoBox");
    info_->setWordWrap(true);
    table_ = new QTableWidget(0, 3);
    table_->setHorizontalHeaderLabels({tr("Grupo"), tr("Componentes"), tr("Como simula")});
    table_->verticalHeader()->hide();
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionMode(QAbstractItemView::NoSelection);
    table_->setWordWrap(true);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    note_ = new QLabel;
    note_->setObjectName("help");
    note_->setWordWrap(true);
    right->addLayout(head);
    right->addWidget(info_);
    right->addWidget(table_, 1);
    right->addWidget(note_);
    root->addLayout(right, 6);

    connect(list_, &QListWidget::currentRowChanged, this, &LibraryDialog::showDetails);
    connect(up_, &QPushButton::clicked, this, [this] {
        const int i = current();
        if (libs_->move(i, -1)) changed(i - 1);
    });
    connect(down_, &QPushButton::clicked, this, [this] {
        const int i = current();
        if (libs_->move(i, 1)) changed(i + 1);
    });
    connect(create, &QPushButton::clicked, this, &LibraryDialog::createLibrary);
    connect(add, &QPushButton::clicked, this, &LibraryDialog::addExisting);
    connect(remove_, &QPushButton::clicked, this, &LibraryDialog::removeFromList);
    connect(export_, &QPushButton::clicked, this, &LibraryDialog::exportZip);
    connect(import, &QPushButton::clicked, this, &LibraryDialog::importZip);
    connect(open_, &QPushButton::clicked, this, &LibraryDialog::openFolder);
    connect(reload, &QPushButton::clicked, this, [this] {
        const int i = current();
        libs_->load();
        refresh(i);
        emit librariesChanged();
    });

    refresh(0);
}

int LibraryDialog::current() const { return list_->currentRow(); }

void LibraryDialog::refresh(int select) {
    list_->clear();
    const auto& libs = libs_->libraries();
    for (int i = 0; i < int(libs.size()); ++i) {
        const auto& lib = libs[i];
        const bool mine = lib.root == libs_->paths().userLibrary();
        const bool local = !lib.basic;

        auto* row = new QWidget;
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(8, 6, 8, 6);
        auto* num = new QLabel(QString::number(i + 1));
        num->setObjectName("number");
        num->setAlignment(Qt::AlignCenter);
        num->setFixedSize(26, 26);
        h->addWidget(num, 0, Qt::AlignTop);

        auto* text = new QVBoxLayout;
        text->setSpacing(2);
        auto* name = new QLabel(Language::libraryText(lib.name));
        name->setStyleSheet(QStringLiteral("font-weight: bold;"));
        const QString fullPath = LibraryText::shortPath(lib.root.string());
        auto* path = new QLabel(QFontMetrics(font()).elidedText(fullPath, Qt::ElideMiddle, 300));
        path->setToolTip(fullPath);
        path->setStyleSheet(themedCss(QStringLiteral("font-family: monospace; color: #9aa4b5;")));
        path->setTextInteractionFlags(Qt::TextSelectableByMouse);
        auto* badges = new QHBoxLayout;
        badges->setSpacing(4);
        badges->addWidget(lib.readOnly ? badge(tr("somente leitura"), "badgeWarn") : badge(tr("editável"), "badgeOk"));
        badges->addWidget(badge(tr("%n componente(s)", nullptr, int(lib.components.size())), "badge"));
        if (local && (mine || lib.root.string().rfind(libs_->paths().userData.string(), 0) == 0))
            badges->addWidget(badge(tr("só no seu computador"), "badgeInfo"));
        if (LibraryText::isFreeLicense(lib.license)) badges->addWidget(badge(tr("licença livre"), "badgeOk"));
        if (!fs::exists(lib.root)) badges->addWidget(badge(mine ? tr("criada no primeiro salvamento") : tr("pasta não encontrada"), mine ? "badge" : "badgeWarn"));
        if (!lib.problems.empty()) badges->addWidget(badge(tr("%n arquivo(s) com erro", nullptr, int(lib.problems.size())), "badgeWarn"));
        badges->addStretch(1);
        text->addWidget(name);
        text->addWidget(path);
        text->addLayout(badges);
        h->addLayout(text, 1);

        auto* active = new QCheckBox(tr("Ativa"));
        active->setChecked(lib.active);
        active->setToolTip(tr("Desligada, os componentes dela somem da lista (os arquivos continuam lá)."));
        connect(active, &QCheckBox::toggled, this, [this, i](bool on) {
            libs_->setActive(i, on);
            changed(i);
        });
        h->addWidget(active, 0, Qt::AlignTop);

        auto* item = new QListWidgetItem(list_);
        item->setSizeHint(row->sizeHint());
        list_->setItemWidget(item, row);
    }
    list_->setCurrentRow(std::clamp(select, 0, int(libs.size()) - 1));
}

void LibraryDialog::showDetails(int index) {
    const auto& libs = libs_->libraries();
    if (index < 0 || index >= int(libs.size())) return;
    const auto& lib = libs[index];
    const bool mine = lib.root == libs_->paths().userLibrary();
    up_->setEnabled(index > 0);
    down_->setEnabled(index + 1 < int(libs.size()));
    remove_->setEnabled(!lib.basic && !mine);
    export_->setEnabled(fs::exists(lib.root) && !lib.components.empty());
    open_->setEnabled(fs::exists(lib.root));

    title_->setText(Language::libraryText(lib.name));
    auto* tb = static_cast<QHBoxLayout*>(titleBadges_->layout());
    while (QLayoutItem* it = tb->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    tb->addWidget(lib.readOnly ? badge(tr("somente leitura"), "badgeWarn") : badge(tr("editável"), "badgeOk"));
    if (LibraryText::isFreeLicense(lib.license)) tb->addWidget(badge(tr("licença livre"), "badgeOk"));

    QString info;
    if (lib.basic)
        info = tr("Só o básico, com comportamento ideal e sem nada de fabricante. É a única biblioteca que acompanha "
                  "o app. Peças reais (74HC161, BC547…) e placas ficam nas bibliotecas do usuário.");
    else if (mine)
        info = tr("Componentes criados por você. Ficam só no seu computador e nunca são alterados pelo app sem você "
                  "pedir; atualizar ou desinstalar o app não mexe nesta pasta.");
    else
        info = lib.description.empty() ? tr("Biblioteca do usuário.") : QString::fromStdString(lib.description);
    info_->setText(info);

    // One row per category, in the order of telas/Imagem 7.
    std::vector<std::string> order = LibraryText::categoryOrder();
    for (const auto& c : lib.components)
        if (std::find(order.begin(), order.end(), c.category) == order.end()) order.push_back(c.category);
    // Inside a group, the order of the basic kinds (resistor, capacitor...).
    std::vector<const library::ComponentDef*> sorted;
    for (const auto& c : lib.components) sorted.push_back(&c);
    auto kindIndex = [](const std::string& base) {
        const auto& kinds = ComponentFactory::kinds();
        for (size_t i = 0; i < kinds.size(); ++i)
            if (kinds[i].id == base) return int(i);
        return int(kinds.size());
    };
    std::stable_sort(sorted.begin(), sorted.end(),
                     [&](const auto* a, const auto* b) { return kindIndex(a->base) < kindIndex(b->base); });
    table_->setRowCount(0);
    for (const auto& cat : order) {
        QStringList names;
        QStringList how;
        for (const auto* cp : sorted) {
            const auto& c = *cp;
            if (c.category != cat) continue;
            QString n = Language::libraryText(c.name);
            names << n;
            const QString h = LibraryText::howItSimulates(c.base, c.origin.type == "generico");
            if (!how.contains(h)) how << h;
        }
        if (names.isEmpty()) continue;
        const int r = table_->rowCount();
        table_->insertRow(r);
        table_->setItem(r, 0, new QTableWidgetItem(Language::libraryText(cat)));
        table_->setItem(r, 1, new QTableWidgetItem(names.join(QStringLiteral(", "))));
        auto* howItem = new QTableWidgetItem(how.join(QStringLiteral("; ")));
        howItem->setForeground(themed(0x9aa4b5));
        table_->setItem(r, 2, howItem);
    }
    table_->resizeRowsToContents();

    QStringList notes;
    if (lib.components.empty())
        notes << (mine ? tr("Ainda vazia. Selecione um componente no circuito e use \"Salvar na minha biblioteca…\" "
                            "no painel de propriedades.")
                       : tr("Nenhum componente nesta pasta."));
    if (lib.basic)
        notes << tr("Os semicondutores genéricos servem de ponto de partida: duplique um deles, ajuste os parâmetros "
                    "para a peça real e salve na sua biblioteca.");
    int hidden = 0;
    for (const auto& [id, at] : libs_->shadowed())
        if (at == index) ++hidden;
    if (hidden)
        notes << tr("%n componente(s) desta biblioteca estão escondidos por outra com número menor.", nullptr, hidden);
    if (!lib.active) notes << tr("Desligada: os componentes dela não aparecem na lista.");
    for (const auto& p : lib.problems) notes << tr("Não consegui ler: %1").arg(QString::fromStdString(p));
    note_->setText(notes.join(QStringLiteral("\n")));
}

void LibraryDialog::changed(int select) {
    std::string err;
    if (!libs_->saveConfig(&err))
        QMessageBox::warning(this, tr("Bibliotecas"), tr("Não consegui gravar a lista de bibliotecas: %1").arg(QString::fromStdString(err)));
    // Rebuilding the rows from inside a checkbox signal would delete the
    // sender; do it once control is back in the event loop.
    QMetaObject::invokeMethod(this, [this, select] { refresh(select); }, Qt::QueuedConnection);
    emit librariesChanged();
}

void LibraryDialog::createLibrary() {
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Nova biblioteca"), tr("Nome da biblioteca:"), QLineEdit::Normal,
                                               tr("Placas e módulos"), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString parent = QFileDialog::getExistingDirectory(this, tr("Onde criar a pasta da biblioteca?"), docs);
    if (parent.isEmpty()) return;
    const fs::path where = fs::path(parent.toStdString()) / library::makeId(name.trimmed().toStdString());
    std::string err;
    if (!libs_->createLibrary(where, name.trimmed().toStdString(), &err)) {
        QMessageBox::warning(this, tr("Nova biblioteca"), QString::fromStdString(err));
        return;
    }
    changed(1);
}

void LibraryDialog::addExisting() {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Pasta de uma biblioteca"), QDir::homePath());
    if (dir.isEmpty()) return;
    std::string err;
    if (!libs_->addExisting(dir.toStdString(), &err)) {
        QMessageBox::warning(this, tr("Adicionar pasta"), QString::fromStdString(err));
        return;
    }
    changed(1);
}

void LibraryDialog::removeFromList() {
    const int i = current();
    const auto& libs = libs_->libraries();
    if (i < 0 || i >= int(libs.size())) return;
    const auto answer = QMessageBox::question(
        this, tr("Tirar da lista"),
        tr("Tirar \"%1\" da lista? Os arquivos continuam em %2; dá para adicionar de novo depois.")
            .arg(Language::libraryText(libs[i].name), LibraryText::shortPath(libs[i].root.string())));
    if (answer != QMessageBox::Yes) return;
    if (libs_->removeFromList(i)) changed(i);
}

void LibraryDialog::exportZip() {
    const int i = current();
    const auto& libs = libs_->libraries();
    if (i < 0 || i >= int(libs.size())) return;
    const QString suggestion = QDir::homePath() + QLatin1Char('/') +
                               QString::fromStdString(libs[i].root.filename().string()) + QStringLiteral(".zip");
    QString file = QFileDialog::getSaveFileName(this, tr("Exportar biblioteca"), suggestion, tr("Pacote .zip (*.zip)"));
    if (file.isEmpty()) return;
    if (!file.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) file += QStringLiteral(".zip");
    std::string err;
    if (LibraryManager::exportZip(libs[i].root, file.toStdString(), &err))
        QMessageBox::information(this, tr("Exportar biblioteca"), tr("Pronto: %1").arg(LibraryText::shortPath(file.toStdString())));
    else
        QMessageBox::warning(this, tr("Exportar biblioteca"), QString::fromStdString(err));
}

void LibraryDialog::importZip() {
    const QString file = QFileDialog::getOpenFileName(this, tr("Importar biblioteca ou componente"), QDir::homePath(),
                                                      tr("Pacote .zip (*.zip)"));
    if (file.isEmpty()) return;
    std::string err;
    std::string where;
    if (!libs_->importZip(file.toStdString(), &err, &where)) {
        QMessageBox::warning(this, tr("Importar"), QString::fromStdString(err));
        return;
    }
    int select = 0;
    const auto& libs = libs_->libraries();
    for (int i = 0; i < int(libs.size()); ++i)
        if (libs[i].root.string() == where) select = i;
    changed(select);
    QMessageBox::information(this, tr("Importar"), tr("Importado em %1").arg(LibraryText::shortPath(where)));
}

void LibraryDialog::openFolder() {
    const int i = current();
    const auto& libs = libs_->libraries();
    if (i < 0 || i >= int(libs.size())) return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(libs[i].root.string())));
}

} // namespace simc::ui

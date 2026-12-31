// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "ComponentCreator.h"

#include "BoardText.h"
#include "FootprintDialog.h"
#include "FootprintPicker.h"
#include "FootprintView.h"
#include "SymbolEditor.h"

#include "simc/pcb/KicadFootprint.h"
#include "Language.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "AnalysisPanel.h"
#include "LibraryDialog.h"
#include "SymbolPainter.h"
#include "UiText.h"

#include "simc/core/Netlist.h"
#include "simc/core/Passives.h"
#include "simc/core/Schematic.h"
#include "simc/core/Sources.h"
#include "simc/core/Units.h"
#include "simc/importer/Importer.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"
#include "simc/core/AvrClock.h"
#include "simc/mcu/BackendFactory.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QVBoxLayout>

#include <fstream>
#include <sstream>

namespace simc::ui {

namespace {

constexpr int kColNumber = 0, kColName = 1, kColFunction = 2, kColTarget = 3, kColSide = 4, kColLoose = 5;

QLabel* panelTitle(const QString& text) {
    auto* l = new QLabel(text);
    l->setObjectName("panelTitle");
    return l;
}

QLabel* fieldLabel(const QString& text) {
    auto* l = new QLabel(text);
    l->setObjectName("help");
    return l;
}

QFrame* card(QWidget* content) {
    auto* f = new QFrame;
    f->setObjectName("card");
    f->setStyleSheet(themedCss(QStringLiteral("QFrame#card { border: 1px solid #2a3344; border-radius: 10px; background: #131926; }")));
    auto* l = new QVBoxLayout(f);
    l->setContentsMargins(12, 10, 12, 12);
    l->addWidget(content);
    return f;
}

QWidget* scrolled(QWidget* w) {
    auto* area = new QScrollArea;
    area->setWidget(w);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return area;
}

const char* sideName(char s) {
    switch (s) {
    case 'R': return QT_TRANSLATE_NOOP("simc::ui::ComponentCreator", "direita");
    case 'T': return QT_TRANSLATE_NOOP("simc::ui::ComponentCreator", "em cima");
    case 'B': return QT_TRANSLATE_NOOP("simc::ui::ComponentCreator", "embaixo");
    default: return QT_TRANSLATE_NOOP("simc::ui::ComponentCreator", "esquerda");
    }
}
const char kSides[] = {'L', 'R', 'T', 'B'};

// Names that are trademarks: the warning of telas/Imagem 8.
QString trademarkIn(const QString& name) {
    static const QStringList marks{QStringLiteral("Arduino"), QStringLiteral("Raspberry"), QStringLiteral("ESP32"),
                                   QStringLiteral("Espressif"), QStringLiteral("STM32"), QStringLiteral("Adafruit"),
                                   QStringLiteral("SparkFun"), QStringLiteral("Seeed"), QStringLiteral("Teensy")};
    for (const auto& m : marks)
        if (name.contains(m, Qt::CaseInsensitive)) return m;
    return {};
}

} // namespace

// ---------------------------------------------------------------------------

BoxPreview::BoxPreview(QWidget* parent) : QWidget(parent) { setMinimumHeight(200); }

void BoxPreview::setDefinition(const BoxDefinition& d) {
    def_ = d;
    update();
}

void BoxPreview::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), themed(0x0b0f17));
    p.setPen(themed(0x262d3a));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    BoxPart part("U1", def_);
    const SymbolShape s = boxShape(def_);
    QRectF all(QPointF(s.bodyMin.x, s.bodyMin.y), QPointF(s.bodyMax.x, s.bodyMax.y));
    for (const auto& pin : s.pins) all = all.united(QRectF(pin.x - 0.5, pin.y - 0.5, 1, 1));
    all.adjust(-1, -1, 1, 1);
    const double u = std::min(16.0, std::min(width() / all.width(), height() / all.height()));
    p.translate(QRectF(rect()).center() - all.center() * u);
    p.setPen(QPen(themed(0x7fa8f5), std::max(1.2, u / 9)));
    SymbolPainter::draw(p, part.kindId(), u, &part, false);
}

// ---------------------------------------------------------------------------

ComponentCreator::ComponentCreator(library::LibraryManager* libs, const Schematic* drawing, QWidget* parent)
    : QDialog(parent), libs_(libs), drawing_(drawing) {
    setWindowTitle(tr("Criar componente"));
    if (libs_) own_.setFolder(OwnFootprints::standardFolder(libs_->paths()));
    buildUi();
    BoxDefinition d = atmega328pDefinition();
    d.title.clear();
    d.subtitle = "ATmega328P";
    setDefinition(d);
    name_->setText(tr("Meu componente"));
    resizeToScreen(this, {1320, 740});
}

void ComponentCreator::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 10, 14, 12);
    root->setSpacing(8);

    auto* head = new QHBoxLayout;
    auto* title = new QLabel(tr("Criar componente"));
    title->setObjectName("panelTitle");
    crumb_ = fieldLabel({});
    head->addWidget(title);
    head->addSpacing(10);
    head->addWidget(crumb_);
    head->addStretch(1);
    root->addLayout(head);

    // The five steps of telas/Imagem 8.
    auto* steps = new QHBoxLayout;
    const QStringList names{tr("Identificação"), tr("Pinos e símbolo"), tr("Comportamento"),
                            tr("Placa (pode ficar pra depois)"), tr("Verificar e salvar")};
    for (int i = 0; i < names.size(); ++i) {
        auto* n = new QLabel(QString::number(i + 1));
        n->setObjectName("number");
        n->setFixedSize(26, 26);
        n->setAlignment(Qt::AlignCenter);
        steps->addWidget(n);
        auto* l = new QLabel(names[i]);
        if (i == 3) {
            l->setObjectName("help");
            l->setToolTip(tr("Onde cada pino é soldado na placa. Sem isso, a peça simula igual, e dá para escolher depois."));
        }
        steps->addWidget(l);
        steps->addSpacing(16);
    }
    steps->addStretch(1);
    root->addLayout(steps);

    auto* cols = new QHBoxLayout;
    cols->setSpacing(10);
    cols->addWidget(scrolled(card(buildIdentity())), 26);
    cols->addWidget(card(buildPins()), 34); // the table scrolls by itself
    cols->addWidget(scrolled(card(buildBehavior())), 36);
    root->addLayout(cols, 1);

    auto* bottom = new QHBoxLayout;
    bottom->addWidget(fieldLabel(tr("Salvar em")));
    saveIn_ = new QComboBox;
    if (libs_)
        for (size_t i = 0; i < libs_->libraries().size(); ++i) {
            const auto& lib = libs_->libraries()[i];
            if (lib.readOnly || lib.basic) continue;
            saveIn_->addItem(Language::libraryText(lib.name), int(i));
        }
    bottom->addWidget(saveIn_);
    bottom->addStretch(1);
    auto* buttons = bottom;
    auto* exportButton = new QPushButton(tr("Exportar pacote (.zip)"));
    auto* saveButton = new QPushButton(tr("Salvar componente"));
    saveButton->setStyleSheet(themedCss(QStringLiteral("QPushButton { background: #2fd27a; color: #08130c; font-weight: bold; border: none; }")));
    applyButton_ = new QPushButton(tr("Aplicar no circuito"));
    applyButton_->hide();
    buttons->addWidget(exportButton);
    buttons->addWidget(applyButton_);
    buttons->addWidget(saveButton);
    root->addLayout(bottom);
    connect(saveButton, &QPushButton::clicked, this, [this] {
        QString err, id;
        if (save(&err, &id)) {
            QMessageBox::information(this, tr("Salvar componente"),
                                     tr("\"%1\" está na biblioteca e já aparece na lista de componentes (tecla A).").arg(name_->text()));
        } else {
            QMessageBox::warning(this, tr("Salvar componente"), tr("Não consegui salvar: %1").arg(err));
        }
    });
    connect(exportButton, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getSaveFileName(this, tr("Exportar pacote"),
                                                       QDir::home().filePath(QString::fromStdString(library::makeId(name_->text().toStdString())) + QStringLiteral(".zip")),
                                                       tr("Pacote (*.zip)"));
        if (f.isEmpty()) return;
        QString err;
        if (exportPackage(f, &err))
            QMessageBox::information(this, tr("Exportar pacote"), tr("Pacote gravado em %1.").arg(f));
        else
            QMessageBox::warning(this, tr("Exportar pacote"), tr("Não consegui exportar: %1").arg(err));
    });
    connect(applyButton_, &QPushButton::clicked, this, [this] {
        emit applied(definition(), name_->text());
        accept();
    });
}

QWidget* ComponentCreator::buildIdentity() {
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(panelTitle(tr("1 · Identificação")));
    l->addWidget(fieldLabel(tr("Nome")));
    name_ = new QLineEdit;
    l->addWidget(name_);
    l->addWidget(fieldLabel(tr("Autor")));
    author_ = new QLineEdit;
    author_->setPlaceholderText(tr("Seu nome"));
    l->addWidget(author_);
    l->addWidget(fieldLabel(tr("Versão")));
    version_ = new QLineEdit(QStringLiteral("1.0"));
    l->addWidget(version_);
    l->addWidget(fieldLabel(tr("Licença do pacote")));
    license_ = new QComboBox;
    license_->addItem(tr("CC-BY-SA 4.0"), QStringLiteral("CC-BY-SA-4.0"));
    license_->addItem(tr("CC0 (domínio público)"), QStringLiteral("CC0-1.0"));
    license_->addItem(tr("CC-BY 4.0"), QStringLiteral("CC-BY-4.0"));
    license_->addItem(tr("Só no meu computador (sem licença livre)"), QString());
    license_->setToolTip(tr("Licença de quem recebe o pacote. Não é aconselhamento jurídico: revise antes de publicar."));
    l->addWidget(license_);
    trademark_ = new QLabel;
    trademark_->setWordWrap(true);
    trademark_->setStyleSheet(themedCss(QStringLiteral("border: 1px solid #8a6d1f; border-radius: 8px; background: #2a2210; "
                                             "color: #f2c46d; padding: 8px;")));
    trademark_->hide();
    l->addWidget(trademark_);

    l->addSpacing(6);
    l->addWidget(panelTitle(tr("Símbolo")));
    preview_ = new BoxPreview;
    l->addWidget(preview_, 1);
    auto* symbolRow = new QHBoxLayout;
    auto* draw = new QPushButton(tr("Desenhar o símbolo…"));
    draw->setObjectName("drawSymbol");
    draw->setToolTip(tr("Desenhe a peça do seu jeito e ponha cada pino onde quiser."));
    connect(draw, &QPushButton::clicked, this, &ComponentCreator::drawSymbol);
    symbolRow->addWidget(draw);
    backToBox_ = new QPushButton(tr("Voltar para a caixa"));
    backToBox_->setToolTip(tr("Tira o desenho e volta para a caixa automática."));
    connect(backToBox_, &QPushButton::clicked, this, [this] {
        BoxDefinition d = definition();
        d.ownSymbol = false;
        d.drawing.clear();
        for (auto& p : d.pins) p.at.reset();
        setSymbol(d);
    });
    symbolRow->addWidget(backToBox_);
    symbolRow->addStretch();
    l->addLayout(symbolRow);
    boxTexts_ = new QWidget;
    auto* tg = new QGridLayout(boxTexts_);
    tg->setContentsMargins(0, 0, 0, 0);
    tg->addWidget(fieldLabel(tr("Texto")), 0, 0);
    title_ = new QLineEdit;
    title_->setPlaceholderText(tr("igual ao nome"));
    tg->addWidget(title_, 0, 1);
    tg->addWidget(fieldLabel(tr("Embaixo")), 1, 0);
    subtitle_ = new QLineEdit;
    tg->addWidget(subtitle_, 1, 1);
    l->addWidget(boxTexts_);
    symbolHint_ = fieldLabel({});
    symbolHint_->setWordWrap(true);
    l->addWidget(symbolHint_);

    connect(name_, &QLineEdit::textChanged, this, [this] {
        refreshTrademark();
        refresh();
    });
    for (auto* e : {title_, subtitle_, version_, author_}) connect(e, &QLineEdit::textChanged, this, [this] { refresh(); });
    return w;
}

QWidget* ComponentCreator::buildPins() {
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(panelTitle(tr("2 · Pinos")));
    pins_ = new QTableWidget(0, 6);
    pins_->setHorizontalHeaderLabels({tr("Nº"), tr("Pino"), tr("Função"), tr("Liga no chip"), tr("Lado"), tr("Solto")});
    pins_->horizontalHeaderItem(kColLoose)->setToolTip(
        tr("Marque os pinos que podem ficar sem fio, como a base de um optoacoplador. O app não avisa quando eles ficam soltos."));
    pins_->horizontalHeaderItem(kColNumber)->setToolTip(
        tr("Número do pino no encapsulamento (1, 2, 3...). Com todos numerados e só à esquerda e à direita, "
           "o símbolo fica igual ao chip visto de cima."));
    pins_->horizontalHeader()->setSectionResizeMode(kColNumber, QHeaderView::Fixed);
    pins_->setColumnWidth(kColNumber, 34);
    pins_->verticalHeader()->hide();
    pins_->horizontalHeader()->setSectionResizeMode(kColName, QHeaderView::ResizeToContents);
    pins_->horizontalHeader()->setSectionResizeMode(kColFunction, QHeaderView::Stretch);
    pins_->horizontalHeader()->setSectionResizeMode(kColTarget, QHeaderView::Fixed);
    pins_->horizontalHeader()->setSectionResizeMode(kColSide, QHeaderView::Fixed);
    pins_->setColumnWidth(kColTarget, 92);
    pins_->setColumnWidth(kColSide, 96);
    pins_->horizontalHeader()->setSectionResizeMode(kColLoose, QHeaderView::Fixed);
    pins_->setColumnWidth(kColLoose, 48);
    pins_->setSelectionBehavior(QAbstractItemView::SelectRows);
    pins_->setMinimumHeight(260);
    l->addWidget(pins_, 1);
    connect(pins_, &QTableWidget::itemChanged, this, [this] { refresh(); });

    auto* row = new QHBoxLayout;
    auto* add = new QPushButton(tr("+ Adicionar pino"));
    auto* del = new QPushButton(tr("Remover"));
    auto* fill = new QComboBox;
    fill->addItem(tr("Preencher…"));
    fill->addItem(tr("com os pinos do chip"));
    fill->addItem(tr("como placa (com regulador e LED)"));
    fill->setToolTip(tr("Começa a tabela pronta; depois é só ajustar nomes, funções e lados."));
    row->addWidget(add);
    row->addWidget(del);
    row->addStretch(1);
    row->addWidget(fill);
    l->addLayout(row);
    connect(add, &QPushButton::clicked, this, [this] {
        addPin(tr("P%1").arg(pins_->rowCount() + 1), QString(), QString(), 'L');
        pins_->scrollToBottom();
        pins_->editItem(pins_->item(pins_->rowCount() - 1, kColName));
    });
    connect(del, &QPushButton::clicked, this, [this] {
        const int r = pins_->currentRow();
        if (r < 0) return;
        pins_->removeRow(r);
        refresh();
    });
    connect(fill, &QComboBox::activated, this, [this, fill](int i) {
        if (i == 1) fillPins(Preset::ChipPins);
        if (i == 2) fillPins(Preset::BoardPins);
        fill->setCurrentIndex(0);
    });
    auto* note = fieldLabel(tr("\"Liga no chip\" diz onde o pino vai por dentro: num pino do chip (PB5, VCC…) ou num nó "
                               "do .subckt. Dois pinos de alimentação podem ir no mesmo lugar (dois GND, por exemplo)."));
    note->setWordWrap(true);
    l->addWidget(note);
    return w;
}

QWidget* ComponentCreator::buildBehavior() {
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(panelTitle(tr("3 · Comportamento")));
    l->addWidget(fieldLabel(tr("Como esse componente funciona?")));
    behaviors_ = new QButtonGroup(this);
    auto* bg = new QGridLayout;
    const QStringList names{tr("Modelo SPICE"), tr("Digital"), tr("Microcontrolador"), tr("Circuito de outros componentes")};
    for (int i = 0; i < names.size(); ++i) {
        auto* b = new QPushButton(names[i]);
        b->setCheckable(true);
        behaviors_->addButton(b, i);
        if (i < 3) bg->addWidget(b, 0, i);
        else bg->addWidget(b, 1, 0, 1, 2);
    }
    l->addLayout(bg);

    pages_ = new QStackedWidget;
    // Modelo SPICE: a .subckt file of the user.
    {
        auto* p = new QWidget;
        auto* pl = new QVBoxLayout(p);
        pl->setContentsMargins(0, 4, 0, 0);
        auto* open = new QPushButton(tr("Escolher arquivo .lib / .cir / .sub…"));
        pl->addWidget(open);
        modelInfo_ = fieldLabel(tr("Nenhum arquivo. O componente usa um .subckt: cada nó dele liga num pino."));
        modelInfo_->setWordWrap(true);
        pl->addWidget(modelInfo_);
        subckt_ = new QComboBox;
        subckt_->hide();
        pl->addWidget(subckt_);
        vendor_ = new QCheckBox(tr("O arquivo é do fabricante (fica só no meu computador)"));
        pl->addWidget(vendor_);
        pl->addStretch(1);
        connect(open, &QPushButton::clicked, this, [this] {
            const QString f = QFileDialog::getOpenFileName(this, tr("Arquivo SPICE"), QString(),
                                                           tr("SPICE (*.lib *.cir *.sub *.mod *.txt *.spi);;Todos (*)"));
            QString err;
            if (!f.isEmpty() && !openModelFile(f, &err)) QMessageBox::warning(this, tr("Arquivo SPICE"), err);
        });
        connect(subckt_, &QComboBox::activated, this, [this](int i) {
            if (i < 0 || i >= int(subckts_.size())) return;
            modelName_ = subckts_[i].first;
            modelText_ = subckts_[i].second;
            // One pin per node, until the user renames them.
            updating_ = true;
            pins_->setRowCount(0);
            for (const auto& n : subcktNodes(modelText_, modelName_))
                addPin(QString::fromStdString(n).toUpper(), QString(), QString::fromStdString(n), pins_->rowCount() % 2 ? 'R' : 'L');
            updating_ = false;
            refresh();
        });
        connect(vendor_, &QCheckBox::toggled, this, [this](bool on) {
            if (on) license_->setCurrentIndex(license_->count() - 1);
            refresh();
        });
        pages_->addWidget(p);
    }
    // Digital and "Circuito de outros componentes": the drawing in the editor.
    {
        auto* p = new QWidget;
        auto* pl = new QVBoxLayout(p);
        pl->setContentsMargins(0, 4, 0, 0);
        digitalNote_ = fieldLabel(tr("Comportamento digital: monte a lógica com portas, flip-flops e blocos no editor, "
                                     "ponha um rótulo em cada entrada e saída, e use o desenho abaixo."));
        digitalNote_->setWordWrap(true);
        pl->addWidget(digitalNote_);
        drawingInfo_ = fieldLabel(tr("O circuito que está no editor vira o componente. Cada rótulo de nó vira um pino."));
        drawingInfo_->setWordWrap(true);
        pl->addWidget(drawingInfo_);
        auto* use = new QPushButton(tr("Usar o circuito do editor"));
        pl->addWidget(use);
        pl->addStretch(1);
        connect(use, &QPushButton::clicked, this, [this] {
            QString err;
            if (!useDrawing(&err)) QMessageBox::warning(this, tr("Circuito de outros componentes"), err);
        });
        pages_->addWidget(p);
    }
    // Microcontroller.
    {
        auto* p = new QWidget;
        auto* pl = new QGridLayout(p);
        pl->setContentsMargins(0, 4, 0, 0);
        pl->addWidget(fieldLabel(tr("Chip")), 0, 0, 1, 2);
        chip_ = new QComboBox;
        for (const auto& c : supportedChips())
            chip_->addItem(QString::fromStdString(c.label), QString::fromStdString(c.id));
        chip_->setToolTip(tr("Só os chips que o app realmente simula: os AVR da Microchip, o ESP32 e o STM32F103. "
                             "O ATmega328PB tem periféricos diferentes e ainda não é simulado."));
        pl->addWidget(chip_, 1, 0, 1, 2);
        pl->addWidget(fieldLabel(tr("Clock")), 2, 0);
        pl->addWidget(fieldLabel(tr("Programa inicial")), 2, 1);
        clock_ = new ValueEdit(16e6, QStringLiteral("Hz"));
        clock_->setMaximumWidth(QWIDGETSIZE_MAX);
        pl->addWidget(clock_, 3, 0);
        auto* progRow = new QHBoxLayout;
        program_ = new QLabel(tr("nenhum (o usuário escolhe o arquivo)"));
        auto* pick = new QPushButton(tr("…"));
        pick->setToolTip(tr("Programa que já vem no componente. Vai junto no pacote."));
        progRow->addWidget(program_, 1);
        progRow->addWidget(pick);
        pl->addLayout(progRow, 3, 1);
        pl->addWidget(fieldLabel(tr("A placa também tem")), 4, 0, 1, 2);
        auto* ledRow = new QHBoxLayout;
        led_ = new QCheckBox(tr("LED L ligado ao"));
        ledPin_ = new QComboBox;
        fillLedPins();
        ledRow->addWidget(led_);
        ledRow->addWidget(ledPin_);
        ledKind_ = new QComboBox;
        ledKind_->addItem(tr("acende em 1"), int(BoxDefinition::LedKind::ToGnd));
        ledKind_->addItem(tr("acende em 0"), int(BoxDefinition::LedKind::ToVcc));
        fillLedKinds();
        ledRow->addWidget(ledKind_);
        ledRow->addStretch(1);
        pl->addLayout(ledRow, 5, 0, 1, 2);
        regulator_ = new QCheckBox(tr("Alimentação de 5 V pelos pinos 5V e VIN (regulador e saída 3,3 V)"));
        pl->addWidget(regulator_, 6, 0, 1, 2);
        adc_ = new QCheckBox(tr("ADC de 10 bits com referência de 5 V"));
        adc_->setChecked(true);
        pl->addWidget(adc_, 7, 0, 1, 2);
        pl->setRowStretch(8, 1);
        connect(pick, &QPushButton::clicked, this, [this] {
            const QString f = QFileDialog::getOpenFileName(this, tr("Programa inicial"), QString(),
                                                           tr("Programas (%1);;Todos (*)").arg(QString::fromStdString(chipInfo(currentChip())->programFiles)));
            if (!f.isEmpty()) setProgram(f);
        });
        for (auto* c : {led_, regulator_, adc_}) connect(c, &QCheckBox::toggled, this, [this] { refresh(); });
        connect(ledPin_, &QComboBox::activated, this, [this] { refresh(); });
        connect(ledKind_, &QComboBox::activated, this, [this] { refresh(); });
        connect(chip_, &QComboBox::activated, this, [this] { chipChanged(); });
        connect(clock_, &QLineEdit::editingFinished, this, [this] { refresh(); });
        pages_->addWidget(p);
    }
    l->addWidget(pages_);
    // Only as tall as the page that shows.
    auto shrink = [this] {
        for (int i = 0; i < pages_->count(); ++i)
            pages_->widget(i)->setSizePolicy(QSizePolicy::Preferred, i == pages_->currentIndex() ? QSizePolicy::Preferred : QSizePolicy::Ignored);
        pages_->updateGeometry();
    };
    connect(pages_, &QStackedWidget::currentChanged, this, shrink);
    shrink();
    connect(behaviors_, &QButtonGroup::idClicked, this, [this](int id) { setBehavior(Behavior(id)); });

    l->addSpacing(6);
    buildFootprint(l);
    l->addSpacing(6);
    l->addWidget(panelTitle(tr("5 · Verificar")));
    checks_ = new QLabel;
    checks_->setTextFormat(Qt::RichText);
    checks_->setWordWrap(true);
    l->addWidget(checks_);
    testInfo_ = new QLabel;
    testInfo_->setObjectName("infoBox");
    testInfo_->setWordWrap(true);
    l->addWidget(testInfo_);
    auto* testRow = new QHBoxLayout;
    testButton_ = new QPushButton;
    testRow->addWidget(testButton_);
    testRow->addStretch(1);
    l->addLayout(testRow);
    testResult_ = new QLabel;
    testResult_->setWordWrap(true);
    testResult_->hide();
    l->addWidget(testResult_);
    connect(testButton_, &QPushButton::clicked, this, [this] { runTest(); });

    return w;
}

void ComponentCreator::buildFootprint(QVBoxLayout* l) {
    l->addWidget(panelTitle(tr("4 · Placa (PCB)")));
    auto* note = fieldLabel(tr("Os pads onde a peça é soldada. O Nº do pino na tabela é o número do pad."));
    note->setWordWrap(true);
    l->addWidget(note);
    footprintBox_ = new QComboBox;
    footprintBox_->setObjectName("creatorFootprint");
    footprintBox_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    l->addWidget(footprintBox_);
    footprintView_ = new FootprintView;
    footprintView_->setMinimumSize(200, 170);
    l->addWidget(footprintView_);
    footprintNote_ = new QLabel;
    footprintNote_->setWordWrap(true);
    footprintNote_->setStyleSheet(themedCss(QStringLiteral("color: #f2c46d")));
    l->addWidget(footprintNote_);
    connect(footprintBox_, &QComboBox::activated, this, [this](int i) {
        const QString id = footprintBox_->itemData(i).toString();
        if (id == QLatin1String("?other")) {
            if (const std::string other = FootprintPicker::pick(this, own_, footprint_); !other.empty()) return setFootprint(other);
        } else if (id == QLatin1String("?make")) {
            return makeFootprintHere();
        } else {
            return setFootprint(id.toStdString());
        }
        fillFootprints();
    });
}

void ComponentCreator::setFootprint(const std::string& text) {
    footprint_ = pcb::footprintId(text);
    footprintPins_.clear();
    refresh();
}

void ComponentCreator::makeFootprintHere() {
    const BoxPart part("U1", definition());
    auto now = pcb::makeFootprint(footprint_);
    if (!now) {
        const auto usual = pcb::footprintChoices(part);
        now = pcb::makeFootprint(usual.empty() ? "HEADER-1" : usual.front().footprint);
    }
    const QString name = name_->text().trimmed();
    FootprintDialog dialog(name.isEmpty() ? tr("sem nome") : name, part.pinCount(), *now, this);
    if (dialog.exec() != QDialog::Accepted) return fillFootprints();
    const pcb::Footprint f = dialog.footprint();
    QString error;
    if (dialog.keep()) own_.save(f, &error);
    setFootprint(pcb::registerFootprint(f));
    if (!error.isEmpty()) QMessageBox::warning(this, tr("4 · Placa (PCB)"), error);
}

void ComponentCreator::fillFootprints() {
    const BoxPart part("U1", definition());
    const auto now = pcb::makeFootprint(footprint_);
    const QSignalBlocker quiet(footprintBox_);
    footprintBox_->clear();
    footprintBox_->addItem(tr("Escolher depois, na placa"), QString());
    std::set<std::string> listed;
    auto offer = [&](const std::string& id, const QString& name) {
        if (listed.insert(id).second) footprintBox_->addItem(name, QString::fromStdString(id));
    };
    for (const auto& c : pcb::footprintChoices(part)) offer(c.footprint, BoardWords::footprint(c.footprint));
    for (const auto& id : own_.ids())
        if (int(pcb::makeFootprint(id)->padNumbers().size()) >= part.pinCount()) offer(id, tr("%1 (meu)").arg(BoardWords::footprint(id)));
    if (now) offer(footprint_, BoardWords::footprint(footprint_));
    footprintBox_->addItem(tr("Outro…"), QStringLiteral("?other"));
    footprintBox_->addItem(tr("Criar ou importar…"), QStringLiteral("?make"));
    footprintBox_->setCurrentIndex(std::max(0, footprintBox_->findData(QString::fromStdString(now ? footprint_ : std::string()))));
    footprintView_->setVisible(now.has_value());
    if (now) footprintView_->set(*now);
    // Pins that no pad takes.
    const int missing = now ? part.pinCount() - int(pcb::pinsInOrder(part, *now).size()) : 0;
    footprintNote_->setVisible(missing > 0);
    footprintNote_->setText(tr("%n pino(s) ficam sem pad nesse encapsulamento.", nullptr, missing));
}

void ComponentCreator::drawSymbol() {
    SymbolEditor editor(definition(), this);
    if (editor.exec() == QDialog::Accepted) setSymbol(editor.definition());
}

void ComponentCreator::setSymbol(const BoxDefinition& d) {
    updating_ = true;
    ownSymbol_ = d.ownSymbol;
    strokes_ = d.drawing;
    showPinNames_ = d.showPinNames;
    showPinNumbers_ = d.showPinNumbers;
    pins_->setRowCount(0);
    for (const auto& p : d.pins)
        addPin(QString::fromStdString(p.name), Language::libraryText(p.function), QString::fromStdString(p.target), p.side, p.number, p.mayFloat, p.at);
    updating_ = false;
    refresh();
}

void ComponentCreator::editPart(const BoxDefinition& d, const QString& name) {
    setDefinition(d);
    name_->setText(name);
    applyButton_->show();
    setWindowTitle(tr("Editar componente"));
}

QStringList ComponentCreator::targetChoices() const {
    QStringList out{QString()};
    if (behavior() == Microcontroller) {
        const std::string chip = currentChip();
        for (const auto& t : mcuTargets(chip)) out << QString::fromStdString(t);
    } else {
        for (const auto& n : subcktNodes(modelText_, modelName_)) out << QString::fromStdString(n);
    }
    return out;
}

void ComponentCreator::setTargetCell(int row, const QString& target) {
    auto* combo = new QComboBox;
    combo->setEditable(true);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(4);
    combo->addItems(targetChoices());
    combo->setCurrentText(target);
    pins_->setCellWidget(row, kColTarget, combo);
    connect(combo, &QComboBox::currentTextChanged, this, [this] { refresh(); });
}

void ComponentCreator::addPin(const QString& name, const QString& function, const QString& target, char side, int number, bool mayFloat, std::optional<GridPoint> at) {
    const bool was = updating_;
    updating_ = true;
    const int r = pins_->rowCount();
    pins_->insertRow(r);
    pins_->setItem(r, kColNumber, new QTableWidgetItem(number > 0 ? QString::number(number) : QString()));
    auto* nameItem = new QTableWidgetItem(name);
    if (at) nameItem->setData(Qt::UserRole, QPoint(at->x, at->y));
    pins_->setItem(r, kColName, nameItem);
    pins_->setItem(r, kColFunction, new QTableWidgetItem(function));
    setTargetCell(r, target);
    auto* loose = new QTableWidgetItem;
    loose->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
    loose->setCheckState(mayFloat ? Qt::Checked : Qt::Unchecked);
    pins_->setItem(r, kColLoose, loose);
    auto* sideBox = new QComboBox;
    sideBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    sideBox->setMinimumContentsLength(5);
    for (char s : kSides) sideBox->addItem(tr(sideName(s)), QChar(s));
    sideBox->setCurrentIndex(std::max(0, sideBox->findData(QChar(side))));
    pins_->setCellWidget(r, kColSide, sideBox);
    connect(sideBox, &QComboBox::currentIndexChanged, this, [this, nameItem] {
        // On a drawn symbol it goes to a free place of that side.
        if (!updating_) nameItem->setData(Qt::UserRole, QVariant());
        refresh();
    });
    updating_ = was;
    refresh();
}

void ComponentCreator::fillPins(Preset p) {
    updating_ = true;
    pins_->setRowCount(0);
    if (p == Preset::ChipPins) {
        for (const auto& pin : chipDefinition(currentChip()).pins)
            addPin(QString::fromStdString(pin.name), Language::libraryText(pin.function), QString::fromStdString(pin.target), pin.side,
                   pin.number);
    } else if (const std::string id = boardOf(currentChip()); !id.empty()) {
        const BoxDefinition board = boardDefinition(id);
        for (const auto& pin : board.pins)
            addPin(QString::fromStdString(pin.name), Language::libraryText(pin.function), QString::fromStdString(pin.target), pin.side);
        regulator_->setChecked(true);
        led_->setChecked(true);
        ledPin_->setCurrentIndex(ledPin_->findData(QString::fromStdString(board.boardLed)));
        ledKind_->setCurrentIndex(ledKind_->findData(int(board.boardLedKind)));
    } else {
        // A board in the usual layout: D0–D13 on the right, A0–A5 on the
        // left, power on top, GND and RESET below (telas/Imagem 8).
        const char* fn[] = {"RX (serial)", "TX (serial)", QT_TR_NOOP("interrupção INT0"), "PWM · INT1", "digital", "PWM", "PWM",
                            "digital", "digital", "PWM", "PWM · SS", "PWM · MOSI", "MISO", "SCK · LED L"};
        const char* port[] = {"PD0", "PD1", "PD2", "PD3", "PD4", "PD5", "PD6", "PD7", "PB0", "PB1", "PB2", "PB3", "PB4", "PB5"};
        for (int i = 0; i < 14; ++i)
            addPin(QStringLiteral("D%1").arg(i), tr(fn[i]), QString::fromLatin1(port[i]), 'R');
        for (int i = 0; i < 6; ++i)
            addPin(QStringLiteral("A%1").arg(i), tr("entrada analógica (ADC%1)").arg(i), QStringLiteral("PC%1").arg(i), 'L');
        addPin(QStringLiteral("AREF"), tr("referência do ADC"), QStringLiteral("AREF"), 'L');
        addPin(QStringLiteral("5V"), tr("alimentação"), QStringLiteral("VCC"), 'T');
        addPin(QStringLiteral("3V3"), tr("saída de 3,3 V"), QStringLiteral("3V3"), 'T');
        addPin(QStringLiteral("VIN"), tr("entrada do regulador"), QStringLiteral("VIN"), 'T');
        addPin(QStringLiteral("GND"), tr("terra"), QStringLiteral("GND"), 'B');
        addPin(QStringLiteral("RESET"), tr("reset"), QStringLiteral("RESET"), 'B');
        regulator_->setChecked(true);
        led_->setChecked(true);
        ledPin_->setCurrentIndex(ledPin_->findData(QStringLiteral("PB5")));
        ledKind_->setCurrentIndex(0);
    }
    updating_ = false;
    refresh();
}

void ComponentCreator::setBehavior(Behavior b) {
    if (auto* button = behaviors_->button(int(b))) button->setChecked(true);
    pages_->setCurrentIndex(b == Microcontroller ? 2 : b == SpiceModel ? 0 : 1);
    digitalNote_->setVisible(b == Digital);
    // The "Liga no chip" choices depend on the behaviour.
    updating_ = true;
    for (int r = 0; r < pins_->rowCount(); ++r) {
        auto* c = qobject_cast<QComboBox*>(pins_->cellWidget(r, kColTarget));
        setTargetCell(r, c ? c->currentText() : QString());
    }
    pins_->setColumnHidden(kColLoose, b == Microcontroller); // there only the supply is needed
    pins_->horizontalHeaderItem(kColTarget)->setText(b == Microcontroller ? tr("Liga no chip") : tr("Nó do modelo"));
    updating_ = false;
    refresh();
}

std::string ComponentCreator::currentChip() const {
    const std::string id = chip_ ? chip_->currentData().toString().toStdString() : std::string();
    return id.empty() ? std::string("atmega328p") : id;
}

QString ComponentCreator::testPin() const {
    const ChipInfo* c = chipInfo(currentChip());
    return QString::fromStdString(c ? c->examplePin : std::string("PB5"));
}

void ComponentCreator::fillLedPins() {
    const QString keep = ledPin_->currentData().toString();
    ledPin_->clear();
    const std::string chip = currentChip();
    for (const auto& io : mcuIoPins(chip)) ledPin_->addItem(QString::fromStdString(io), QString::fromStdString(io));
    const int i = ledPin_->findData(keep.isEmpty() ? testPin() : keep);
    ledPin_->setCurrentIndex(i >= 0 ? i : std::max(0, ledPin_->findData(testPin())));
}

// Only some chip simulators tell the colour the program sends to an RGB LED.
void ComponentCreator::fillLedKinds() {
    const ChipInfo* c = chipInfo(currentChip());
    const int at = ledKind_->findData(int(BoxDefinition::LedKind::Rgb));
    if (c && c->rgbLed && at < 0) ledKind_->addItem(tr("RGB (WS2812)"), int(BoxDefinition::LedKind::Rgb));
    if (!(c && c->rgbLed) && at >= 0) ledKind_->removeItem(at);
}

void ComponentCreator::chipChanged() {
    // The pins a chip has differ: refresh the choices of every row.
    const bool was = updating_;
    updating_ = true;
    fillLedPins();
    fillLedKinds();
    for (int r = 0; r < pins_->rowCount(); ++r) {
        auto* c = qobject_cast<QComboBox*>(pins_->cellWidget(r, kColTarget));
        setTargetCell(r, c ? c->currentText() : QString());
    }
    const ChipInfo* info = chipInfo(currentChip());
    if (info) clock_->setValue(info->clock);
    chipTexts();
    updating_ = was;
    refresh();
}

void ComponentCreator::chipTexts() {
    const ChipInfo* info = chipInfo(currentChip());
    if (!info) return;
    const bool low = info->vcc < 4.0;
    clock_->setEnabled(!info->ownClock);
    clock_->setToolTip(info->ownClock ? tr("Neste chip quem escolhe o clock é o programa.") : tr("Ex.: 16M, 8 MHz, 32,768k, 16E6."));
    regulator_->setText(low ? tr("Entrada de 5 V no pino VIN, com regulador de 3,3 V")
                            : tr("Alimentação de 5 V pelos pinos 5V e VIN (regulador e saída 3,3 V)"));
    adc_->setText(low ? tr("ADC de 12 bits (0 a 3,3 V)") : tr("ADC de 10 bits com referência de 5 V"));
}

ComponentCreator::Behavior ComponentCreator::behavior() const {
    const int id = behaviors_->checkedId();
    return id < 0 ? Microcontroller : Behavior(id);
}

void ComponentCreator::setBoardLed(const QString& chipPin) {
    led_->setChecked(!chipPin.isEmpty());
    if (!chipPin.isEmpty()) ledPin_->setCurrentIndex(std::max(0, ledPin_->findData(chipPin)));
    refresh();
}

void ComponentCreator::setRegulator(bool on) {
    regulator_->setChecked(on);
    refresh();
}

void ComponentCreator::setProgram(const QString& path) {
    programPath_ = path;
    program_->setText(path.isEmpty() ? tr("nenhum (o usuário escolhe o arquivo)") : QFileInfo(path).fileName());
    program_->setToolTip(path);
    refresh();
}

bool ComponentCreator::openModelFile(const QString& path, QString* error) {
    std::ifstream in(path.toStdString(), std::ios::binary);
    if (!in) {
        if (error) *error = tr("Não consegui abrir %1.").arg(path);
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    const auto scan = importer::scanSpice(ss.str());
    subckts_.clear();
    for (size_t i = 0; i < scan.models.size(); ++i)
        if (scan.models[i].kind == importer::FoundModel::Kind::Subckt)
            subckts_.push_back({scan.models[i].name, importer::modelText(scan, int(i))});
    if (subckts_.empty()) {
        if (error) *error = tr("O arquivo não tem nenhum .subckt. Para um .model simples (diodo, transistor) use "
                               "Arquivo → Importar modelo do fabricante.");
        return false;
    }
    subckt_->clear();
    for (const auto& [n, t] : subckts_) subckt_->addItem(QString::fromStdString(n));
    subckt_->setVisible(subckts_.size() > 1);
    modelInfo_->setText(tr("%1: %n subcircuito(s). Cada nó vira um pino; renomeie à vontade.", "", int(subckts_.size()))
                            .arg(QFileInfo(path).fileName()));
    setBehavior(SpiceModel);
    subckt_->setCurrentIndex(0);
    emit subckt_->activated(0);
    return true;
}

bool ComponentCreator::useDrawing(QString* error) {
    if (!drawing_ || drawing_->parts().empty()) {
        if (error) *error = tr("O editor está vazio. Monte o circuito, ponha um rótulo em cada ligação de fora e volte aqui.");
        return false;
    }
    std::vector<std::string> ports;
    for (const auto& l : drawing_->labels()) {
        const std::string n = sanitizeNodeName(l.text);
        if (n != "0" && std::find(ports.begin(), ports.end(), n) == ports.end()) ports.push_back(n);
    }
    if (ports.empty()) {
        if (error) *error = tr("O circuito não tem rótulos de nó. Cada rótulo (tecla do rótulo na barra) vira um pino.");
        return false;
    }
    const auto built = drawing_->buildCircuit();
    std::string name = library::makeId(name_->text().toStdString());
    for (char& c : name)
        if (c == '-') c = '_';
    if (name.empty() || !std::isalpha(static_cast<unsigned char>(name[0]))) name = "comp_" + name;
    modelName_ = name;
    modelText_ = subcktFromCircuit(*built.circuit, name, ports);
    updating_ = true;
    pins_->setRowCount(0);
    for (const auto& l : drawing_->labels()) {
        const std::string n = sanitizeNodeName(l.text);
        if (n == "0") continue;
        bool seen = false;
        for (int r = 0; r < pins_->rowCount(); ++r)
            if (auto* c = qobject_cast<QComboBox*>(pins_->cellWidget(r, kColTarget)); c && c->currentText() == QString::fromStdString(n))
                seen = true;
        if (!seen) addPin(QString::fromStdString(l.text), QString(), QString::fromStdString(n), pins_->rowCount() % 2 ? 'R' : 'L');
    }
    updating_ = false;
    drawingInfo_->setText(tr("Pronto: %n peça(s) do editor dentro do componente, %1 pino(s) pelos rótulos.", "",
                             int(built.circuit->components().size()))
                              .arg(ports.size()));
    if (behavior() != Digital) setBehavior(FromCircuit);
    else refresh();
    return true;
}

void ComponentCreator::setDefinition(const BoxDefinition& d) {
    updating_ = true;
    title_->setText(QString::fromStdString(d.title));
    subtitle_->setText(QString::fromStdString(d.subtitle));
    modelName_ = d.modelName;
    modelText_ = d.modelText;
    chip_->setCurrentIndex(std::max(0, chip_->findData(QString::fromStdString(d.chip))));
    fillLedPins();
    fillLedKinds();
    chipTexts();
    clock_->setValue(d.clock);
    lowFuse_ = d.lowFuse;
    fuseChip_ = d.chip;
    programPath_ = QString::fromStdString(d.program);
    program_->setText(programPath_.isEmpty() ? tr("nenhum (o usuário escolhe o arquivo)") : QFileInfo(programPath_).fileName());
    led_->setChecked(!d.boardLed.empty());
    if (!d.boardLed.empty()) ledPin_->setCurrentIndex(std::max(0, ledPin_->findData(QString::fromStdString(d.boardLed))));
    ledKind_->setCurrentIndex(std::max(0, ledKind_->findData(int(d.boardLedKind))));
    regulator_->setChecked(d.regulator);
    adc_->setChecked(d.adc);
    if (auto* b = behaviors_->button(d.behavior == BoxDefinition::Behavior::Microcontroller ? Microcontroller : SpiceModel))
        b->setChecked(true);
    pages_->setCurrentIndex(d.behavior == BoxDefinition::Behavior::Microcontroller ? 2 : 0);
    digitalNote_->hide();
    pins_->setColumnHidden(kColLoose, d.behavior == BoxDefinition::Behavior::Microcontroller);
    pins_->horizontalHeaderItem(kColTarget)->setText(d.behavior == BoxDefinition::Behavior::Microcontroller ? tr("Liga no chip") : tr("Nó do modelo"));
    if (!d.modelText.empty()) modelInfo_->setText(tr("O modelo %1 já está dentro do componente.").arg(QString::fromStdString(d.modelName)));
    footprint_ = pcb::footprintId(d.footprint);
    footprintPins_ = d.footprintPins;
    setSymbol(d);
}

BoxDefinition ComponentCreator::definition() const {
    BoxDefinition d;
    d.title = title_->text().trimmed().toStdString();
    if (d.title.empty()) d.title = name_->text().trimmed().toStdString();
    d.subtitle = subtitle_->text().trimmed().toStdString();
    d.behavior = behavior() == Microcontroller ? BoxDefinition::Behavior::Microcontroller : BoxDefinition::Behavior::Subcircuit;
    for (int r = 0; r < pins_->rowCount(); ++r) {
        BoxPinDef p;
        if (auto* it = pins_->item(r, kColNumber)) p.number = std::max(0, it->text().trimmed().toInt());
        if (auto* it = pins_->item(r, kColName)) p.name = it->text().trimmed().toStdString();
        if (auto* it = pins_->item(r, kColName); it && ownSymbol_ && it->data(Qt::UserRole).isValid())
            p.at = GridPoint{it->data(Qt::UserRole).toPoint().x(), it->data(Qt::UserRole).toPoint().y()};
        if (auto* it = pins_->item(r, kColFunction)) p.function = it->text().trimmed().toStdString();
        if (auto* c = qobject_cast<QComboBox*>(pins_->cellWidget(r, kColTarget))) p.target = c->currentText().trimmed().toStdString();
        if (auto* c = qobject_cast<QComboBox*>(pins_->cellWidget(r, kColSide))) p.side = c->currentData().toChar().toLatin1();
        if (auto* it = pins_->item(r, kColLoose)) p.mayFloat = d.behavior == BoxDefinition::Behavior::Subcircuit && it->checkState() == Qt::Checked;
        d.pins.push_back(p);
    }
    d.ownSymbol = ownSymbol_;
    d.drawing = strokes_;
    d.showPinNames = showPinNames_;
    d.showPinNumbers = showPinNumbers_;
    d.footprint = pcb::footprintText(footprint_);
    d.footprintPins = footprintPins_;
    if (d.behavior == BoxDefinition::Behavior::Microcontroller) {
        d.chip = chip_->currentData().toString().toStdString();
        d.clock = clock_->value().value_or(16e6);
        d.program = programPath_.toStdString();
        if (d.chip == fuseChip_) setLowFuse(d, lowFuse_);
        d.boardLed = led_->isChecked() ? ledPin_->currentData().toString().toStdString() : std::string();
        if (led_->isChecked()) d.boardLedKind = BoxDefinition::LedKind(ledKind_->currentData().toInt());
        d.regulator = regulator_->isChecked();
        d.adc = adc_->isChecked();
    } else {
        d.modelName = modelName_;
        d.modelText = modelText_;
    }
    return d;
}

QString ComponentCreator::pinNameFor(const QString& chipPin) const {
    for (const auto& p : definition().pins)
        if (QString::fromStdString(p.target) == chipPin) {
            // "2" alone reads badly in a sentence.
            const QString name = QString::fromStdString(p.name);
            return !name.isEmpty() && name.front().isDigit() ? tr("pino %1").arg(name) : name;
        }
    return chipPin;
}

std::vector<BoxCheckItem> ComponentCreator::checks() const { return checkBox(definition()); }

void ComponentCreator::refreshTrademark() {
    const QString mark = trademarkIn(name_->text());
    trademark_->setVisible(!mark.isEmpty());
    if (!mark.isEmpty())
        trademark_->setText(tr("\"%1\" é marca registrada. Use o nome só pra identificar a placa. Projetos abertos "
                               "costumam liberar o desenho, mas não a marca: confira a licença dos arquivos antes de "
                               "compartilhar o pacote.").arg(mark));
}

void ComponentCreator::refresh() {
    if (updating_) return;
    const BoxDefinition d = definition();
    preview_->setDefinition(d);
    backToBox_->setVisible(ownSymbol_);
    boxTexts_->setVisible(!ownSymbol_);
    symbolHint_->setText(ownSymbol_ ? tr("Símbolo desenhado por você. Mudar o Lado na tabela leva o pino para um lugar livre daquele lado.")
                                    : tr("Cada pino fica no lado escolhido na tabela (coluna Lado). Para um símbolo com a cara da peça, use Desenhar o símbolo."));
    fillFootprints();
    crumb_->setText(tr("%1 › %2 (novo)").arg(saveIn_ && saveIn_->count() ? saveIn_->currentText() : tr("Minha biblioteca"),
                                             name_->text().trimmed().isEmpty() ? tr("sem nome") : name_->text().trimmed()));

    QStringList lines;
    for (const auto& c : checkBox(d)) {
        QString text;
        const QString x = QString::fromStdString(c.detail);
        switch (c.code) {
        case BoxCheck::PinsNamed: text = tr("Todos os pinos têm nome"); break;
        case BoxCheck::PinNameMissing: text = tr("O pino da linha %1 está sem nome").arg(x); break;
        case BoxCheck::PinNameRepeated: text = tr("Dois pinos com o nome %1").arg(x); break;
        case BoxCheck::TargetsUnique: text = tr("Nenhum pino ligado em dois lugares"); break;
        case BoxCheck::TargetRepeated: text = tr("%1 está ligado em dois pinos").arg(x); break;
        case BoxCheck::TargetUnknown:
            text = tr("O pino %1 liga em \"%2\", que não existe aqui").arg(x.section(QLatin1Char('|'), 0, 0), x.section(QLatin1Char('|'), 1));
            break;
        case BoxCheck::ChipKnown: text = tr("O app reconhece o chip"); break;
        case BoxCheck::ChipUnknown: text = tr("O app não simula o chip %1").arg(x); break;
        case BoxCheck::PowerOk: text = tr("Alimentação (VCC) e terra (GND) chegam num pino"); break;
        case BoxCheck::NoVcc: text = tr("Nenhum pino liga em VCC: o chip não vai ter alimentação"); break;
        case BoxCheck::NoGnd: text = tr("Nenhum pino liga em GND"); break;
        case BoxCheck::ModelOk: text = tr("O modelo existe e cada nó tem um pino"); break;
        case BoxCheck::ModelMissing: text = tr("Falta o modelo: escolha o arquivo ou use o circuito do editor"); break;
        case BoxCheck::NodeWithoutPin: text = tr("O nó %1 do modelo não tem pino (fica aberto)").arg(x); break;
        case BoxCheck::NoPins: text = tr("O componente não tem pinos"); break;
        case BoxCheck::FootprintMissing: text = tr("Sem encapsulamento: escolha no passo 4, ou depois na placa (F6)"); break;
        case BoxCheck::PinsTogether:
            text = tr("Os pinos %1 e %2 estão no mesmo ponto do símbolo").arg(x.section(QLatin1Char('|'), 0, 0), x.section(QLatin1Char('|'), 1));
            break;
        }
        lines << (c.ok ? themedCss(QStringLiteral("<span style='color:#6fdc9a'>✓</span> ")) : themedCss(QStringLiteral("<span style='color:#f2c46d'>!</span> "))) +
                     text.toHtmlEscaped();
    }
    checks_->setText(lines.join(QStringLiteral("<br>")));

    const bool mcu = d.behavior == BoxDefinition::Behavior::Microcontroller;
    const QString pin = pinNameFor(testPin());
    testButton_->setText(mcu ? tr("Rodar o teste do %1").arg(pin) : tr("Rodar o teste do modelo"));
    testInfo_->setText(mcu ? tr("Teste sugerido: o app carrega um programa que pisca o LED e confere se o %1 alterna. "
                                "Os avisos nunca bloqueiam. O componente é seu, você decide.").arg(pin)
                           : tr("Teste sugerido: o app liga cada pino num resistor e confere se o modelo simula. "
                                "Os avisos nunca bloqueiam. O componente é seu, você decide."));
}

ComponentCreator::TestResult ComponentCreator::runTest() {
    test_ = {};
    test_.ran = true;
    const BoxDefinition d = definition();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    Circuit circuit;
    auto& part = circuit.add<BoxPart>("U1", d);
    auto& gnd = circuit.add<Ground>();
    std::set<std::string> keep;
    double stop = 0;
    const ChipInfo* info = chipInfo(d.chip);
    const double supply = info ? info->vcc : 5.0;
    if (d.behavior == BoxDefinition::Behavior::Microcontroller) {
        // Power: the usual supply on the first VCC pin, or 9 V on VIN through the regulator.
        int vccPin = -1, vinPin = -1;
        for (size_t i = 0; i < d.pins.size(); ++i) {
            if (d.pins[i].target == "VCC" && vccPin < 0) vccPin = int(i);
            if (d.pins[i].target == "VIN" && vinPin < 0) vinPin = int(i);
            if (d.pins[i].target == "GND") circuit.connect(part.pin(int(i)), gnd.pin(0));
        }
        if (vccPin >= 0) {
            auto& v = circuit.add<VoltageSource>("V1", DcWave{supply});
            circuit.connect(v.pin("+"), part.pin(vccPin));
            circuit.connect(v.pin("-"), gnd.pin(0));
        } else if (vinPin >= 0 && d.regulator) {
            auto& v = circuit.add<VoltageSource>("V1", DcWave{supply < 4.0 ? 5.0 : 9.0});
            circuit.connect(v.pin("+"), part.pin(vinPin));
            circuit.connect(v.pin("-"), gnd.pin(0));
        }
        stop = 1.2;
    } else {
        // Each pin through 1 MΩ to ground: the model must load and solve.
        for (int i = 0; i < part.pinCount(); ++i) {
            auto& r = circuit.add<Resistor>("RT" + std::to_string(i), 1e6);
            circuit.connect(part.pin(i), r.pin("1"));
            circuit.connect(r.pin("2"), gnd.pin(0));
        }
    }
    Diagnostics diag;
    const NetMap nets = circuit.resolveNets(diag);
    std::vector<std::string> nodes;
    for (int i = 0; i < part.pinCount(); ++i) nodes.push_back(nets.netOf(part.pin(i)));
    const auto chipNets = part.chipNets(nodes);
    const std::string tp = testPin().toStdString();
    const std::string watched = chipNets.count(tp) ? chipNets.at(tp) : std::string();
    if (d.behavior == BoxDefinition::Behavior::Microcontroller) {
        keep.insert(watched);
        // The pin is watched even when nothing outside uses it.
        bool hasPin = false;
        for (const auto& p : d.pins) hasPin |= p.target == tp;
        if (!hasPin && d.boardLed != tp) {
            QApplication::restoreOverrideCursor();
            test_.message = tr("Nenhum pino liga no %1, que é o pino que o programa de teste pisca. "
                               "Ligue um pino no %1.").arg(testPin());
            testResult_->setText(QStringLiteral("! ") + test_.message);
            testResult_->setStyleSheet(themedCss(QStringLiteral("color: #f2c46d")));
            testResult_->show();
            return test_;
        }
    }
    markOpenPins(circuit, nets, keep);

    SimulationResult r;
    if (d.behavior == BoxDefinition::Behavior::Microcontroller) {
        TranAnalysis tran = TranAnalysis::fromSamples(stop, 1200);
        tran.maxStep = 20 * d.syncStep;
        const Netlist nl = NetlistGenerator::generate(circuit, tran, diag, "teste");
        McuCoSim cosim(d.syncStep);
        // The blink example of this chip in the basic library.
        const auto example = libs_ && info ? libs_->paths().basicLibrary / info->example : std::filesystem::path();
        std::string err;
        auto sim = mcu::createBackend(d.chip, d.clock, example.string(), err);
        if (!sim) {
            QApplication::restoreOverrideCursor();
            test_.message = tr("O programa de teste não rodou (%1): %2").arg(QString::fromStdString(example.string()),
                                                                             QString::fromStdString(err));
            testResult_->setText(QStringLiteral("! ") + test_.message);
            testResult_->show();
            return test_;
        }
        std::vector<std::string> nlNodes;
        for (int i = 0; i < part.pinCount(); ++i) nlNodes.push_back(nl.nets.netOf(part.pin(i)));
        cosim.addChip(part, nlNodes, std::move(sim));
        r = NgspiceEngine::instance().run(nl, {}, &cosim);
    } else {
        const Netlist nl = NetlistGenerator::generate(circuit, OpAnalysis{}, diag, "teste");
        r = NgspiceEngine::instance().run(nl);
    }
    QApplication::restoreOverrideCursor();

    const QString pin = pinNameFor(testPin());
    if (d.behavior == BoxDefinition::Behavior::Microcontroller) {
        const SimVector* v = r.voltage(watched);
        if (r.ok() && v && !v->real.empty()) {
            bool high = v->real.front() > supply / 2;
            for (double x : v->real) {
                const bool now = x > supply / 2;
                if (now != high) ++test_.toggles;
                high = now;
            }
        }
        test_.ok = test_.toggles >= 2;
        if (test_.ok)
            test_.message = tr("O %1 alternou %2 vezes em 1,2 s: o chip roda, a alimentação chega e o pino liga.").arg(pin).arg(test_.toggles);
        else if (r.diagnostics.contains(DiagCode::McuUnpowered))
            test_.message = tr("O chip ficou sem alimentação. Confira os pinos que ligam em VCC (ou VIN com o regulador) e GND.");
        else if (test_.message.isEmpty())
            test_.message = tr("O %1 não alternou. Confira se ele liga no %2 e se VCC e GND estão nos pinos certos.").arg(pin, testPin());
    } else {
        test_.ok = r.ok();
        test_.message = test_.ok ? tr("O modelo carregou e simulou com todos os pinos ligados.")
                                 : tr("O modelo não simulou: %1").arg(QString::fromStdString(r.log).trimmed().right(300));
    }
    testResult_->setText((test_.ok ? QStringLiteral("✓ ") : QStringLiteral("! ")) + test_.message);
    testResult_->setStyleSheet(themedCss(test_.ok ? QStringLiteral("color: #6fdc9a") : QStringLiteral("color: #f2c46d")));
    testResult_->show();
    return test_;
}

library::ComponentDef ComponentCreator::makeComponent() const {
    library::ComponentDef def;
    const BoxDefinition d = definition();
    def.name = name_->text().trimmed().toStdString();
    def.author = author_->text().trimmed().toStdString();
    def.version = version_->text().trimmed().toStdString();
    def.license = license_->currentData().toString().toStdString();
    const bool mcu = d.behavior == BoxDefinition::Behavior::Microcontroller;
    def.base = mcu ? "mcu" : "subckt";
    def.category = mcu ? "Microcontroladores" : "Meus componentes";
    def.description = mcu ? tr("Feito em Criar componente: %1 com %2 pinos.").arg(chip_->currentText()).arg(d.pins.size()).toStdString()
                          : tr("Feito em Criar componente: subcircuito com %1 pinos.").arg(d.pins.size()).toStdString();
    def.levels = {"basico"};
    def.origin.type = vendor_->isChecked() && !mcu ? "fabricante" : "usuario";
    def.box = d;
    if (!mcu) {
        def.modelName = d.modelName;
        def.modelText = d.modelText;
        def.modelSubckt = true;
        def.modelFile = "modelo.cir";
    }
    library::Variant v;
    v.id = "padrao";
    v.isDefault = true;
    if (mcu) v.parameters = {{"clock", d.clock}, {"sync", d.syncStep}};
    library::setFootprint(v, d.footprint, d.footprintPins);
    def.variants = {v};
    return def;
}

bool ComponentCreator::save(QString* error, QString* savedId) {
    if (!libs_ || saveIn_->count() == 0) {
        if (error) *error = tr("nenhuma biblioteca gravável");
        return false;
    }
    if (name_->text().trimmed().isEmpty()) {
        if (error) *error = tr("dê um nome ao componente");
        return false;
    }
    std::string err, id;
    if (!libs_->saveToLibrary(makeComponent(), saveIn_->currentData().toInt(), &err, &id)) {
        if (error) *error = QString::fromStdString(err);
        return false;
    }
    if (savedId) *savedId = QString::fromStdString(id);
    emit saved(QString::fromStdString(id));
    return true;
}

bool ComponentCreator::exportPackage(const QString& zipPath, QString* error) {
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        if (error) *error = tr("não consegui criar uma pasta temporária");
        return false;
    }
    library::ComponentDef def = makeComponent();
    def.id = library::makeId(def.name);
    if (def.id.empty()) def.id = "componente";
    const std::filesystem::path folder = std::filesystem::path(tmp.path().toStdString()) / def.id;
    std::string err;
    if (!library::writeComponent(def, folder, &err) || !library::LibraryManager::exportZip(folder, zipPath.toStdString(), &err)) {
        if (error) *error = QString::fromStdString(err);
        return false;
    }
    return true;
}

} // namespace simc::ui

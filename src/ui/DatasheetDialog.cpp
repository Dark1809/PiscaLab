// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "DatasheetDialog.h"
#include "Language.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "UiText.h"

#include "simc/core/ComponentFactory.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Units.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace simc::ui {

namespace {
enum Col { Use, Name, Value, Min, Typ, Max, Cond, Page };

constexpr int kMaxPages = 60; // the tables of a component are in the first pages

const char* const kBases[] = {"diode", "schottky", "zener", "led", "npn", "pnp", "nmos", "pmos", "njf", "pjf"};

modelgen::DeviceKind deviceOf(const std::string& base) {
    if (base == "npn" || base == "pnp") return modelgen::DeviceKind::Bjt;
    if (base == "nmos" || base == "pmos") return modelgen::DeviceKind::Mosfet;
    if (base == "njf" || base == "pjf") return modelgen::DeviceKind::Jfet;
    return modelgen::DeviceKind::Diode;
}

const char* unitFor(const std::string& key) {
    if (key == "vmax" || key == "vf" || key == "vth") return "V";
    if (key == "imax") return "A";
    if (key == "pmax") return "W";
    if (key == "tjmax") return "\xC2\xB0" "C";
    if (key == "cjo") return "F";
    if (key == "trr") return "s";
    if (key == "rdson") return "\xCE\xA9";
    return "";
}

QString showNumber(double v, const std::string& key) {
    const std::string unit = unitFor(key);
    return UiText::format(v, unit, key == "tjmax" || unit.empty() ? 4 : 3);
}

QString showNumber(const std::optional<double>& v, const std::string& key) { return v ? showNumber(*v, key) : QString(); }

std::optional<double> parse(const QString& text, double plainFactor = 1.0) {
    return parseValue(text.toStdString(), plainFactor);
}

QString shortNumber(double v) { return QString::number(v, 'g', 4).replace(QLatin1Char('.'), Language::decimalPoint()); }

// The parameter of the model a datasheet value goes to ("" = a limit).
std::string modelKey(const std::string& key) {
    if (key == "cjo") return "cjo";
    if (key == "trr") return "tt";
    if (key == "hfe") return "bf";
    if (key == "vth") return "vto";
    if (key == "rdson") return "kp";
    return {};
}

bool isLimit(const std::string& key) { return key == "vmax" || key == "imax" || key == "pmax" || key == "tjmax"; }

bool baseHas(const std::string& base, const std::string& param) {
    const auto c = ComponentFactory::create(base, "X");
    return c && c->parameter(param).has_value();
}
} // namespace

DatasheetDialog::DatasheetDialog(Purpose purpose, const std::string& base, library::LibraryManager* libs, QWidget* parent)
    : QDialog(parent), purpose_(purpose), base_(base), libs_(libs) {
    setWindowTitle(tr("Ler datasheet em PDF"));
    // An empty box has to be seen on the dark background.
    setStyleSheet(themedCss(QStringLiteral("QTableView::indicator, QCheckBox::indicator { width: 13px; height: 13px; border: 1px solid #7d889b; "
                                 "border-radius: 3px; background: #10151f; }"
                                 "QTableView::indicator:checked, QCheckBox::indicator:checked { background: #4c8dff; border-color: #a9c7ff; }"
                                 "QCheckBox::indicator:disabled { border-color: #3a4252; }")));

    // --- left: the PDF
    auto* open = new QPushButton(tr("Abrir PDF…"));
    fileLabel_ = new QLabel(tr("nenhum arquivo aberto"));
    fileLabel_->setObjectName("help");
    auto* prev = new QToolButton;
    prev->setText(QStringLiteral("‹"));
    prev->setToolTip(tr("Página anterior"));
    auto* next = new QToolButton;
    next->setText(QStringLiteral("›"));
    next->setToolTip(tr("Próxima página"));
    pageLabel_ = new QLabel;
    auto* minus = new QToolButton;
    minus->setText(QStringLiteral("−"));
    minus->setToolTip(tr("Diminuir (Ctrl + roda do mouse)"));
    auto* plus = new QToolButton;
    plus->setText(QStringLiteral("+"));
    plus->setToolTip(tr("Aumentar (Ctrl + roda do mouse)"));
    auto* fit = new QToolButton;
    fit->setText(tr("Largura"));
    fit->setToolTip(tr("Ajusta a página à largura da janela"));
    for (auto* b : {prev, next, minus, plus, fit}) b->setAutoRaise(false);
    auto* bar = new QHBoxLayout;
    bar->addWidget(open);
    bar->addWidget(fileLabel_, 1);
    bar->addWidget(prev);
    bar->addWidget(pageLabel_);
    bar->addWidget(next);
    bar->addSpacing(10);
    bar->addWidget(minus);
    bar->addWidget(plus);
    bar->addWidget(fit);
    view_ = new PdfView;
    auto* left = new QWidget;
    auto* lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->addLayout(bar);
    lv->addWidget(view_, 1);

    // --- right: values and graph
    tabs_ = new QTabWidget;
    tabs_->addTab(makeValuesTab(), tr("1 · Valores das tabelas"));
    tabs_->addTab(makeGraphTab(), tr("2 · Pontos do gráfico"));
    if (purpose_ == Purpose::Points) {
        tabs_->setTabVisible(0, false);
        tabs_->setTabText(1, tr("Pontos do gráfico"));
        tabs_->setCurrentIndex(1);
    }

    auto* buttons = new QDialogButtonBox;
    okButton_ = buttons->addButton(purpose_ == Purpose::Points         ? tr("Usar estes pontos")
                                   : purpose_ == Purpose::NewComponent ? tr("Salvar na Minha biblioteca…")
                                                                       : tr("Usar no modelo"),
                                   QDialogButtonBox::ActionRole);
    buttons->addButton(tr("Cancelar"), QDialogButtonBox::RejectRole);
    connect(okButton_, &QPushButton::clicked, this, &DatasheetDialog::accepted);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* right = new QWidget;
    auto* rv = new QVBoxLayout(right);
    rv->setContentsMargins(0, 0, 0, 0);
    rv->addWidget(tabs_, 1);
    rv->addWidget(buttons);

    auto* split = new QSplitter(Qt::Horizontal);
    split->addWidget(left);
    split->addWidget(right);
    split->setStretchFactor(0, 1);
    split->setChildrenCollapsible(false);
    auto* root = new QVBoxLayout(this);
    root->addWidget(split, 1);

    connect(open, &QPushButton::clicked, this, &DatasheetDialog::chooseFile);
    connect(prev, &QToolButton::clicked, this, [this] { view_->showPage(view_->page() - 1); });
    connect(next, &QToolButton::clicked, this, [this] { view_->showPage(view_->page() + 1); });
    connect(plus, &QToolButton::clicked, this, [this] { view_->zoomBy(1.25); });
    connect(minus, &QToolButton::clicked, this, [this] { view_->zoomBy(0.8); });
    connect(fit, &QToolButton::clicked, view_, &PdfView::fitWidth);
    connect(view_, &PdfView::pageChanged, this, [this](int p) {
        pageLabel_->setText(tr("%1 de %2").arg(p).arg(file_.pageCount()));
        updateGraph();
    });
    connect(view_, &PdfView::picked, this, &DatasheetDialog::pick);
    connect(view_, &PdfView::markMoved, this, [this](int id, const QPointF& at) {
        if (id < 4) axisPos_[id] = at;
        else if (id - 4 < int(clicked_.size())) clicked_[std::size_t(id - 4)].pos = at;
        updateGraph();
    });
    connect(view_, &PdfView::markRemoved, this, [this](int id) {
        if (id >= 4 && id - 4 < int(clicked_.size())) clicked_.erase(clicked_.begin() + (id - 4));
        updateGraph();
    });
    connect(tabs_, &QTabWidget::currentChanged, this, [this](int tab) {
        view_->setPicking(tab == 1 && !path_.isEmpty());
        if (tab == 1) view_->setHighlight({});
        updateGraph();
    });

    resizeToScreen(this, {1320, 740});
    split->setSizes({width() - 600, 580});
    setBase(base_);
    setStep(X1);
}

QWidget* DatasheetDialog::makeValuesTab() {
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    auto* form = new QGridLayout;
    kind_ = new QComboBox;
    for (const char* b : kBases) kind_->addItem(UiText::kindName(b), QString::fromLatin1(b));
    kind_->setToolTip(tr("O que é o componente deste datasheet. O app tenta descobrir pelo texto: confira."));
    part_ = new QComboBox;
    part_->setEditable(true);
    part_->setInsertPolicy(QComboBox::NoInsert);
    part_->setToolTip(tr("Um PDF pode cobrir vários códigos, cada um com os seus números. Escolha o seu: "
                         "a tabela mostra só os valores dele."));
    maker_ = new QLineEdit;
    maker_->setPlaceholderText(tr("não encontrado"));
    revision_ = new QLineEdit;
    revision_->setPlaceholderText(tr("não encontrada"));
    auto* kindLabel = new QLabel(tr("Tipo"));
    form->addWidget(kindLabel, 0, 0);
    form->addWidget(kind_, 0, 1);
    form->addWidget(new QLabel(tr("Código")), 0, 2);
    form->addWidget(part_, 0, 3);
    form->addWidget(new QLabel(tr("Fabricante")), 1, 0);
    form->addWidget(maker_, 1, 1);
    form->addWidget(new QLabel(tr("Revisão")), 1, 2);
    form->addWidget(revision_, 1, 3);
    form->setColumnStretch(1, 1);
    form->setColumnStretch(3, 1);
    kind_->setEnabled(purpose_ == Purpose::NewComponent);
    v->addLayout(form);

    values_ = new QTableWidget(0, 8);
    values_->setHorizontalHeaderLabels({tr("Usar"), tr("Dado"), tr("Valor"), tr("Mín."), tr("Típ."), tr("Máx."), tr("Condição"), tr("Pág.")});
    values_->verticalHeader()->hide();
    values_->setSelectionBehavior(QAbstractItemView::SelectRows);
    values_->setSelectionMode(QAbstractItemView::SingleSelection);
    const int widths[] = {38, 122, 70, 58, 58, 58, 110, 34};
    for (int i = 0; i < 8; ++i) values_->setColumnWidth(i, widths[i]);
    values_->horizontalHeader()->setSectionResizeMode(Cond, QHeaderView::Stretch);
    values_->setToolTip(tr("Clique numa linha para ver de onde o número saiu. Marque o que quer usar e corrija o Valor se precisar."));
    v->addWidget(values_, 1);
    valuesNote_ = new QLabel;
    valuesNote_->setObjectName("help");
    valuesNote_->setWordWrap(true);
    v->addWidget(valuesNote_);
    newVariant_ = new QCheckBox(tr("Guardar numa variante nova (não mexe na atual)"));
    newVariant_->setVisible(purpose_ == Purpose::Variant);
    newVariant_->setToolTip(tr("Cada variante é um datasheet. Marque se este PDF não é o mesmo dos números que já estão no modelo."));
    v->addWidget(newVariant_);

    connect(kind_, &QComboBox::activated, this, [this] { setBase(kind_->currentData().toString().toStdString()); });
    connect(part_, &QComboBox::currentTextChanged, this, [this] {
        if (!filling_) fillTable();
    });
    connect(maker_, &QLineEdit::textChanged, this, &DatasheetDialog::updateNotes);
    connect(values_, &QTableWidget::itemSelectionChanged, this, [this] {
        const int r = values_->currentRow();
        if (filling_ || r < 0) return;
        const auto& s = found_[std::size_t(values_->item(r, Name)->data(Qt::UserRole).toInt())];
        view_->showPage(s.page);
        view_->setHighlight(QRectF(QPointF(s.x0, s.y0), QPointF(s.x1, s.y1)));
    });
    connect(values_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (filling_) return;
        if (item->column() == Value) updateRow(item->row());
        updateNotes();
    });
    return w;
}

QWidget* DatasheetDialog::makeGraphTab() {
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    stepLabel_ = new QLabel;
    stepLabel_->setWordWrap(true);
    stepLabel_->setObjectName("infoBox");
    v->addWidget(stepLabel_);

    auto* axes = new QHBoxLayout;
    xIs_ = new QComboBox;
    xIs_->addItem(tr("tensão (V)"));
    xIs_->addItem(tr("corrente"));
    currentUnit_ = new QComboBox;
    currentUnit_->addItem(QStringLiteral("mA"), 1e-3);
    currentUnit_->addItem(QStringLiteral("A"), 1.0);
    currentUnit_->addItem(QStringLiteral("µA"), 1e-6);
    currentUnit_->setToolTip(tr("A unidade escrita no eixo da corrente do gráfico."));
    temperature_ = new QSpinBox;
    temperature_->setRange(-55, 200);
    temperature_->setValue(25);
    temperature_->setSuffix(QStringLiteral(" °C"));
    temperature_->setToolTip(tr("Se o gráfico tem uma curva para cada temperatura, use só uma (de preferência 25 °C) e diga qual é aqui."));
    axes->addWidget(new QLabel(tr("Eixo X:")));
    axes->addWidget(xIs_, 1);
    axes->addWidget(new QLabel(tr("Corrente em")));
    axes->addWidget(currentUnit_);
    axes->addWidget(new QLabel(tr("Curva a")));
    axes->addWidget(temperature_);
    v->addLayout(axes);

    auto* grid = new QGridLayout;
    const QString names[] = {tr("X, 1º valor"), tr("X, 2º valor"), tr("Y, 1º valor"), tr("Y, 2º valor")};
    for (int i = 0; i < 4; ++i) {
        const int row = i / 2, col = (i % 2) * 3;
        grid->addWidget(new QLabel(names[i]), row, col);
        axisEdits_[i] = new QLineEdit;
        axisEdits_[i]->setMaximumWidth(80);
        axisEdits_[i]->setToolTip(tr("O número escrito no eixo, nesse ponto. O app tenta ler do PDF: confira."));
        grid->addWidget(axisEdits_[i], row, col + 1);
        stepButtons_[i] = new QPushButton(tr("Marcar"));
        stepButtons_[i]->setCheckable(true);
        grid->addWidget(stepButtons_[i], row, col + 2);
        connect(stepButtons_[i], &QPushButton::clicked, this, [this, i] { setStep(Step(i)); });
        connect(axisEdits_[i], &QLineEdit::textEdited, this, &DatasheetDialog::updateGraph);
    }
    logX_ = new QCheckBox(tr("escala log"));
    logY_ = new QCheckBox(tr("escala log"));
    logY_->setChecked(true);
    for (auto* c : {logX_, logY_})
        c->setToolTip(tr("Marque se o eixo vai de 10 em 10 vezes (0,1 · 1 · 10 · 100), com as linhas da grade desiguais."));
    grid->addWidget(logX_, 0, 6);
    grid->addWidget(logY_, 1, 6);
    v->addLayout(grid);

    points_ = new QTableWidget(0, 4);
    points_->setHorizontalHeaderLabels({tr("Ponto"), tr("If"), tr("Vf"), tr("Erro do modelo")});
    points_->verticalHeader()->hide();
    points_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    points_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    points_->setSelectionBehavior(QAbstractItemView::SelectRows);
    v->addWidget(points_, 1);
    auto* row = new QHBoxLayout;
    auto* more = new QPushButton(tr("Marcar pontos da curva"));
    auto* remove = new QPushButton(tr("Remover ponto"));
    auto* restart = new QPushButton(tr("Recomeçar"));
    restart->setToolTip(tr("Apaga as marcas dos eixos e os pontos."));
    row->addWidget(more);
    row->addWidget(remove);
    row->addWidget(restart);
    row->addStretch(1);
    v->addLayout(row);
    fitLabel_ = new QLabel;
    fitLabel_->setWordWrap(true);
    fitLabel_->setObjectName("help");
    v->addWidget(fitLabel_);

    connect(more, &QPushButton::clicked, this, [this] { setStep(Points); });
    connect(remove, &QPushButton::clicked, this, [this] {
        if (clicked_.empty()) return;
        const int r = points_->currentRow() >= 0 ? points_->currentRow() : int(clicked_.size()) - 1;
        clicked_.erase(clicked_.begin() + r);
        updateGraph();
    });
    connect(restart, &QPushButton::clicked, this, [this] {
        for (auto& a : axisPos_) a.reset();
        for (auto* e : axisEdits_) e->clear();
        clicked_.clear();
        setStep(X1);
    });
    connect(xIs_, &QComboBox::currentIndexChanged, this, [this](int i) {
        // The current axis is nearly always the log one.
        logX_->setChecked(i == 1);
        logY_->setChecked(i == 0);
        updateGraph();
    });
    connect(currentUnit_, &QComboBox::currentIndexChanged, this, &DatasheetDialog::updateGraph);
    connect(temperature_, &QSpinBox::valueChanged, this, &DatasheetDialog::updateGraph);
    connect(logX_, &QCheckBox::toggled, this, &DatasheetDialog::updateGraph);
    connect(logY_, &QCheckBox::toggled, this, &DatasheetDialog::updateGraph);
    return w;
}

// ---------------------------------------------------------------------------
// File and tables

void DatasheetDialog::chooseFile() {
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName(this, tr("Abrir o PDF do datasheet"),
                                                      settings.value(QStringLiteral("datasheet/pasta"), QDir::homePath()).toString(),
                                                      tr("PDF (*.pdf *.PDF);;Todos os arquivos (*)"));
    if (path.isEmpty()) return;
    settings.setValue(QStringLiteral("datasheet/pasta"), QFileInfo(path).absolutePath());
    openFile(path);
}

bool DatasheetDialog::openFile(const QString& path, QString* error) {
    QString why;
    PdfFile next;
    if (!next.open(path, &why)) {
        fileLabel_->setText(themedCss(QStringLiteral("<span style='color:#ff8a80'>%1</span>")).arg(why.toHtmlEscaped()));
        fileLabel_->setWordWrap(true);
        if (error) *error = why;
        return false;
    }
    view_->setFile(nullptr);
    file_ = std::move(next);
    path_ = QFileInfo(path).absoluteFilePath();
    fileLabel_->setWordWrap(false);
    fileLabel_->setText(QFileInfo(path).fileName());
    fileLabel_->setToolTip(path_);

    words_.clear();
    hasText_ = false;
    QString text;
    for (int p = 1; p <= std::min(file_.pageCount(), kMaxPages); ++p) {
        words_.push_back(file_.words(p));
        hasText_ |= words_.back().size() > 5;
        text += file_.text(p) + QLatin1Char('\n');
    }
    info_ = modelgen::findDatasheetInfo(text.toStdString());
    for (auto& a : axisPos_) a.reset();
    for (auto* e : axisEdits_) e->clear();
    clicked_.clear();
    graphPage_ = 0;

    maker_->setText(QString::fromStdString(info_.manufacturer));
    revision_->setText(QString::fromStdString(info_.revision));
    view_->setFile(&file_);
    if (purpose_ == Purpose::NewComponent && !info_.kind.empty()) base_ = info_.kind;
    setBase(base_);
    view_->setPicking(tabs_->currentIndex() == 1);
    setStep(X1);
    return true;
}

void DatasheetDialog::setBase(const std::string& base) {
    base_ = base;
    kind_->setCurrentIndex(kind_->findData(QString::fromStdString(base)));
    const bool diode = isDiodeBase();
    tabs_->setTabEnabled(1, diode);
    tabs_->setTabToolTip(1, diode ? QString() : tr("O gerador de curva faz só diodos por enquanto. Para transistores, use os valores das tabelas."));
    readTables();
}

bool DatasheetDialog::isDiodeBase() const { return deviceOf(base_) == modelgen::DeviceKind::Diode; }

void DatasheetDialog::setVariantInfo(const QString& manufacturer, const QString& partNumber) {
    variantMaker_ = manufacturer;
    variantPart_ = partNumber;
    updateNotes();
}

void DatasheetDialog::readTables() {
    std::vector<modelgen::Suggestion> all;
    for (std::size_t p = 0; p < words_.size(); ++p) {
        auto page = modelgen::findDatasheetValues(words_[p], deviceOf(base_), int(p) + 1);
        all.insert(all.end(), std::make_move_iterator(page.begin()), std::make_move_iterator(page.end()));
    }
    found_ = modelgen::mergeSuggestions(std::move(all));

    // The codes that have their own numbers first, then the others.
    filling_ = true;
    const QString before = part_->currentText();
    part_->clear();
    QStringList parts;
    for (const auto& s : found_)
        if (!s.part.empty() && !parts.contains(QString::fromStdString(s.part))) parts << QString::fromStdString(s.part);
    for (const auto& p : info_.parts)
        if (!parts.contains(QString::fromStdString(p)) && parts.size() < 20) parts << QString::fromStdString(p);
    part_->addItems(parts);
    // The one already in the variant, or in the name of the file.
    int pick = parts.indexOf(before.isEmpty() ? variantPart_ : before);
    if (pick < 0) {
        int longest = 0;
        for (int i = 0; i < parts.size(); ++i)
            if (QFileInfo(path_).completeBaseName().contains(parts[i], Qt::CaseInsensitive) && parts[i].size() > longest)
                pick = i, longest = int(parts[i].size());
    }
    part_->setCurrentIndex(pick >= 0 ? pick : parts.isEmpty() ? -1 : 0);
    if (parts.isEmpty()) part_->setEditText(variantPart_);
    filling_ = false;
    fillTable();
}

void DatasheetDialog::setPart(const QString& part) {
    part_->setEditText(part);
    fillTable();
}

void DatasheetDialog::fillTable() {
    filling_ = true;
    values_->setRowCount(0);
    const std::string part = part_->currentText().trimmed().toStdString();
    // Numbers of the chosen code, and the ones the table gives for every code.
    // Some rows name codes in short ("914/914A/4148"): they count too.
    auto shortOf = [](const std::string& p) {
        const auto at = p.find_first_of("NnCD");
        return p.size() > 4 && at != std::string::npos ? p.substr(at + 1) : std::string();
    };
    auto coverage = [&](const modelgen::Suggestion& s) {
        if (part.empty()) return 2;
        if (!s.part.empty()) return modelgen::partCoverage(s.part, part);
        bool names = false;
        const QStringList tokens = QString::fromStdString(s.line).split(QRegularExpression(QStringLiteral("[\\s/,]+")));
        for (const auto& known : info_.parts) {
            const std::string brief = shortOf(known);
            if (brief.size() < 3 || !tokens.contains(QString::fromStdString(brief))) continue;
            if (known == part) return 2;
            names = true;
        }
        return names ? 0 : 2;
    };
    auto mine = [&](const modelgen::Suggestion& s) { return coverage(s) > 0; };
    const bool anyMine = std::any_of(found_.begin(), found_.end(), [&](const auto& s) { return !s.part.empty() && mine(s); });
    std::vector<std::string> ticked;
    for (std::size_t i = 0; i < found_.size(); ++i) {
        const auto& s = found_[i];
        if ((anyMine || s.part.empty()) && !mine(s)) continue;
        const std::string target = modelKey(s.key);
        const int r = values_->rowCount();
        values_->insertRow(r);
        auto* use = new QTableWidgetItem;
        QString name = UiText::datasheetName(s.key, base_);
        if (!s.part.empty() && coverage(s) != 2) name += QStringLiteral(" · ") + QString::fromStdString(s.part);
        auto* label = new QTableWidgetItem(name);
        label->setData(Qt::UserRole, int(i));
        auto* value = new QTableWidgetItem(showNumber(s.value(), s.key));
        QString cond;
        if (!s.condition.empty()) cond = QString::fromStdString(s.condition);
        cond.replace(QStringLiteral("deg"), QStringLiteral("°")).replace(QStringLiteral("Ohm"), QStringLiteral("Ω"));
        cond.replace(QRegularExpression(QStringLiteral("(\\d\\s?)u([AVFs])\\b")), QStringLiteral("\\1µ\\2"));
        QTableWidgetItem* items[] = {use, label, value, new QTableWidgetItem(showNumber(s.min, s.key)), new QTableWidgetItem(showNumber(s.typ, s.key)),
                                     new QTableWidgetItem(showNumber(s.max, s.key)), new QTableWidgetItem(cond),
                                     new QTableWidgetItem(QString::number(s.page))};
        const bool usable = isLimit(s.key) || (!target.empty() && baseHas(base_, target));
        // Several rows for the same number: only the first one starts ticked,
        // and none when the codes were not told apart.
        const bool first = std::find(ticked.begin(), ticked.end(), s.key) == ticked.end();
        const bool ambiguous = !s.part.empty() && coverage(s) != 2;
        for (int c = 0; c < 8; ++c) {
            if (c != Value) items[c]->setFlags(items[c]->flags() & ~Qt::ItemIsEditable);
            if (c != Use) items[c]->setToolTip(tr("Linha do PDF: %1").arg(QString::fromStdString(s.line)));
            values_->setItem(r, c, items[c]);
        }
        if (usable) {
            use->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            use->setCheckState(first && !ambiguous ? Qt::Checked : Qt::Unchecked);
            if (first && !ambiguous) ticked.push_back(s.key);
        } else {
            use->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            value->setFlags(value->flags() & ~Qt::ItemIsEditable);
            for (auto* it : items) it->setForeground(themed(0x9aa4b5));
            use->setToolTip(s.key == "vf" ? tr("Só para conferir: a curva do diodo sai dos pontos do gráfico (aba 2).")
                                          : tr("O modelo deste componente não tem este parâmetro."));
        }
        updateRow(r);
    }
    filling_ = false;
    updateNotes();
}

std::optional<double> DatasheetDialog::cellValue(int row) const {
    const QString text = values_->item(row, Value)->text();
    // The cell shows 3 digits: untouched, the number of the PDF is used in full.
    const auto& s = found_[std::size_t(values_->item(row, Name)->data(Qt::UserRole).toInt())];
    if (s.value() && text == showNumber(s.value(), s.key)) return s.value();
    return parse(text);
}

void DatasheetDialog::updateRow(int row) {
    const bool was = filling_;
    filling_ = true;
    auto* value = values_->item(row, Value);
    const auto& s = found_[std::size_t(values_->item(row, Name)->data(Qt::UserRole).toInt())];
    const QString text = value->text().trimmed();
    if (text.isEmpty()) {
        value->setBackground(themed(0x3a2c10));
        value->setToolTip(tr("O datasheet só dá a faixa (mínimo e máximo), sem o típico. Digite o valor que quer usar; "
                             "vazio = guardo só a faixa e o valor do modelo não muda."));
    } else if (!cellValue(row)) {
        value->setBackground(themed(0x5a1d1d));
        value->setToolTip(tr("Não entendi este número. Exemplos: 4p  0,2  100  1E-9."));
    } else {
        value->setBackground(QBrush());
        value->setToolTip(!isLimit(s.key) && !s.typ ? tr("O datasheet não dá o típico: este é o %1.").arg(s.max ? tr("máximo") : tr("mínimo"))
                                                    : tr("Linha do PDF: %1").arg(QString::fromStdString(s.line)));
    }
    filling_ = was;
}

void DatasheetDialog::setTicked(int row, bool on) { values_->item(row, Use)->setCheckState(on ? Qt::Checked : Qt::Unchecked); }
bool DatasheetDialog::ticked(int row) const {
    const auto* it = values_->item(row, Use);
    return (it->flags() & Qt::ItemIsUserCheckable) && it->checkState() == Qt::Checked;
}
void DatasheetDialog::setValueText(int row, const QString& text) { values_->item(row, Value)->setText(text); }

void DatasheetDialog::updateNotes() {
    QStringList notes;
    if (path_.isEmpty()) {
        notes << tr("Clique em <b>Abrir PDF…</b> e escolha o datasheet que você baixou. Os valores das tabelas aparecem aqui.");
    } else if (!hasText_) {
        notes << tr("<b>Este PDF é uma imagem escaneada</b>: não há texto para ler, então os valores das tabelas têm de ser digitados. "
                    "A aba 2 (clicar nos pontos do gráfico) funciona normalmente.");
    } else if (found_.empty()) {
        notes << tr("Não reconheci nenhum valor nas tabelas deste PDF. Confira se o Tipo está certo; se estiver, digite os números "
                    "olhando a página ao lado.");
    } else {
        notes << tr("São sugestões: clique numa linha para ver o número marcado no PDF e confira antes de usar.");
        int same = 0;
        std::vector<std::string> keys;
        for (int r = 0; r < values_->rowCount(); ++r) {
            if (!ticked(r)) continue;
            const std::string k = found_[std::size_t(values_->item(r, Name)->data(Qt::UserRole).toInt())].key;
            same += std::find(keys.begin(), keys.end(), k) != keys.end();
            keys.push_back(k);
        }
        const QString warning = themedCss(QStringLiteral("<span style='color:#f2c46d'>%1</span>"));
        if (same) notes << warning.arg(tr("Você marcou o mesmo dado mais de uma vez: vale a última linha marcada."));
        if (std::find(keys.begin(), keys.end(), "rdson") != keys.end())
            notes << tr("O ganho do MOSFET (Kp) é estimado do RDS(on), com a tensão de gate da condição e o Vth.");
    }
    if (hasText_ && purpose_ == Purpose::Variant) {
        const QString maker = maker_->text().trimmed(), part = partNumber();
        const bool otherMaker = !variantMaker_.isEmpty() && !maker.isEmpty() && variantMaker_.compare(maker, Qt::CaseInsensitive);
        const bool otherPart = !variantPart_.isEmpty() && !part.isEmpty() && variantPart_.compare(part, Qt::CaseInsensitive);
        if (otherMaker || otherPart)
            notes << themedCss(QStringLiteral("<span style='color:#f2c46d'>%1</span>"))
                         .arg(tr("<b>Atenção:</b> a variante aberta é %1 e este PDF é de %2. Para não misturar os números, "
                                 "guarde numa variante nova.")
                                  .arg((variantPart_ + QLatin1Char(' ') + variantMaker_).trimmed().toHtmlEscaped(),
                                       (part + QLatin1Char(' ') + maker).trimmed().toHtmlEscaped()));
        const QString mark = (otherMaker || otherPart) ? QStringLiteral("1") : QStringLiteral("0");
        if (newVariant_->property("auto").toString() != mark) {
            newVariant_->setProperty("auto", mark);
            newVariant_->setChecked(otherMaker || otherPart);
        }
    }
    valuesNote_->setText(notes.join(QStringLiteral("<br>")));
    okButton_->setEnabled(!path_.isEmpty() && (purpose_ != Purpose::Points || points().size() >= 1));
}

// ---------------------------------------------------------------------------
// Graph

void DatasheetDialog::setStep(Step step) {
    step_ = step;
    updateGraph();
}

void DatasheetDialog::setAxes(bool voltageOnX, bool logX, bool logY) {
    xIs_->setCurrentIndex(voltageOnX ? 0 : 1);
    logX_->setChecked(logX);
    logY_->setChecked(logY);
}

void DatasheetDialog::setAxisValue(Step which, const QString& text) {
    axisEdits_[which]->setText(text);
    updateGraph();
}

void DatasheetDialog::pick(const QPointF& at) {
    if (path_.isEmpty()) return;
    const int page = view_->page();
    if (graphPage_ && graphPage_ != page) {
        // One graph at a time: marks of another page would mix two scales.
        for (auto& a : axisPos_) a.reset();
        for (auto* e : axisEdits_) e->clear();
        clicked_.clear();
        step_ = X1;
    }
    graphPage_ = page;
    if (step_ == Points) {
        clicked_.push_back({at});
        updateGraph();
        return;
    }
    const int i = int(step_);
    axisPos_[i] = at;
    // The label printed by the axis, when the PDF has it as text.
    if (page <= int(words_.size()))
        if (const auto n = modelgen::numberNear(words_[std::size_t(page - 1)], at.x(), at.y(), 22))
            axisEdits_[i]->setText(shortNumber(*n));
    // On to the next mark that is missing.
    step_ = Points;
    for (int k = 0; k < 4; ++k)
        if (!axisPos_[k]) {
            step_ = Step(k);
            break;
        }
    updateGraph();
    if (parse(axisEdits_[i]->text()) == std::nullopt) axisEdits_[i]->setFocus();
}

modelgen::AxisCalibration DatasheetDialog::axis(bool x) const {
    const int a = x ? X1 : Y1, b = x ? X2 : Y2;
    modelgen::AxisCalibration c;
    // The axis counts in its own unit (mA): "10" is 10 mA, and so is "10m".
    const bool voltage = x == (xIs_->currentIndex() == 0);
    const double unit = voltage ? 1.0 : currentUnit_->currentData().toDouble();
    auto v1 = parse(axisEdits_[a]->text(), unit), v2 = parse(axisEdits_[b]->text(), unit);
    if (v1) *v1 /= unit;
    if (v2) *v2 /= unit;
    if (!axisPos_[a] || !axisPos_[b] || !v1 || !v2) return c; // not valid()
    c.pixel1 = x ? axisPos_[a]->x() : axisPos_[a]->y();
    c.pixel2 = x ? axisPos_[b]->x() : axisPos_[b]->y();
    c.value1 = *v1;
    c.value2 = *v2;
    c.log = (x ? logX_ : logY_)->isChecked();
    return c;
}

std::vector<std::pair<double, double>> DatasheetDialog::points() const {
    std::vector<std::pair<double, double>> out;
    const auto x = axis(true), y = axis(false);
    if (!x.valid() || !y.valid()) return out;
    const double unit = currentUnit_->currentData().toDouble();
    const bool voltageOnX = xIs_->currentIndex() == 0;
    for (const auto& c : clicked_) {
        const double vx = x.valueAt(c.pos.x()), vy = y.valueAt(c.pos.y());
        out.emplace_back((voltageOnX ? vy : vx) * unit, voltageOnX ? vx : vy);
    }
    return out;
}

int DatasheetDialog::graphTemperature() const { return temperature_->value(); }

void DatasheetDialog::updateGraph() {
    if (!stepLabel_ || !view_ || !fitLabel_ || !okButton_) return;
    static const QString axisNames[] = {tr("X"), tr("X"), tr("Y"), tr("Y")};
    // Marks on the page of the graph.
    const bool here = tabs_->currentIndex() == 1 && graphPage_ == view_->page();
    std::vector<PdfView::Mark> marks;
    const QColor xColor(0x1f, 0x6f, 0xeb), yColor(0x8e, 0x44, 0xad), pColor(0xd6, 0x2d, 0x2d);
    if (here) {
        for (int i = 0; i < 4; ++i)
            if (axisPos_[i])
                marks.push_back({i, *axisPos_[i], i < 2 ? xColor : yColor, axisNames[i] + QStringLiteral(" = ") + axisEdits_[i]->text(),
                                 i < 2 ? Qt::Vertical : Qt::Horizontal});
        for (std::size_t k = 0; k < clicked_.size(); ++k)
            marks.push_back({int(k) + 4, clicked_[k].pos, pColor, QStringLiteral("P%1").arg(k + 1), {}});
    }
    view_->setMarks(std::move(marks));

    for (int i = 0; i < 4; ++i) {
        stepButtons_[i]->setChecked(step_ == Step(i));
        stepButtons_[i]->setText(axisPos_[i] ? tr("Marcado ✓") : tr("Marcar"));
    }
    const auto x = axis(true), y = axis(false);
    const QString hints[] = {
        tr("<b>Passo 1 de 5.</b> Ache no PDF o gráfico da tensão direta × corrente (forward voltage × forward current). "
           "Clique no <b>eixo X</b>, em cima de um valor escrito (de preferência o primeiro)."),
        tr("<b>Passo 2 de 5.</b> Clique em <b>outro valor do eixo X</b>, o mais longe possível do primeiro."),
        tr("<b>Passo 3 de 5.</b> Clique no <b>eixo Y</b>, em cima de um valor escrito."),
        tr("<b>Passo 4 de 5.</b> Clique em <b>outro valor do eixo Y</b>, bem longe do primeiro."),
        tr("<b>Passo 5 de 5.</b> Clique em cima da curva, em pelo menos 3 pontos: 2 de corrente baixa e 1 de corrente alta. "
           "Arraste uma marca para acertar; botão direito apaga.")};
    QString hint = hints[step_];
    if (path_.isEmpty()) hint = tr("Primeiro abra o PDF do datasheet.");
    if (step_ == Points && (!x.valid() || !y.valid())) {
        const bool zeroLog = (x.log && (x.value1 <= 0 || x.value2 <= 0)) || (y.log && (y.value1 <= 0 || y.value2 <= 0));
        hint = zeroLog ? tr("<b>Eixo em escala log não tem zero nem negativo.</b> Corrija o valor, ou desmarque \"escala log\".")
                       : tr("<b>Falta acertar os eixos:</b> confira se os quatro valores estão escritos e se os dois de cada eixo são diferentes.");
    }
    stepLabel_->setText(hint);

    // Points and the live fit.
    const auto pts = points();
    std::vector<modelgen::DiodePoint> dp;
    for (const auto& [i, v] : pts) dp.emplace_back(i, v, graphSource().toStdString());
    fit_ = {};
    if (dp.size() >= 3) fit_ = modelgen::fitDiode(dp, temperature_->value());
    points_->setRowCount(0);
    for (std::size_t k = 0; k < pts.size(); ++k) {
        const int r = points_->rowCount();
        points_->insertRow(r);
        QString err;
        if (fit_.ok)
            for (std::size_t j = 0; j < fit_.points.size(); ++j)
                if (fit_.points[j].current == pts[k].first && fit_.points[j].voltage == pts[k].second)
                    err = QStringLiteral("%1 mV").arg(shortNumber(std::round(fit_.error[j] * 1e4) / 10));
        const QString cells[] = {QStringLiteral("P%1").arg(k + 1), UiText::format(pts[k].first, "A", 3), UiText::format(pts[k].second, "V", 3), err};
        for (int c = 0; c < 4; ++c) points_->setItem(r, c, new QTableWidgetItem(cells[c]));
    }
    QPolygonF curve;
    if (fit_.ok) {
        fitLabel_->setText(tr("Modelo com estes pontos: <b>Is = %1, N = %2, Rs = %3</b>. A linha verde sobre o gráfico é o modelo: "
                              "ela tem de cobrir a curva do datasheet.")
                               .arg(UiText::format(fit_.is, "A", 3), shortNumber(fit_.n), UiText::format(fit_.rs, "\xCE\xA9", 3)));
        const double unit = currentUnit_->currentData().toDouble();
        const double vt = modelgen::thermalVoltage(temperature_->value());
        const bool voltageOnX = xIs_->currentIndex() == 0;
        const double lo = std::log10(fit_.minCurrent), hi = std::log10(fit_.maxCurrent);
        for (int k = 0; here && k <= 120; ++k) {
            const double i = std::pow(10.0, lo + (hi - lo) * k / 120.0);
            const double v = fit_.n * vt * std::log(i / fit_.is + 1) + i * fit_.rs;
            curve << (voltageOnX ? QPointF(x.pixelAt(v), y.pixelAt(i / unit)) : QPointF(x.pixelAt(i / unit), y.pixelAt(v)));
        }
    } else if (!fit_.problem.empty()) {
        fitLabel_->setText(themedCss(QStringLiteral("<span style='color:#f2c46d'>%1</span>")).arg(QString::fromStdString(fit_.problem).toHtmlEscaped()));
    } else {
        fitLabel_->setText(tr("Com 3 pontos ou mais, o app desenha o modelo por cima do gráfico para você comparar."));
    }
    view_->setCurve(curve);
    updateNotes();
}

// ---------------------------------------------------------------------------
// Result

bool DatasheetDialog::wantsNewVariant() const { return purpose_ == Purpose::Variant && newVariant_->isChecked(); }
QString DatasheetDialog::partNumber() const { return part_->currentText().trimmed(); }

QString DatasheetDialog::sourceText(int page) const {
    return tr("%1, pág. %2").arg(QFileInfo(path_).fileName()).arg(page);
}

QString DatasheetDialog::graphSource() const {
    QString s = sourceText(graphPage_ ? graphPage_ : view_->page());
    const QString who = (maker_->text().trimmed() + QLatin1Char(' ') + partNumber()).trimmed();
    return who.isEmpty() ? s : who + QStringLiteral(", ") + s;
}

void DatasheetDialog::applyTo(library::Variant& v) const {
    if (path_.isEmpty()) return;
    auto text = [](const QLineEdit* e) { return e->text().trimmed().toStdString(); };
    if (!text(maker_).empty()) v.manufacturer = text(maker_);
    if (!text(revision_).empty()) v.datasheetRevision = text(revision_);
    if (!partNumber().isEmpty()) v.partNumber = partNumber().toStdString();
    v.datasheet = path_.toStdString();

    auto set = [&](const std::string& key, double value) {
        auto it = std::find_if(v.parameters.begin(), v.parameters.end(), [&](const auto& p) { return p.first == key; });
        if (it != v.parameters.end()) it->second = value;
        else v.parameters.emplace_back(key, value);
        v.notInformed.erase(std::remove(v.notInformed.begin(), v.notInformed.end(), key), v.notInformed.end());
    };
    // SPICE writes the threshold of a PMOS and of every depletion JFET as negative.
    const bool negativeVth = base_ == "pmos" || base_ == "njf" || base_ == "pjf";
    auto signedVth = [&](double x) { return negativeVth ? -std::fabs(x) : x; };

    std::optional<double> vth;
    const modelgen::Suggestion* rds = nullptr;
    std::optional<double> rdsValue;
    for (int r = 0; r < values_->rowCount(); ++r) {
        if (!ticked(r)) continue;
        const auto& s = found_[std::size_t(values_->item(r, Name)->data(Qt::UserRole).toInt())];
        const auto value = cellValue(r);
        if (isLimit(s.key)) {
            if (value) v.limits[s.key] = std::fabs(*value);
            continue;
        }
        if (s.key == "rdson") {
            rds = &s;
            rdsValue = value;
            continue;
        }
        const std::string key = modelKey(s.key);
        if (key.empty() || !baseHas(base_, key)) continue;
        library::ParamDetail d;
        d.min = s.min;
        d.max = s.max;
        d.condition = s.condition;
        d.source = sourceText(s.page).toStdString();
        if (s.key == "vth") {
            if (d.min) d.min = signedVth(*d.min);
            if (d.max) d.max = signedVth(*d.max);
            if (d.min && d.max && *d.min > *d.max) std::swap(d.min, d.max);
        }
        if (s.key == "trr") d.source += tr(" (Tt estimado igual ao trr)").toStdString();
        if (value) {
            const double x = s.key == "vth" ? signedVth(*value) : std::fabs(*value);
            set(key, x);
            if (s.key == "vth") vth = std::fabs(*value);
        }
        v.details[key] = d;
    }
    // Triode region of the level 1 model: 1/RDS(on) = Kp·(VGS − Vth), with W = L.
    if (rds && rdsValue && *rdsValue > 0 && rds->atVoltage) {
        if (!vth)
            if (const auto known = v.parameter("vto")) vth = std::fabs(*known);
        if (vth && *rds->atVoltage > *vth) {
            set("kp", 1.0 / (*rdsValue * (*rds->atVoltage - *vth)));
            v.details["kp"] = {std::nullopt, std::nullopt, rds->condition,
                               tr("estimado do RDS(on), %1").arg(sourceText(rds->page)).toStdString()};
        }
    }
}

library::ComponentDef DatasheetDialog::makeComponent(const QString& name) const {
    library::ComponentDef d;
    d.name = name.toStdString();
    d.base = base_;
    d.category = "Meus componentes";
    d.description = tr("Feito a partir do datasheet %1.").arg(QFileInfo(path_).fileName()).toStdString();
    d.levels = {"basico", "intermediario"};
    d.origin.type = "usuario";
    library::Variant v;
    v.id = "padrao";
    v.isDefault = true;
    applyTo(v);
    if (isDiodeBase() && fit_.ok) {
        const std::string cond = std::to_string(temperature_->value()) + " °C";
        const std::string from = "gerado da curva Vf × If, " + graphSource().toStdString();
        for (const auto& [key, value] : {std::pair<std::string, double>{"is", fit_.is}, {"n", fit_.n}, {"rs", fit_.rs}}) {
            v.parameters.emplace_back(key, value);
            v.details[key] = {std::nullopt, std::nullopt, cond, from};
        }
    }
    // What this screen looks for and did not get stays "não informado".
    for (const char* key : {"is", "n", "rs", "cjo", "tt", "bf", "vto", "kp"}) {
        const std::string k = key;
        if ((k == "is" || k == "n" || k == "rs") && !isDiodeBase()) continue;
        if (baseHas(base_, k) && !v.parameter(k)) v.notInformed.push_back(k);
    }
    d.variants = {v};
    return d;
}

bool DatasheetDialog::saveComponent() {
    if (!libs_) return false;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Salvar na Minha biblioteca"),
                                               tr("Nome do componente (é como ele vai aparecer na lista):"), QLineEdit::Normal,
                                               partNumber().isEmpty() ? QFileInfo(path_).completeBaseName() : partNumber(), &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) return false;
    std::string err;
    if (!libs_->saveToUserLibrary(makeComponent(name), &err)) {
        valuesNote_->setText(tr("Não consegui salvar: %1").arg(QString::fromStdString(err)));
        return false;
    }
    emit librarySaved();
    return true;
}

void DatasheetDialog::accepted() {
    // A number that cannot be read would be dropped silently: stop there.
    for (int r = 0; r < values_->rowCount(); ++r)
        if (ticked(r) && !values_->item(r, Value)->text().trimmed().isEmpty() && !cellValue(r)) {
            tabs_->setCurrentIndex(0);
            values_->setCurrentCell(r, Value);
            valuesNote_->setText(tr("Corrija o valor marcado em vermelho (exemplos: 4p  0,2  100) ou desmarque a linha."));
            return;
        }
    if (purpose_ == Purpose::NewComponent && !saveComponent()) return;
    accept();
}

} // namespace simc::ui

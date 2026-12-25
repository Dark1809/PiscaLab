// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "ImportDialog.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "SymbolPainter.h"
#include "UiText.h"

#include "simc/core/ComponentFactory.h"
#include "simc/core/Semiconductors.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace simc::ui {

namespace {
const char* kKinds[][2] = {{"diode", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "Diodo")},
                           {"zener", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "Diodo zener")},
                           {"schottky", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "Diodo Schottky")},
                           {"led", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "LED")},
                           {"npn", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "Transistor NPN")},
                           {"pnp", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "Transistor PNP")},
                           {"nmos", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "MOSFET canal N")},
                           {"pmos", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "MOSFET canal P")},
                           {"njf", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "JFET canal N")},
                           {"pjf", QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "JFET canal P")}};

// Matching .model type for each kind (a .model of another type is refused).
std::string modelTypeFor(const std::string& base) {
    if (base == "diode" || base == "zener" || base == "schottky" || base == "led") return "D";
    if (base == "npn") return "NPN";
    if (base == "pnp") return "PNP";
    if (base == "nmos") return "NMOS";
    if (base == "pmos") return "PMOS";
    if (base == "njf") return "NJF";
    if (base == "pjf") return "PJF";
    return {};
}

QString pinFunction(const std::string& pin) {
    if (pin == "A") return QObject::tr("anodo");
    if (pin == "K") return QObject::tr("catodo");
    if (pin == "B") return QObject::tr("base");
    if (pin == "C") return QObject::tr("coletor");
    if (pin == "E") return QObject::tr("emissor");
    if (pin == "G") return QObject::tr("gate");
    if (pin == "D") return QObject::tr("dreno");
    if (pin == "S") return QObject::tr("fonte (source)");
    return {};
}

// Node order SPICE uses for a .model element line, by kind.
std::vector<std::string> spiceNodeNames(const std::string& base) {
    if (modelTypeFor(base) == "D") return {QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "anodo"), QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "catodo")};
    if (base == "npn" || base == "pnp") return {QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "coletor"), QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "base"), QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "emissor")};
    return {QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "dreno"), QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "gate"), QT_TRANSLATE_NOOP("simc::ui::ImportDialog", "fonte")};
}

constexpr const char* kFreeLicenses[] = {"CC0-1.0", "CC-BY-SA-4.0"};
} // namespace

// The symbol with its pin names, as in the editor.
class SymbolPreview : public QWidget {
public:
    explicit SymbolPreview(QWidget* parent = nullptr) : QWidget(parent) { setFixedHeight(96); }
    void setKind(const std::string& k) {
        kind_ = k;
        part_ = ComponentFactory::create(k, "X");
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (!part_) return;
        p.translate(width() / 2.0, height() / 2.0);
        p.setPen(QPen(themed(0x8fb8ff), 2));
        SymbolPainter::draw(p, kind_, 16.0, part_.get());
    }

private:
    std::string kind_;
    std::unique_ptr<Component> part_;
};

ImportDialog::ImportDialog(library::LibraryManager* libs, QWidget* parent) : QDialog(parent), libs_(libs) {
    setWindowTitle(tr("Importar modelo de componente"));

    // --- 1 · file
    auto* fileBox = new QGroupBox(tr("1 · Arquivo"));
    auto* fv = new QVBoxLayout(fileBox);
    auto* fileRow = new QHBoxLayout;
    file_ = new QLabel(tr("Nenhum arquivo escolhido"));
    file_->setStyleSheet(QStringLiteral("font-family: monospace;"));
    file_->setWordWrap(true);
    auto* pick = new QPushButton(tr("Escolher arquivo…"));
    pick->setToolTip(tr("O arquivo .lib, .model, .cir ou .txt que o fabricante oferece no site dele."));
    fileRow->addWidget(file_, 1);
    fileRow->addWidget(pick);
    fv->addLayout(fileRow);
    found_ = new QLabel;
    found_->setObjectName("help");
    fv->addWidget(found_);
    models_ = new QListWidget;
    models_->setMaximumHeight(110);
    fv->addWidget(models_);
    fv->addWidget(new QLabel(tr("Prévia do modelo escolhido")));
    preview_ = new QPlainTextEdit;
    preview_->setReadOnly(true);
    preview_->setStyleSheet(QStringLiteral("font-family: monospace; font-size: 11px;"));
    fv->addWidget(preview_, 1);
    checks_ = new QLabel;
    checks_->setTextFormat(Qt::RichText);
    checks_->setWordWrap(true);
    fv->addWidget(checks_);

    // --- 2 · pins
    auto* pinBox = new QGroupBox(tr("2 · Ligar os pinos"));
    auto* pv = new QVBoxLayout(pinBox);
    auto* kindRow = new QHBoxLayout;
    kindRow->addWidget(new QLabel(tr("Tipo do componente")));
    kind_ = new QComboBox;
    for (const auto& k : kKinds) kind_->addItem(tr(k[1]), QString::fromLatin1(k[0]));
    kind_->setToolTip(tr("Que peça é: escolhe o símbolo e os pinos."));
    kindRow->addWidget(kind_, 1);
    pv->addLayout(kindRow);
    symbol_ = new SymbolPreview;
    pv->addWidget(symbol_);
    pins_ = new QTableWidget(0, 3);
    pins_->setHorizontalHeaderLabels({tr("Pino do símbolo"), tr("Função"), tr("Nó do modelo")});
    pins_->verticalHeader()->hide();
    pins_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    pins_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pins_->setSelectionMode(QAbstractItemView::NoSelection);
    pins_->setMaximumHeight(130);
    pv->addWidget(pins_);
    pinNote_ = new QLabel;
    pinNote_->setWordWrap(true);
    pinNote_->setTextFormat(Qt::RichText);
    pinNote_->setStyleSheet(themedCss(QStringLiteral("QLabel { border: 1px solid #6b5521; border-radius: 8px; background: #2a2210; "
                                           "color: #f2c46d; padding: 8px; }")));
    pv->addWidget(pinNote_);
    polarity_ = new QLabel;
    polarity_->setWordWrap(true);
    polarity_->setTextFormat(Qt::RichText);
    pv->addWidget(polarity_);
    auto* rerun = new QPushButton(tr("Rodar o teste de novo"));
    pv->addWidget(rerun, 0, Qt::AlignLeft);
    pv->addStretch(1);

    // --- 3 · source and licence
    auto* srcBox = new QGroupBox(tr("3 · Fonte e licença"));
    auto* sv = new QFormLayout(srcBox);
    sv->setRowWrapPolicy(QFormLayout::WrapAllRows);
    maker_ = new QLineEdit;
    name_ = new QLineEdit;
    url_ = new QLineEdit;
    url_->setPlaceholderText(tr("de onde você baixou (opcional)"));
    sv->addRow(tr("Fabricante"), maker_);
    sv->addRow(tr("Componente"), name_);
    sv->addRow(tr("Link de origem"), url_);
    license_ = new QComboBox;
    license_->addItem(tr("Termos do fabricante (não redistribuir)"), QStringLiteral("fabricante"));
    license_->addItem(tr("Não sei"), QStringLiteral("desconhecida"));
    license_->addItem(tr("Livre: CC0"), QStringLiteral("CC0-1.0"));
    license_->addItem(tr("Livre: CC-BY-SA 4.0"), QStringLiteral("CC-BY-SA-4.0"));
    sv->addRow(tr("Licença do modelo"), license_);
    auto* where = new QLabel(tr("Minha biblioteca"));
    sv->addRow(tr("Salvar em"), where);
    localOnly_ = new QCheckBox(tr("Manter só no meu computador"));
    localOnly_->setChecked(true);
    sv->addRow(localOnly_);
    licenseInfo_ = new QLabel;
    licenseInfo_->setObjectName("infoBox");
    licenseInfo_->setWordWrap(true);
    sv->addRow(licenseInfo_);

    auto* panels = new QHBoxLayout;
    panels->addWidget(fileBox, 1);
    panels->addWidget(pinBox, 1);
    panels->addWidget(srcBox, 1);

    auto* bottom = new QHBoxLayout;
    auto* hint = new QLabel(tr("O modelo importado aparece na biblioteca com a etiqueta \"do fabricante\" "
                               "e é usado no nível de precisão Avançado."));
    hint->setObjectName("help");
    hint->setWordWrap(true);
    bottom->addWidget(hint, 1);
    auto* buttons = new QDialogButtonBox;
    buttons->addButton(tr("Cancelar"), QDialogButtonBox::RejectRole);
    importButton_ = buttons->addButton(tr("Importar modelo"), QDialogButtonBox::ActionRole);
    importButton_->setEnabled(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(importButton_, &QPushButton::clicked, this, [this] {
        QString err;
        if (importNow(&err)) accept();
        else polarity_->setText(themedCss(QStringLiteral("<span style='color:#f5a623'>%1</span>")).arg(err.toHtmlEscaped()));
    });
    bottom->addWidget(buttons);

    auto* root = new QVBoxLayout(this);
    root->addLayout(panels, 1);
    root->addLayout(bottom);

    connect(pick, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, tr("Escolher o arquivo do modelo"), QString(),
                                                       tr("Modelos SPICE (*.lib *.mod *.model *.cir *.sub *.subckt *.txt *.sp *.spi);;"
                                                          "Todos os arquivos (*)"));
        if (!p.isEmpty()) openFile(p);
    });
    connect(models_, &QListWidget::currentRowChanged, this, [this](int r) {
        if (!filling_) selectModel(r);
    });
    connect(kind_, &QComboBox::activated, this, [this](int i) { setBase(kind_->itemData(i).toString().toStdString()); });
    connect(rerun, &QPushButton::clicked, this, &ImportDialog::runTest);
    connect(license_, &QComboBox::activated, this, &ImportDialog::refreshLicense);
    refreshLicense();
    setBase("diode");

    resizeToScreen(this, {1300, 700});
}

bool ImportDialog::openFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        found_->setText(tr("Não consegui abrir o arquivo."));
        return false;
    }
    const QByteArray bytes = f.readAll();
    path_ = path;
    text_ = bytes.toStdString();
    scan_ = importer::scanSpice(text_);
    file_->setText(QFileInfo(path).fileName());
    file_->setToolTip(path);
    filling_ = true;
    models_->clear();
    for (const auto& m : scan_.models) {
        const bool sub = m.kind == importer::FoundModel::Kind::Subckt;
        models_->addItem(sub ? tr("%1   .SUBCKT · %n pino(s)", nullptr, int(m.nodes.size())).arg(QString::fromStdString(m.name))
                             : tr("%1   .MODEL %2").arg(QString::fromStdString(m.name), QString::fromStdString(m.type)));
    }
    filling_ = false;
    found_->setText(scan_.models.empty() ? tr("Nenhum .model nem .subckt neste arquivo.")
                                         : tr("Formato SPICE · %n modelo(s) encontrado(s)", nullptr, int(scan_.models.size())));
    if (url_->text().isEmpty()) url_->setText(QString());
    if (!scan_.models.empty()) {
        models_->setCurrentRow(0);
        selectModel(0);
    } else refreshModel();
    return !scan_.models.empty();
}

void ImportDialog::selectModel(int index) {
    if (index < 0 || index >= int(scan_.models.size())) return;
    model_ = index;
    const auto& m = scan_.models[std::size_t(index)];
    if (models_->currentRow() != index) {
        filling_ = true;
        models_->setCurrentRow(index);
        filling_ = false;
    }
    if (name_->text().isEmpty() || std::any_of(scan_.models.begin(), scan_.models.end(), [&](const auto& x) {
            return name_->text() == QString::fromStdString(x.name);
        }))
        name_->setText(QString::fromStdString(m.name));
    const std::string suggested = importer::suggestedBase(m);
    if (!suggested.empty() && modelTypeFor(base_) != modelTypeFor(suggested)) setBase(suggested);
    else {
        refreshModel();
        refreshPins();
    }
}

void ImportDialog::setBase(const std::string& kindId) {
    base_ = kindId;
    for (int i = 0; i < kind_->count(); ++i)
        if (kind_->itemData(i).toString().toStdString() == kindId) kind_->setCurrentIndex(i);
    symbol_->setKind(kindId);
    refreshModel();
    refreshPins();
}

void ImportDialog::refreshModel() {
    // What goes into the netlist: the block and the models it uses.
    QStringList lines;
    if (model_ >= 0) lines = QString::fromStdString(importer::modelText(scan_, model_)).split(QLatin1Char('\n'));
    if (lines.size() > 40) lines = lines.mid(0, 40) << tr("… (mais %1 linhas)").arg(lines.size() - 40);
    preview_->setPlainText(lines.join(QLatin1Char('\n')));
}

std::vector<int> ImportDialog::nodeOrder() const {
    // pins_ column 2 holds a combo per symbol pin with the model node index.
    const auto proto = ComponentFactory::create(base_, "X");
    const int n = proto ? proto->pinCount() : 0;
    std::vector<int> order(std::size_t(n), -1);
    for (int r = 0; r < pins_->rowCount() && r < n; ++r)
        if (auto* cb = qobject_cast<QComboBox*>(pins_->cellWidget(r, 2)))
            if (cb->currentIndex() >= 0 && cb->currentIndex() < n) order[std::size_t(cb->currentIndex())] = r;
    return order;
}

void ImportDialog::setNode(int symbolPin, int node) {
    if (auto* cb = qobject_cast<QComboBox*>(pins_->cellWidget(symbolPin, 2))) {
        cb->setCurrentIndex(node);
        runTest();
    }
}

void ImportDialog::refreshPins() {
    const auto proto = ComponentFactory::create(base_, "X");
    pins_->setRowCount(0);
    pinNote_->hide();
    if (!proto) return;
    const importer::FoundModel* m = model_ >= 0 ? &scan_.models[std::size_t(model_)] : nullptr;
    const bool sub = m && m->kind == importer::FoundModel::Kind::Subckt;
    QStringList nodes;
    if (sub)
        for (std::size_t i = 0; i < m->nodes.size(); ++i)
            nodes << tr("%1 (nó %2)").arg(QString::fromStdString(m->nodes[i])).arg(i + 1);
    else
        for (const auto& n : spiceNodeNames(base_)) nodes << tr(n.c_str());
    // Default: the SPICE order of the kind (symbol pins in model order).
    const auto& order = proto->modelPinOrder();
    for (int i = 0; i < proto->pinCount(); ++i) {
        pins_->insertRow(i);
        const auto& pin = proto->pins()[std::size_t(i)];
        pins_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(pin.name)));
        pins_->setItem(i, 1, new QTableWidgetItem(pinFunction(pin.name)));
        auto* cb = new QComboBox;
        cb->addItems(nodes);
        int node = i;
        for (std::size_t k = 0; k < order.size(); ++k)
            if (order[k] == i) node = int(k);
        cb->setCurrentIndex(std::min(node, int(nodes.size()) - 1));
        cb->setEnabled(sub); // a .model has the fixed SPICE order
        connect(cb, &QComboBox::activated, this, &ImportDialog::runTest);
        pins_->setCellWidget(i, 2, cb);
    }
    QStringList notes;
    if (sub && int(m->nodes.size()) != proto->pinCount())
        notes << tr("<b>Atenção.</b> O modelo tem %1 nós e o símbolo tem %2 pinos. Escolha outro tipo de componente "
                    "ou outro modelo do arquivo.").arg(m->nodes.size()).arg(proto->pinCount());
    if (m && !sub && modelTypeFor(base_) != m->type)
        notes << tr("<b>Atenção.</b> Este .model é do tipo %1 e não serve para %2.")
                     .arg(QString::fromStdString(m->type), kind_->currentText());
    if (sub && !scan_.pinNotes.empty())
        notes << tr("<b>Atenção.</b> O próprio arquivo fala da ordem dos pinos: <i>%1</i> O app liga pelos nós do modelo, "
                    "não pelo número do pino físico: confira a tabela acima.")
                     .arg(QString::fromStdString(scan_.pinNotes.front()).toHtmlEscaped());
    if (!notes.isEmpty()) {
        pinNote_->setText(notes.join(QStringLiteral("<br>")));
        pinNote_->show();
    }
    runTest();
}

library::ComponentDef ImportDialog::makeComponent() const {
    library::ComponentDef d;
    d.name = name_->text().trimmed().toStdString();
    if (d.name.empty() && model_ >= 0) d.name = scan_.models[std::size_t(model_)].name;
    d.base = base_;
    d.category = "Importados";
    d.description = tr("Modelo de %1 importado de %2.")
                        .arg(maker_->text().trimmed().isEmpty() ? tr("fabricante") : maker_->text().trimmed(),
                             QFileInfo(path_).fileName())
                        .toStdString();
    d.levels = {"basico", "avancado"};
    d.origin.type = "fabricante";
    d.origin.manufacturer = maker_->text().trimmed().toStdString();
    d.origin.url = url_->text().trimmed().toStdString();
    d.origin.license = license_->currentText().toStdString();
    const QString lic = license_->currentData().toString();
    if (std::any_of(std::begin(kFreeLicenses), std::end(kFreeLicenses), [&](const char* l) { return lic == QLatin1String(l); }))
        d.license = lic.toStdString();
    if (model_ >= 0) {
        const auto& m = scan_.models[std::size_t(model_)];
        d.modelFile = "modelo.cir";
        d.modelName = m.name;
        d.modelSubckt = m.kind == importer::FoundModel::Kind::Subckt;
        d.modelText = importer::modelText(scan_, model_);
    }
    library::Variant v;
    v.id = "padrao";
    v.isDefault = true;
    v.manufacturer = d.origin.manufacturer;
    v.partNumber = d.name;
    v.datasheet = d.origin.url;
    const auto proto = ComponentFactory::create(base_, "X");
    const auto order = nodeOrder();
    if (proto && std::none_of(order.begin(), order.end(), [](int s) { return s < 0; }))
        for (std::size_t node = 0; node < order.size(); ++node)
            v.pinMap[proto->pins()[std::size_t(order[node])].name] = std::to_string(node + 1);
    d.variants = {v};
    return d;
}

void ImportDialog::runTest() {
    test_ = {};
    QStringList checks;
    auto mark = [](bool ok, const QString& text) {
        return QStringLiteral("<span style='color:%1'>%2</span> %3")
            .arg(themedCss(ok ? QStringLiteral("#6fdc9a") : QStringLiteral("#f5a623")), ok ? QStringLiteral("✓") : QStringLiteral("✗"), text);
    };
    const importer::FoundModel* m = model_ >= 0 ? &scan_.models[std::size_t(model_)] : nullptr;
    const auto proto = ComponentFactory::create(base_, "X");
    bool usable = m && proto && !scan_.encrypted;
    if (m && m->kind == importer::FoundModel::Kind::Subckt && proto && int(m->nodes.size()) != proto->pinCount()) usable = false;
    if (m && m->kind == importer::FoundModel::Kind::Model && modelTypeFor(base_) != m->type) usable = false;
    const auto order = nodeOrder();
    if (std::any_of(order.begin(), order.end(), [](int s) { return s < 0; })) usable = false;

    if (usable) {
        auto part = library::instantiate(makeComponent(), "", "DUT");
        if (part) test_ = importer::polarityTest(*part);
    }
    if (m) {
        checks << mark(test_.ran || !usable ? test_.ran : false,
                       test_.ran ? tr("O ngspice entende a sintaxe")
                                 : (usable ? tr("O ngspice não entendeu: %1").arg(QString::fromStdString(test_.error).toHtmlEscaped())
                                           : tr("Sintaxe ainda não testada")));
        if (m->kind == importer::FoundModel::Kind::Subckt)
            checks << mark(true, tr("%n pino(s) encontrado(s)", nullptr, int(m->nodes.size())));
        checks << mark(!scan_.encrypted, scan_.encrypted ? tr("Está criptografado: o ngspice não consegue usar") : tr("Não está criptografado"));
        checks << mark(scan_.includes.empty(), scan_.includes.empty()
                                                   ? tr("Não depende de outros arquivos (.include)")
                                                   : tr("Depende de outro arquivo: %1").arg(QString::fromStdString(scan_.includes.front()).toHtmlEscaped()));
    }
    checks_->setText(checks.join(QStringLiteral("<br>")));

    QString pol;
    const QString pinA = base_ == "npn" || base_ == "pnp" ? tr("na base") : tr("no pino A");
    if (!m) pol.clear();
    else if (!test_.supported)
        pol = tr("<b>Teste de polaridade.</b> Ainda não há teste automático para este tipo. Confira a tabela dos pinos com o datasheet.");
    else if (!test_.ran)
        pol = tr("<b>Teste de polaridade.</b> Não deu para rodar o teste. Veja os avisos do arquivo.");
    else if (test_.ok)
        pol = tr("<b>Teste de polaridade.</b> Com +1 V %1, a peça conduz (%2). A ligação está certa.")
                  .arg(pinA, UiText::format(test_.forward, "A", 3));
    else if (test_.reversed)
        pol = tr("<b>Teste de polaridade.</b> A peça conduz ao contrário: os pinos estão trocados. "
                 "Troque os nós do modelo na tabela acima.");
    else
        pol = tr("<b>Teste de polaridade.</b> A peça não conduziu em nenhum sentido (%1 e %2). Confira os pinos e o tipo.")
                  .arg(UiText::format(test_.forward, "A", 3), UiText::format(test_.reverse, "A", 3));
    const bool good = test_.ran && test_.ok;
    const bool warn = !good && !(m && !test_.supported && usable);
    polarity_->setStyleSheet(themedCss(good   ? QStringLiteral("QLabel { border: 1px solid #2c6b45; border-radius: 8px; background: #12261b; color: #6fdc9a; padding: 8px; }")
                             : warn ? QStringLiteral("QLabel { border: 1px solid #8a3434; border-radius: 8px; background: #2a1414; color: #ff8a8a; padding: 8px; }")
                                    : QStringLiteral("QLabel { border: 1px solid #34508a; border-radius: 8px; background: #142039; color: #8fb8ff; padding: 8px; }")));
    polarity_->setText(pol);
    polarity_->setVisible(!pol.isEmpty());
    // Importing is allowed even with a warning (warnings never block), but
    // not without a usable model.
    importButton_->setEnabled(usable);
    importButton_->setToolTip(test_.reversed ? tr("Ainda dá para importar, mas o teste diz que os pinos estão trocados.") : QString());
}

void ImportDialog::refreshLicense() {
    const QString lic = license_->currentData().toString();
    const bool free = std::any_of(std::begin(kFreeLicenses), std::end(kFreeLicenses), [&](const char* l) { return lic == QLatin1String(l); });
    if (!free) {
        localOnly_->setChecked(true);
        localOnly_->setEnabled(false);
    } else localOnly_->setEnabled(true);
    licenseInfo_->setText(free ? tr("Com essa licença o modelo pode ser compartilhado. Ele fica na Minha biblioteca; para "
                                    "enviar à comunidade, exporte a biblioteca em .zip (Bibliotecas → Exportar).")
                               : tr("Com essa licença, o arquivo fica só na pasta da Minha biblioteca, no seu computador. "
                                    "Ele não entra no pacote do app nem no repositório. Não compartilhe o .zip com este modelo."));
}

bool ImportDialog::importNow(QString* error) {
    if (!libs_ || model_ < 0) {
        if (error) *error = tr("Escolha um arquivo e um modelo primeiro.");
        return false;
    }
    library::ComponentDef def = makeComponent();
    if (def.name.empty()) {
        if (error) *error = tr("Dê um nome ao componente.");
        return false;
    }
    std::string err;
    if (!libs_->saveToUserLibrary(def, &err)) {
        if (error) *error = tr("Não consegui salvar: %1").arg(QString::fromStdString(err));
        return false;
    }
    emit imported(QString::fromStdString(library::makeId(def.name)));
    return true;
}

} // namespace simc::ui

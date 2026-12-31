// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "FootprintDialog.h"

#include "BoardExport.h"
#include "BoardText.h"
#include "FootprintView.h"
#include "Language.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "simc/pcb/KicadFootprint.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace simc::ui {

using namespace pcb;

namespace {

enum Column { kNumber, kX, kY, kWidth, kHeight, kHole, kForm };

QString measure(Coord um) { return QString::number(um / 1000.0, 'f', 3).remove(QRegularExpression("0{1,2}$")).replace(QLatin1Char('.'), Language::decimalPoint()); }

} // namespace

FootprintDialog::FootprintDialog(const QString& part, int pins, const Footprint& current, QWidget* parent)
    : QDialog(parent), current_(current), pins_(pins) {
    setWindowTitle(tr("Encapsulamento de %1").arg(part));
    auto* page = new QVBoxLayout(this);
    auto* columns = new QHBoxLayout;
    page->addLayout(columns, 1);

    // Left: the measures.
    auto* left = new QVBoxLayout;
    columns->addLayout(left);
    form_ = new QFormLayout;
    form_->setLabelAlignment(Qt::AlignLeft);
    left->addLayout(form_);
    name_ = new QLineEdit;
    name_->setObjectName("footprintName");
    name_->setPlaceholderText(tr("ex.: Relé SRD-05VDC"));
    form_->addRow(tr("Nome"), name_);
    type_ = new QComboBox;
    type_->setObjectName("footprintType");
    type_->addItems({tr("Duas fileiras com furos (DIP, módulo)"), tr("Uma fileira com furos (2 ou mais pernas)"), tr("SMD, duas fileiras (SOIC, SOT)"),
                     tr("SMD, quatro lados (QFP, QFN)"), tr("Livre: cada pad na tabela")});
    form_->addRow(tr("Formato"), type_);
    count_ = new QSpinBox;
    count_->setObjectName("footprintPins");
    count_->setRange(1, 400);
    count_->setKeyboardTracking(false);
    form_->addRow(tr("Número de pinos"), count_);
    auto box = [&](const char* object, const QString& title, const QString& help, double least = 0.05) {
        auto* b = new QDoubleSpinBox;
        b->setObjectName(QLatin1String(object));
        b->setDecimals(3);
        b->setRange(least, 200);
        b->setSingleStep(0.1);
        b->setSuffix(QStringLiteral(" mm"));
        b->setButtonSymbols(QAbstractSpinBox::NoButtons);
        b->setKeyboardTracking(false);
        b->setToolTip(help);
        auto* l = new QLabel(title);
        l->setToolTip(help);
        form_->addRow(l, b);
        connect(b, &QDoubleSpinBox::valueChanged, this, &FootprintDialog::planChanged);
        return b;
    };
    pitch_ = box("footprintPitch", tr("Entre uma perna e outra (e)"), tr("Do meio de uma perna ao meio da próxima. No datasheet: \"pitch\" ou \"e\"."));
    span_ = box("footprintSpan", tr("Entre as fileiras (E)"),
                tr("Com furos: do meio de uma fileira ao meio da outra. SMD: de ponta a ponta das pernas, contando as pernas (\"E\" ou \"HE\")."));
    lead_ = box("footprintLead", tr("Grossura da perna (b)"), tr("Diâmetro do fio, ou o lado mais largo da perna. Use o máximo do datasheet. O furo sai com folga."));
    foot_ = box("footprintFoot", tr("Ponta que apoia na placa (L)"), tr("Quanto da perna encosta na placa. No datasheet: \"L\"."));
    bodyWidth_ = box("footprintBodyWidth", tr("Corpo, na horizontal"), tr("Largura do corpo da peça, sem as pernas, como aparece no desenho ao lado."));
    bodyHeight_ = box("footprintBodyHeight", tr("Corpo, na vertical"), tr("Altura do corpo da peça, sem as pernas, como aparece no desenho ao lado."));
    thermalWidth_ = box("footprintThermalWidth", tr("Metal embaixo, horizontal"), tr("Chapa de metal embaixo do chip, para o calor. 0 = não tem."), 0);
    thermalHeight_ = box("footprintThermalHeight", tr("Metal embaixo, vertical"), tr("Chapa de metal embaixo do chip, para o calor. 0 = não tem."), 0);
    computed_ = new QLabel;
    computed_->setObjectName("help");
    computed_->setWordWrap(true);
    left->addWidget(computed_);
    left->addStretch();
    auto button = [&](const QString& text, const QString& help, auto fn) {
        auto* b = new QPushButton(text);
        b->setToolTip(help);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, fn);
        return b;
    };
    left->addWidget(button(tr("Importar do KiCad (.kicad_mod)…"), tr("Muitos fabricantes e sites dão o encapsulamento nesse formato. O arquivo fica só no seu computador."),
                           [this] { importKicad(); }));
    left->addWidget(button(tr("Partir do que a peça usa agora"), tr("Carrega o encapsulamento atual para você ajustar os pads."), [this] {
        Footprint f = current_;
        if (f.name.empty()) f.name = tr("%1 (meu)").arg(BoardWords::footprint(f.id)).toStdString();
        edit(f, {});
    }));

    // Right: how it comes out.
    auto* right = new QVBoxLayout;
    columns->addLayout(right, 1);
    view_ = new FootprintView;
    right->addWidget(view_, 3);
    table_ = new QTableWidget(0, 7);
    table_->setObjectName("padTable");
    table_->setHorizontalHeaderLabels({tr("Pad"), tr("x"), tr("y"), tr("Largura"), tr("Altura"), tr("Furo"), tr("Forma")});
    table_->setToolTip(tr("Medidas em milímetros, a partir do meio da peça. Dê dois cliques para mudar. Furo 0 = SMD."));
    table_->verticalHeader()->hide();
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setMinimumHeight(130);
    right->addWidget(table_, 2);
    auto* padRow = new QHBoxLayout;
    padRow->addWidget(button(tr("Mais um pad"), tr("Copia o pad escolhido, ou o último."), &FootprintDialog::addPad));
    padRow->addWidget(button(tr("Tirar pad"), {}, &FootprintDialog::removePads));
    padRow->addStretch();
    right->addLayout(padRow);
    view_->clicked = [this](int i) { table_->selectRow(i); };
    connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
        const auto rows = table_->selectionModel()->selectedRows();
        view_->setChosen(rows.isEmpty() ? -1 : rows.first().row());
    });
    connect(table_, &QTableWidget::itemChanged, this, &FootprintDialog::tableChanged);

    notice_ = new QLabel;
    notice_->setObjectName("footprintNotice");
    warnings_ = new QLabel;
    warnings_->setObjectName("footprintWarnings");
    warnings_->setStyleSheet(themedCss("color: #f2c46d;"));
    for (QLabel* l : {notice_, warnings_}) {
        l->setWordWrap(true);
        page->addWidget(l);
    }
    auto* bottom = new QHBoxLayout;
    keep_ = new QCheckBox(tr("Guardar nos meus encapsulamentos"));
    keep_->setToolTip(tr("Fica na sua biblioteca, para usar em outras placas. Sem isso, ele vai só dentro deste projeto."));
    keep_->setChecked(true);
    bottom->addWidget(keep_);
    bottom->addStretch();
    bottom->addWidget(button(tr("Folha de teste (PDF)…"), tr("Imprime em tamanho real, para pôr a peça em cima do papel antes de fazer a placa."), [this] { saveTestSheet(); }));
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* use = buttons->addButton(tr("Usar nesta peça"), QDialogButtonBox::AcceptRole);
    use->setObjectName("primaryButton");
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    bottom->addWidget(buttons);
    page->addLayout(bottom);

    connect(type_, &QComboBox::currentIndexChanged, this, &FootprintDialog::typeChanged);
    connect(count_, &QSpinBox::valueChanged, this, &FootprintDialog::planChanged);
    connect(name_, &QLineEdit::textChanged, this, [this] { made_.name = footprint().name; });

    FootprintPlan first;
    first.pins = std::max(1, pins);
    if (pins < 4 || pins % 2) {
        first.kind = FootprintPlan::Kind::OneRow;
        first.bodyWidth = first.pins * 2.54;
        first.bodyHeight = 5;
    } else {
        first.bodyHeight = first.pins / 2 * 2.54;
    }
    setPlan(first);
    if (isOwnFootprint(current.id)) edit(current, {});
    resizeToScreen(this, {1000, 690});
}

Footprint FootprintDialog::footprint() const {
    Footprint f = made_;
    QString name = name_->text().simplified();
    name.replace(':', '-'); // KiCad: library:name
    f.name = (name.isEmpty() ? tr("Meu encapsulamento") : name).toStdString();
    return f;
}

bool FootprintDialog::keep() const { return keep_->isChecked(); }

FootprintDialog::Type FootprintDialog::type() const { return Type(type_->currentIndex()); }
void FootprintDialog::setType(Type t) { type_->setCurrentIndex(int(t)); }

FootprintPlan FootprintDialog::plan() const {
    FootprintPlan p;
    p.kind = type() == Type::HoleRow ? FootprintPlan::Kind::OneRow : type() == Type::SmdFourSides ? FootprintPlan::Kind::FourSides : FootprintPlan::Kind::TwoRows;
    p.surfaceMount = type() == Type::SmdRows || type() == Type::SmdFourSides;
    p.pins = count_->value();
    p.pitch = pitch_->value();
    p.span = span_->value();
    p.lead = lead_->value();
    p.foot = foot_->value();
    p.bodyWidth = bodyWidth_->value();
    p.bodyHeight = bodyHeight_->value();
    if (p.surfaceMount) p.thermalWidth = thermalWidth_->value(), p.thermalHeight = thermalHeight_->value();
    return p;
}

void FootprintDialog::setPlan(const FootprintPlan& p) {
    filling_ = true;
    using K = FootprintPlan::Kind;
    setType(p.kind == K::FourSides ? Type::SmdFourSides : p.surfaceMount ? Type::SmdRows : p.kind == K::OneRow ? Type::HoleRow : Type::DipRows);
    count_->setValue(p.pins);
    pitch_->setValue(p.pitch);
    span_->setValue(p.span);
    lead_->setValue(p.lead);
    foot_->setValue(p.foot);
    bodyWidth_->setValue(p.bodyWidth);
    bodyHeight_->setValue(p.bodyHeight);
    thermalWidth_->setValue(p.thermalWidth);
    thermalHeight_->setValue(p.thermalHeight);
    filling_ = false;
    smd_ = p.surfaceMount;
    typeChanged();
}

void FootprintDialog::typeChanged() {
    const Type t = type();
    const bool smd = t == Type::SmdRows || t == Type::SmdFourSides, free = t == Type::Free;
    form_->setRowVisible(count_, !free);
    form_->setRowVisible(pitch_, !free);
    form_->setRowVisible(lead_, !free);
    form_->setRowVisible(span_, !free && t != Type::HoleRow);
    form_->setRowVisible(foot_, smd);
    form_->setRowVisible(thermalWidth_, smd);
    form_->setRowVisible(thermalHeight_, smd);
    if (filling_) return;
    if (free) return showResult(true); // from what is on the screen
    // Start from usual measures of the kind; the user puts the real ones.
    if (smd != smd_) {
        smd_ = smd;
        filling_ = true;
        const bool four = t == Type::SmdFourSides;
        pitch_->setValue(!smd ? 2.54 : four ? 0.8 : 1.27);
        lead_->setValue(!smd ? 0.5 : four ? 0.37 : 0.42);
        foot_->setValue(four ? 0.6 : 0.8);
        const int each = std::max(1, count_->value() / (four ? 4 : 2));
        const double length = each * pitch_->value() + (smd ? 0.6 : 0);
        span_->setValue(!smd ? 7.62 : four ? length + 3.2 : 6.0);
        bodyWidth_->setValue(!smd ? 6.35 : four ? length + 1.2 : 3.9);
        bodyHeight_->setValue(four ? length + 1.2 : length);
        filling_ = false;
    }
    planChanged();
}

void FootprintDialog::planChanged() {
    if (filling_) return;
    if (type() == Type::Free) {
        // Only the body is asked for here.
        const Pt c = made_.body.center();
        const Coord w = mm(bodyWidth_->value()), h = mm(bodyHeight_->value());
        made_.body = {c.x - w / 2, c.y - h / 2, c.x - w / 2 + w, c.y - h / 2 + h};
        drawnOutside_ = false;
        outlineFootprint(made_);
        return showResult(false);
    }
    drawnOutside_ = false;
    notice_->clear();
    made_ = drawFootprint(plan(), {});
    showResult(true);
}

void FootprintDialog::showResult(bool refill) {
    made_.name = footprint().name;
    view_->set(made_);
    const FootprintPlan p = plan();
    computed_->setVisible(type() != Type::Free);
    if (type() != Type::Free) {
        const Pad& pad = made_.pads.front();
        const QString size = tr("%1 × %2").arg(BoardWords::millimetres(pad.w), BoardWords::millimetres(pad.h));
        computed_->setText(p.surfaceMount ? tr("Calculado: pads de %1.").arg(size)
                                          : tr("Calculado: furos de %1 e pads de %2.").arg(BoardWords::millimetres(pad.drill), size));
    }
    notice_->setVisible(!notice_->text().isEmpty());
    QStringList warnings;
    for (const auto& w : checkFootprint(made_, pins_)) warnings << BoardWords::warning(w);
    warnings.removeDuplicates();
    if (warnings.size() > 3) {
        const int more = int(warnings.size()) - 2;
        warnings = warnings.mid(0, 2);
        warnings << tr("E mais %n aviso(s) como esses.", nullptr, more);
    }
    warnings_->setText(warnings.join('\n'));
    warnings_->setVisible(!warnings.isEmpty());
    if (!refill) return;
    filling_ = true;
    table_->setRowCount(int(made_.pads.size()));
    for (int i = 0; i < int(made_.pads.size()); ++i) {
        const Pad& pad = made_.pads[i];
        const QString cells[] = {QString::fromStdString(pad.number), measure(pad.pos.x), measure(pad.pos.y), measure(pad.w), measure(pad.h),
                                 pad.slot == Pt{} ? measure(pad.drill)
                                                  : tr("%1 × %2").arg(measure(pad.drill + 2 * std::abs(pad.slot.x)), measure(pad.drill + 2 * std::abs(pad.slot.y)))};
        for (int c = 0; c < 6; ++c) table_->setItem(i, c, new QTableWidgetItem(cells[c]));
        auto* form = new QTableWidgetItem(!pad.plated ? tr("sem cobre") : pad.form == Pad::Form::Rect ? tr("reto") : tr("redondo"));
        form->setToolTip(tr("reto ou redondo"));
        table_->setItem(i, kForm, form);
    }
    filling_ = false;
}

void FootprintDialog::tableChanged() {
    if (filling_ || !table_->currentItem()) return;
    const int row = table_->currentRow(), column = table_->currentColumn();
    if (row < 0 || row >= int(made_.pads.size())) return;
    Pad& pad = made_.pads[row];
    const QString text = table_->item(row, column)->text().trimmed();
    auto length = [&](Coord old, double least) {
        bool ok = false;
        const double v = QString(text).replace(',', '.').remove(QStringLiteral("mm")).trimmed().toDouble(&ok);
        return ok && std::isfinite(v) && v >= least && v <= 200 ? mm(v) : old;
    };
    if (column == kNumber) pad.number = text.toStdString();
    if (column == kX) pad.pos.x = length(pad.pos.x, -200);
    if (column == kY) pad.pos.y = length(pad.pos.y, -200);
    if (column == kWidth) pad.w = length(pad.w, 0.05);
    if (column == kHeight) pad.h = length(pad.h, 0.05);
    if (column == kHole) {
        // "1 x 3" is a long hole.
        const QStringList sides = QString(text).replace(',', '.').remove(QStringLiteral("mm")).split(QRegularExpression("[x×*]"), Qt::SkipEmptyParts);
        bool a = false, b = false;
        const double w = sides.value(0).trimmed().toDouble(&a), h = sides.size() > 1 ? sides[1].trimmed().toDouble(&b) : w;
        if (a && (b || sides.size() == 1) && w >= 0 && h >= 0 && w <= 50 && h <= 50) {
            pad.drill = mm(std::min(w, h));
            pad.slot = w > h ? Pt{mm((w - h) / 2), 0} : Pt{0, mm((h - w) / 2)};
            if (!pad.drill) pad.slot = {}, pad.plated = true;
        }
    }
    if (column == kForm && pad.plated && !text.isEmpty()) {
        auto means = [&](const QString& word) { return word.startsWith(text, Qt::CaseInsensitive) || text.startsWith(word, Qt::CaseInsensitive); };
        if (means(tr("reto"))) pad.form = Pad::Form::Rect;
        else if (means(tr("redondo"))) pad.form = Pad::Form::Oval;
    }
    padsEdited();
}

void FootprintDialog::padsEdited() {
    if (!drawnOutside_) outlineFootprint(made_);
    else
        for (const Pad& p : made_.pads) made_.courtyard = made_.courtyard.united(p.shape().bounds().grown(100));
    {
        // The pads no longer follow the measures.
        const QSignalBlocker quiet(type_);
        setType(Type::Free);
    }
    typeChanged();
}

void FootprintDialog::addPad() {
    if (made_.pads.empty()) return;
    const int row = table_->currentRow() >= 0 ? table_->currentRow() : int(made_.pads.size()) - 1;
    Pad p = made_.pads[std::min(row, int(made_.pads.size()) - 1)];
    int most = 0;
    for (const Pad& q : made_.pads) most = std::max(most, QString::fromStdString(q.number).toInt());
    p.number = std::to_string(most + 1);
    p.pos.y += p.h + 500;
    made_.pads.push_back(p);
    padsEdited();
    table_->selectRow(int(made_.pads.size()) - 1);
}

void FootprintDialog::removePads() {
    std::vector<int> rows;
    for (const auto& i : table_->selectionModel()->selectedRows()) rows.push_back(i.row());
    if (rows.empty() || rows.size() >= made_.pads.size()) return; // one has to stay
    std::sort(rows.rbegin(), rows.rend());
    for (int r : rows) made_.pads.erase(made_.pads.begin() + r);
    padsEdited();
}

void FootprintDialog::edit(const Footprint& f, const QString& notice) {
    made_ = f;
    drawnOutside_ = true;
    name_->setText(QString::fromStdString(f.name));
    filling_ = true;
    bodyWidth_->setValue(toMm(f.body.width()));
    bodyHeight_->setValue(toMm(f.body.height()));
    setType(Type::Free);
    filling_ = false;
    typeChanged();
    notice_->setText(notice);
    notice_->setVisible(!notice.isEmpty());
}

bool FootprintDialog::importKicad(QString path) {
    if (path.isEmpty())
        path = QFileDialog::getOpenFileName(this, tr("Importar encapsulamento"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
                                            tr("Encapsulamento do KiCad (*.kicad_mod)"));
    if (path.isEmpty()) return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        notice_->setText(tr("Não foi possível abrir %1: %2.").arg(path, file.errorString()));
        notice_->show();
        return false;
    }
    const auto r = readKicadFootprint(file.read(5 << 20).toStdString());
    if (!r) {
        notice_->setText(tr("Este arquivo não é um encapsulamento do KiCad com pads. Procure o arquivo que termina em .kicad_mod."));
        notice_->show();
        return false;
    }
    QStringList notes{tr("Importado: %n pad(s). Confira com o datasheet e com a folha de teste.", nullptr, int(r->footprint.pads.size()))};
    for (FootprintNote n : r->notes)
        notes << (n == FootprintNote::PadShape   ? tr("Pads de forma livre viraram retângulos do mesmo tamanho.")
                  : n == FootprintNote::PadAngle ? tr("Pads inclinados viraram o retângulo em volta deles.")
                                                 : tr("Pads só na face de baixo ficaram de fora."));
    edit(r->footprint, notes.join(' '));
    return true;
}

bool FootprintDialog::saveTestSheet(QString path) {
    const Footprint f = footprint();
    const QString name = QString::fromStdString(f.name);
    if (path.isEmpty()) {
        path = BoardExport::askTestSheet(this, name);
        if (path.isEmpty()) return false;
    }
    QString error;
    const bool ok = BoardExport::testSheet(f, name, path, &error);
    notice_->setText(ok ? tr("Folha de teste salva em %1.").arg(path) : error);
    notice_->show();
    return ok;
}

} // namespace simc::ui

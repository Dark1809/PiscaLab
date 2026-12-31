// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "PropertiesPanel.h"

#include "SymbolPainter.h"
#include "Language.h"
#include "Theme.h"

#include "simc/pcb/FootprintChoice.h"
#include "simc/core/Modules.h"
#include "simc/core/AvrClock.h"
#include "simc/core/BoxPart.h"
#include "simc/mcu/Firmware.h"

#include "AnalysisPanel.h"
#include "CardFilesBox.h"
#include "EditorDocument.h"
#include "NotePainter.h"
#include "SchematicView.h"
#include "UiText.h"
#include "WavePreview.h"

#include "simc/core/Semiconductors.h"
#include "simc/library/Library.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QFileDialog>
#include <QFileInfo>
#include <QSlider>
#include <QTableWidget>
#include <QTimer>
#include <QUndoView>
#include <QVBoxLayout>

#include <cmath>

namespace simc::ui {

namespace {
QLabel* sectionTitle(const QString& text) {
    auto* l = new QLabel(text.toUpper());
    l->setObjectName("sectionTitle");
    return l;
}
} // namespace

QTableWidget* PropertiesPanel::createShortcutsTable() {
    const std::pair<QString, QString> rows[] = {
        {QCoreApplication::translate("PropertiesPanel", "Adicionar componente"), QStringLiteral("A")},
        {QCoreApplication::translate("PropertiesPanel", "Fio"), QStringLiteral("W")},
        {QCoreApplication::translate("PropertiesPanel", "Mover"), QCoreApplication::translate("PropertiesPanel", "M ou arrastar")},
        {QCoreApplication::translate("PropertiesPanel", "Girar · espelhar"), QStringLiteral("R · X")},
        {QCoreApplication::translate("PropertiesPanel", "Copiar · colar"), QStringLiteral("Ctrl+C · Ctrl+V")},
        {QCoreApplication::translate("PropertiesPanel", "Próximo circuito aberto · fechar a aba"), QStringLiteral("Ctrl+Tab · Ctrl+W")},
        {QCoreApplication::translate("PropertiesPanel", "Apagar"), QStringLiteral("Del")},
        {QCoreApplication::translate("PropertiesPanel", "Desfazer"), QStringLiteral("Ctrl+Z")},
        {QCoreApplication::translate("PropertiesPanel", "Refazer"), QStringLiteral("Ctrl+Shift+Z")},
        {QCoreApplication::translate("PropertiesPanel", "Selecionar tudo"), QStringLiteral("Ctrl+A")},
        {QCoreApplication::translate("PropertiesPanel", "Cancelar · selecionar"), QStringLiteral("Esc")},
        {QCoreApplication::translate("PropertiesPanel", "Mover a tela"), QCoreApplication::translate("PropertiesPanel", "botão do meio")},
        {QCoreApplication::translate("PropertiesPanel", "Zoom · ajustar à tela"), QCoreApplication::translate("PropertiesPanel", "roda · F")},
        {QCoreApplication::translate("PropertiesPanel", "Pontas de prova"), QStringLiteral("P · I")},
        {QCoreApplication::translate("PropertiesPanel", "Rótulo de nó"), QStringLiteral("L")},
        {QCoreApplication::translate("PropertiesPanel", "Retângulo · texto (só desenho)"), QStringLiteral("Q · T")},
        {QCoreApplication::translate("PropertiesPanel", "Mudar o nome do rótulo"), QCoreApplication::translate("PropertiesPanel", "duplo clique")},
        {QCoreApplication::translate("PropertiesPanel", "Simular"), QStringLiteral("F5")},
        {QCoreApplication::translate("PropertiesPanel", "Exportar o esquema em PDF"), QStringLiteral("Ctrl+P")},
        {QCoreApplication::translate("PropertiesPanel", "Placa (PCB) · voltar ao esquema"), QStringLiteral("F6")},
        {QCoreApplication::translate("PropertiesPanel", "Painéis: biblioteca · propriedades · resultados · multímetro"),
         QStringLiteral("Ctrl+1 · 2 · 3 · 4")},
        {QCoreApplication::translate("PropertiesPanel", "Cursores do osciloscópio: A · B · apagar"),
         QCoreApplication::translate("PropertiesPanel", "clique · Shift+clique · duplo clique")},
    };
    auto* table = new QTableWidget(int(std::size(rows)), 2);
    table->setHorizontalHeaderLabels({QCoreApplication::translate("PropertiesPanel", "Ação"), QCoreApplication::translate("PropertiesPanel", "Tecla")});
    table->verticalHeader()->hide();
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setFocusPolicy(Qt::NoFocus);
    for (int i = 0; i < int(std::size(rows)); ++i) {
        table->setItem(i, 0, new QTableWidgetItem(rows[i].first));
        table->setItem(i, 1, new QTableWidgetItem(rows[i].second));
        table->setRowHeight(i, 22);
    }
    return table;
}

PropertiesPanel::PropertiesPanel(EditorDocument* doc, SchematicView* view, QWidget* parent)
    : QWidget(parent), doc_(doc), view_(view) {
    auto* layout = new QVBoxLayout(this);
    propsHost_ = new QWidget;
    propsLayout_ = new QVBoxLayout(propsHost_);
    propsLayout_->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(propsHost_);

    layout->addStretch(1);
    auto* keys = new QLabel(tr("Atalhos do teclado: Ajuda → Atalhos (F1)"));
    keys->setObjectName("help");
    layout->addWidget(keys);


    connect(view_, &SchematicView::selectionChanged, this, &PropertiesPanel::scheduleRebuild);
    connect(doc_, &EditorDocument::changed, this, &PropertiesPanel::scheduleRebuild);
    connect(doc_, &EditorDocument::memoryChanged, this, &PropertiesPanel::scheduleRebuild);
    rebuild();
}

void PropertiesPanel::setLibraries(library::LibraryManager* libs) {
    libs_ = libs;
    scheduleRebuild();
}

void PropertiesPanel::setDocument(EditorDocument* doc) {
    disconnect(doc_, nullptr, this, nullptr);
    doc_ = doc;
    connect(doc_, &EditorDocument::changed, this, &PropertiesPanel::scheduleRebuild);
    connect(doc_, &EditorDocument::memoryChanged, this, &PropertiesPanel::scheduleRebuild);
    // At once: the fields on screen belong to a part of the other circuit.
    rebuild();
}

void PropertiesPanel::scheduleRebuild() {
    // Deferred: a change may come from a widget of this panel, which must
    // not be destroyed while it is still emitting its signal.
    if (rebuildPending_) return;
    rebuildPending_ = true;
    QTimer::singleShot(0, this, [this] {
        rebuildPending_ = false;
        rebuild();
    });
}

namespace {
QString clockOptionText(const AvrClockOption& o, const std::string& chip) {
    const auto hz = [](double f) { return UiText::format(f, "Hz"); };
    switch (o.source) {
    case AvrClockSource::Internal:
        if (chip == "attiny85" && o.low == 16e6) return PropertiesPanel::tr("Oscilador interno: PLL de %1").arg(hz(o.low));
        return PropertiesPanel::tr("Oscilador interno: %1").arg(hz(o.low));
    case AvrClockSource::Crystal: return PropertiesPanel::tr("Cristal de %1 a %2").arg(hz(o.low), hz(o.high));
    case AvrClockSource::FullSwing: return PropertiesPanel::tr("Cristal de %1 a %2, oscilador forte (full swing)").arg(hz(o.low), hz(o.high));
    case AvrClockSource::LowCrystal: return PropertiesPanel::tr("Cristal de relógio, 32,768 kHz");
    case AvrClockSource::External: return PropertiesPanel::tr("Sinal externo no pino XTAL1");
    case AvrClockSource::ExternalRc:
    case AvrClockSource::Reserved: break;
    }
    return PropertiesPanel::tr("Valor que o PiscaLab não simula");
}
} // namespace

// Where the clock of an AVR comes from: what the CKSEL fuses choose in the
// real chip, with the byte they make.
void PropertiesPanel::addClockSource(int partId) {
    const Part* part = doc_->schematic().part(partId);
    const BoxDefinition* box = part ? part->component->boxDefinition() : nullptr;
    const AvrClockChip* chip = box ? avrClockChip(box->chip) : nullptr;
    if (!chip) return;
    const QString ref = QString::fromStdString(part->component->reference());
    const int written = mcu::programLowFuse(box->program);
    const int fuse = written >= 0 ? written : box->lowFuse;
    const auto change = [this, partId, ref](int next) {
        doc_->edit(tr("Fonte do clock de %1").arg(ref), [&](Schematic& s) {
            auto* b = dynamic_cast<BoxPart*>(s.part(partId)->component.get());
            if (!b || b->definition().lowFuse == next) return false;
            BoxDefinition d = b->definition();
            setLowFuse(d, next);
            if (next >= 0) d.clock = avrClockOption(d.chip, next).fit(d.clock);
            b->setDefinition(d);
            return true;
        });
    };

    auto* host = new QWidget;
    auto* grid = new QGridLayout(host);
    grid->setContentsMargins(0, 0, 0, 0);
    auto* source = new QComboBox;
    source->setObjectName("clockSource");
    source->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    source->setMinimumContentsLength(12);
    source->setToolTip(tr("No chip real isto é gravado nos fuses CKSEL. O cristal é uma peça à parte, ligada em XTAL1 e XTAL2."));
    source->addItem(tr("Ideal: o valor do campo Clock"), -1);
    const AvrClockOption now = avrClockOption(box->chip, fuse);
    int current = fuse < 0 ? 0 : -1;
    for (const AvrClockOption& o : chip->options) {
        source->addItem(clockOptionText(o, box->chip), o.cksel);
        if (fuse >= 0 && now.source == o.source && now.cksel == o.cksel) current = source->count() - 1;
    }
    if (current < 0) {
        source->addItem(clockOptionText(now, box->chip), now.cksel);
        current = source->count() - 1;
    }
    source->setCurrentIndex(current);
    for (int i = 0; i < source->count(); ++i) source->setItemData(i, source->itemText(i), Qt::ToolTipRole);
    grid->addWidget(new QLabel(tr("Fonte do clock")), 0, 0);
    grid->addWidget(source, 1, 0, 1, 2);
    const std::string id = box->chip;
    connect(source, &QComboBox::activated, this, [change, id, fuse, chip, source](int i) {
        if (i == 0) return change(-1);
        if (i > int(chip->options.size())) return;
        change(avrLowFuse(chip->options[size_t(i - 1)], fuse < 0 ? 0xFF : fuse, avrDividesBy8(id, fuse)));
    });

    if (fuse >= 0) {
        int row = 2;
        if (chip->divideBy8) {
            auto* divide = new QCheckBox(tr("Dividir por 8 ao ligar (CKDIV8)"));
            divide->setObjectName("clockDivide");
            divide->setChecked(avrDividesBy8(box->chip, fuse));
            divide->setToolTip(tr("O chip sai da fábrica com isto ligado. O programa pode mudar o divisor depois, pelo registrador CLKPR."));
            divide->setEnabled(written < 0);
            grid->addWidget(divide, row++, 0, 1, 2);
            connect(divide, &QCheckBox::toggled, this, [change, fuse](bool on) { change(on ? fuse & 0x7F : fuse | 0x80); });
        }
        auto* byte = new QLineEdit(QStringLiteral("0x%1").arg(QString::number(fuse, 16).toUpper().rightJustified(2, QLatin1Char('0'))));
        byte->setObjectName("lowFuse");
        byte->setMaximumWidth(80);
        byte->setEnabled(written < 0);
        byte->setToolTip(tr("O mesmo número que se grava no chip real, por exemplo com avrdude -U lfuse:w:%1:m. De fábrica: 0x%2.")
                             .arg(byte->text(), QString::number(chip->factoryFuse, 16).toUpper()));
        grid->addWidget(new QLabel(tr("Fuse baixo (lfuse)")), row, 0);
        grid->addWidget(byte, row++, 1);
        connect(byte, &QLineEdit::editingFinished, this, [this, change, byte, fuse] {
            bool ok = false;
            QString text = byte->text().trimmed();
            if (text.startsWith(QLatin1String("0x"), Qt::CaseInsensitive)) text = text.mid(2);
            const int v = text.toInt(&ok, 16);
            if (!ok || v < 0 || v > 255) return scheduleRebuild(); // back to the number it had
            if (v != fuse) change(v);
        });

        const QString pins = chip->xtal1.empty() ? QString() : tr("%1 e %2").arg(QString::fromStdString(chip->xtal1), QString::fromStdString(chip->xtal2));
        QString text;
        const bool own = hasOwnCrystal(*box);
        switch (now.source) {
        case AvrClockSource::Internal:
            text = tr("O chip roda em %1, sem nenhuma peça.").arg(UiText::format(now.low / (avrDividesBy8(box->chip, fuse) ? 8 : 1), "Hz"));
            if (!pins.isEmpty() && std::any_of(box->pins.begin(), box->pins.end(), [&](const BoxPinDef& p) { return p.target == chip->xtal1; }))
                text += QLatin1Char(' ') + tr("%1 são pinos comuns.").arg(pins);
            break;
        case AvrClockSource::Crystal:
        case AvrClockSource::FullSwing:
        case AvrClockSource::LowCrystal:
            text = own ? tr("O cristal já está nesta placa: a frequência é o campo Clock.")
                       : tr("Para um teste rápido não precisa ligar nada: vale o campo Clock. Se você ligar a peça Cristal em XTAL1 e XTAL2, vale a frequência dela.");
            if (!own && !chip->divideBy8 && now.high > 8e6) text += QLatin1Char(' ') + tr("No chip real, acima de 8 MHz grave também o fuse CKOPT (no fuse alto).");
            break;
        case AvrClockSource::External:
            text = own ? tr("O sinal vem da própria placa: a frequência é o campo Clock.")
                       : tr("Sem nada ligado em XTAL1, vale o campo Clock. Com um gerador, vale a frequência dele.");
            break;
        case AvrClockSource::ExternalRc:
        case AvrClockSource::Reserved: text = tr("O chip não roda com este valor: escolha outra fonte."); break;
        }
        if (written >= 0) text = tr("O programa traz os fuses (FUSES no código), e valem os dele.") + QLatin1Char(' ') + text;
        source->setEnabled(written < 0);
        propsLayout_->addWidget(host);
        auto* note = new QLabel(text);
        note->setObjectName("help");
        note->setWordWrap(true);
        propsLayout_->addWidget(note);
    } else propsLayout_->addWidget(host);
    grid->setColumnStretch(1, 1);
}

// What the last run left in the memory of the part, and how to get rid of it.
void PropertiesPanel::addEraseMemory(int partId) {
    const Part* part = doc_->schematic().part(partId);
    const bool clock = part && part->component->kindId() == "ds3231";
    auto* memory = new QWidget;
    auto* ml = new QHBoxLayout(memory);
    ml->setContentsMargins(0, 0, 0, 0);
    auto* what = new QLabel(clock ? tr("O programa acertou este relógio") : tr("O programa gravou dados no chip"));
    what->setObjectName("help");
    what->setWordWrap(true);
    what->setToolTip(tr("Ficam guardados para a próxima vez, como na EEPROM ou na flash do chip de verdade. "
                        "Salve o projeto para levá-los junto."));
    auto* erase = new QPushButton(clock ? tr("Voltar à hora do computador") : tr("Apagar dados"));
    erase->setObjectName("eraseMemory");
    if (!clock) erase->setToolTip(tr("Deixa essa memória como a de um chip novo. O programa continua."));
    ml->addWidget(what, 1);
    ml->addWidget(erase);
    propsLayout_->addWidget(memory);
    connect(erase, &QPushButton::clicked, this, [this, partId] { doc_->setMemory(partId, {}); });
}

void PropertiesPanel::addNote(int id) {
    const Note* n = doc_->schematic().note(id);
    if (!n) return;
    const bool text = n->kind == Note::Kind::Text;
    // Every change makes the fields again: the one being used stays in use.
    const QWidget* used = QApplication::focusWidget();
    const QString usedName = used && isAncestorOf(used) ? used->objectName() : QString();
    auto* form = new QWidget;
    auto* g = new QGridLayout(form);
    g->setContentsMargins(0, 4, 0, 4);
    int row = 0;
    auto add = [&](const QString& name, const char* objectName, QWidget* w) {
        w->setObjectName(QLatin1String(objectName));
        g->addWidget(new QLabel(name), row, 0);
        g->addWidget(w, row++, 1);
    };
    // Typed numbers count when the typing ends.
    auto number = [&](const QString& name, const char* objectName, int value, int least, int most, int Note::*field) {
        auto* box = new QSpinBox;
        box->setRange(least, most);
        box->setValue(value);
        box->setKeyboardTracking(false);
        add(name, objectName, box);
        connect(box, &QSpinBox::valueChanged, this, [this, id, field](int v) { view_->changeNote(id, [&](Note& note) { note.*field = v; }); });
        return box;
    };

    if (text) {
        auto* edit = new QPushButton(tr("Mudar o texto…"));
        edit->setObjectName("noteText");
        g->addWidget(edit, row++, 0, 1, 2);
        connect(edit, &QPushButton::clicked, this, [this, id] { view_->askNoteText(id); });
    } else {
        auto* title = new QLineEdit(QString::fromStdString(n->text));
        add(tr("Título"), "noteTitle", title);
        connect(title, &QLineEdit::editingFinished, this, [this, id, title, doc = doc_] {
            if (doc == doc_) view_->changeNote(id, [&](Note& note) { note.text = title->text().trimmed().toStdString(); });
        });
        number(tr("Largura"), "noteWidth", n->width, 1, 2000, &Note::width);
        number(tr("Altura"), "noteHeight", n->height, 1, 2000, &Note::height);
        auto* size = new QLabel(UiText::noteSize(n->width, n->height, doc_->schematic().sheet()));
        size->setObjectName("help");
        size->setWordWrap(true);
        g->addWidget(size, row++, 1);
    }

    auto* colour = new QComboBox;
    const QString colours[Note::kColors] = {tr("Cor do texto"), tr("Cinza"), tr("Azul"), tr("Verde"), tr("Amarelo"), tr("Laranja"), tr("Vermelho"), tr("Roxo")};
    for (int i = 0; i < Note::kColors; ++i) {
        QPixmap pm(16, 16);
        pm.fill(NotePainter::color(Note::Color(i)));
        colour->addItem(QIcon(pm), colours[i]);
    }
    colour->setCurrentIndex(int(n->color));
    add(tr("Cor"), "noteColor", colour);
    connect(colour, &QComboBox::activated, this, [this, id](int i) { view_->changeNote(id, [&](Note& note) { note.color = Note::Color(i); }); });

    if (!text) {
        auto* line = new QComboBox;
        line->addItems({tr("Cheia"), tr("Tracejada"), tr("Pontilhada")});
        line->setCurrentIndex(int(n->line));
        add(tr("Linha"), "noteLine", line);
        connect(line, &QComboBox::activated, this, [this, id](int i) { view_->changeNote(id, [&](Note& note) { note.line = Note::Line(i); }); });
        number(tr("Espessura"), "noteThickness", n->thickness, 1, 4, &Note::thickness);
        auto* filled = new QCheckBox(tr("Fundo colorido"));
        filled->setObjectName("noteFilled");
        filled->setChecked(n->filled);
        g->addWidget(filled, row++, 1);
        connect(filled, &QCheckBox::toggled, this, [this, id](bool on) { view_->changeNote(id, [&](Note& note) { note.filled = on; }); });
    }
    number(tr("Tamanho da letra"), "noteSize", n->size, Note::kMinSize, Note::kMaxSize, &Note::size);
    auto* bold = new QCheckBox(tr("Negrito"));
    bold->setObjectName("noteBold");
    bold->setChecked(n->bold);
    g->addWidget(bold, row++, 1);
    connect(bold, &QCheckBox::toggled, this, [this, id](bool on) { view_->changeNote(id, [&](Note& note) { note.bold = on; }); });
    propsLayout_->addWidget(form);
    if (!usedName.isEmpty())
        if (auto* again = form->findChild<QWidget*>(usedName)) again->setFocus();
    auto* rot = new QPushButton(tr("Girar 90° (R)"));
    connect(rot, &QPushButton::clicked, view_->action(SchematicView::Command::Rotate), &QAction::trigger);
    propsLayout_->addWidget(rot, 0, Qt::AlignLeft);
}

void PropertiesPanel::rebuild() {
    while (QLayoutItem* item = propsLayout_->takeAt(0)) {
        if (QWidget* w = item->widget()) w->deleteLater();
        delete item;
    }

    const auto& sel = view_->selection();
    const Part* part = nullptr;
    if (sel.size() == 1 && sel.begin()->type == ItemType::Part) part = doc_->schematic().part(sel.begin()->id);

    auto* title = new QLabel;
    title->setObjectName("panelTitle");
    propsLayout_->addWidget(sectionTitle(tr("Propriedades")));
    propsLayout_->addWidget(title);

    if (!part) {
        QString what = tr("%1 itens selecionados").arg(sel.size());
        QString hint = tr("Clique num componente para ver e mudar os valores dele.");
        if (sel.empty()) what = tr("Nada selecionado");
        else if (sel.size() == 1) {
            switch (sel.begin()->type) {
            case ItemType::Wire: what = tr("Fio"); hint = tr("Arraste para mover, Del apaga."); break;
            case ItemType::Label: what = tr("Rótulo de nó"); hint = tr("Nós com o mesmo nome ficam ligados, mesmo sem fio entre eles."); break;
            case ItemType::Probe: what = tr("Ponta de prova"); hint = tr("Mostra no gráfico a grandeza medida neste ponto."); break;
            case ItemType::Note: {
                const Note* n = doc_->schematic().note(sel.begin()->id);
                const bool text = n && n->kind == Note::Kind::Text;
                what = text ? tr("Texto") : tr("Retângulo");
                hint = text ? tr("Só um desenho: não muda o circuito. Arraste para mover, dois cliques mudam o texto.")
                            : tr("Só um desenho: não muda o circuito. Arraste a borda para mover e os quadradinhos para mudar o tamanho.");
                break;
            }
            case ItemType::Part: break;
            }
        }
        title->setText(what);
        auto* help = new QLabel(hint);
        help->setWordWrap(true);
        help->setObjectName("help");
        propsLayout_->addWidget(help);
        if (sel.size() == 1 && sel.begin()->type == ItemType::Note) addNote(sel.begin()->id);
        if (sel.size() == 1 && sel.begin()->type == ItemType::Label) {
            const int id = sel.begin()->id;
            QString name;
            for (const auto& l : doc_->schematic().labels())
                if (l.id == id) name = QString::fromStdString(l.text);
            auto* edit = new QLineEdit(name);
            edit->setObjectName("labelName");
            propsLayout_->addWidget(new QLabel(tr("Nome")));
            propsLayout_->addWidget(edit);
            connect(edit, &QLineEdit::editingFinished, this, [this, id, edit, name] {
                if (edit->text().trimmed() != name && !view_->renameLabel(id, edit->text())) edit->setText(name);
            });
            auto* rot = new QPushButton(tr("Girar 90° (R)"));
            rot->setObjectName("labelRotate");
            connect(rot, &QPushButton::clicked, view_->action(SchematicView::Command::Rotate), &QAction::trigger);
            propsLayout_->addWidget(rot, 0, Qt::AlignLeft);
        }
        return;
    }

    const Component& c = *part->component;
    const int partId = part->id;
    const QString ref = QString::fromStdString(c.reference());
    title->setText(QStringLiteral("%1 · %2").arg(ref, c.boxDefinition() && !c.boxDefinition()->title.empty()
                                                          ? Language::libraryText(c.boxDefinition()->title)
                                                          : UiText::kindName(c.kindId())));

    auto* grid = new QWidget;
    auto* g = new QGridLayout(grid);
    g->setContentsMargins(0, 4, 0, 4);
    int row = 0;

    auto* refEdit = new QLineEdit(ref);
    g->addWidget(new QLabel(tr("Nome")), row, 0);
    g->addWidget(refEdit, row++, 1);
    connect(refEdit, &QLineEdit::editingFinished, this, [this, partId, refEdit, ref] {
        const QString n = refEdit->text().trimmed();
        if (n.isEmpty() || n == ref) return;
        doc_->edit(tr("Renomear %1 para %2").arg(ref, n), [&](Schematic& s) {
            Part* p = s.part(partId);
            if (!p) return false;
            // Current probes follow the new name.
            for (const auto& pr : s.probes())
                if (pr.partReference == ref.toStdString()) s.probe(pr.id)->partReference = n.toStdString();
            p->component->setReference(n.toStdString());
            return true;
        });
    });

    // Datasheet variant (section 6 of the spec): each one has its own numbers.
    if (libs_ && !c.libraryId().empty())
        if (const auto r = libs_->find(c.libraryId()); r && r->def->variants.size() > 1) {
            auto* combo = new QComboBox;
            int current = 0;
            for (std::size_t i = 0; i < r->def->variants.size(); ++i) {
                const auto& v = r->def->variants[i];
                QString label = QString::fromStdString(v.partNumber.empty() ? v.id : v.partNumber);
                if (!v.manufacturer.empty()) label += QStringLiteral(" · ") + QString::fromStdString(v.manufacturer);
                if (!v.package.empty()) label += QStringLiteral(" · ") + QString::fromStdString(v.package);
                combo->addItem(label, QString::fromStdString(v.id));
                if (v.id == c.variantId() || (c.variantId().empty() && v.isDefault)) current = int(i);
            }
            combo->setCurrentIndex(current);
            combo->setToolTip(tr("Datasheet usado: fabricante, código e encapsulamento. Trocar muda os parâmetros e a curva."));
            g->addWidget(new QLabel(tr("Variante")), row, 0);
            g->addWidget(combo, row++, 1);
            connect(combo, &QComboBox::activated, this, [this, partId, combo](int i) {
                emit variantRequested(partId, combo->itemData(i).toString());
            });
        }

    auto* error = new QLabel;
    error->setObjectName("error");
    error->setWordWrap(true);
    error->hide();

    bool typed = false; // some value is typed, not picked
    for (const auto& info : c.parameters()) {
        // Parameters of a higher precision level are not used now: they
        // stay in the model editor (Editar modelo…).
        if (const auto lv = c.parameterLevel(info.key); lv && int(*lv) > int(c.effectivePrecision())) continue;
        if (!c.usesParameter(info.key)) continue; // a sine has no duty cycle
        if (info.key == "keys") continue; // pressed in the drawing
        const auto sliders = symbolSliders(c.kindId());
        if (const auto s = std::find_if(sliders.begin(), sliders.end(), [&](const SymbolSlider& x) { return x.key == info.key; }); s != sliders.end()) {
            auto* slider = new QSlider(Qt::Horizontal);
            slider->setRange(int(s->min), int(s->max));
            slider->setValue(int(std::lround(c.parameter(info.key).value_or(s->min))));
            slider->setToolTip(UiText::parameterHelp(info.key));
            const std::string key = info.key;
            auto* value = new QLabel(UiText::sensorValue(key, slider->value()));
            auto* box = new QWidget;
            auto* bl = new QHBoxLayout(box);
            bl->setContentsMargins(0, 0, 0, 0);
            bl->addWidget(slider, 1);
            bl->addWidget(value);
            g->addWidget(new QLabel(UiText::parameterName(key)), row, 0);
            g->addWidget(box, row++, 1);
            connect(slider, &QSlider::valueChanged, value, [value, key](int v) { value->setText(UiText::sensorValue(key, v)); });
            const auto commit = [this, partId, slider, key] { view_->setInputValue(partId, key, slider->value()); };
            connect(slider, &QSlider::sliderReleased, this, commit);
            connect(slider, &QSlider::valueChanged, this, [slider, commit] {
                if (!slider->isSliderDown()) commit();
            });
            continue;
        }
        if (info.key == "state") {
            // Logic switch: a button, no typing.
            const bool high = c.parameter("state").value_or(1.0) == 1.0;
            const bool logic = c.kindId() == "lswitch";
            const bool spdt = c.kindId() == "spdt";
            const bool stick = c.kindId() == "joystick";
            auto* b = new QPushButton(
                logic  ? (high ? tr("1 (alto) · clique para 0") : tr("0 (baixo) · clique para 1"))
                : stick ? (high ? tr("apertado · clique para soltar") : tr("solto · clique para apertar"))
                : spdt ? (high ? tr("C ligado em B · clique para A") : tr("C ligado em A · clique para B"))
                       : (high ? tr("fechada · clique para abrir") : tr("aberta · clique para fechar")));
            b->setToolTip(stick ? tr("Apertado liga o SW no GND. Durante a simulação, segure o botão no desenho.")
                                : UiText::parameterHelp(info.key));
            g->addWidget(new QLabel(stick ? tr("Botão") : UiText::parameterName(info.key)), row, 0);
            g->addWidget(b, row++, 1);
            connect(b, &QPushButton::clicked, this, [this, partId] { view_->operateInput(partId, 0); });
            continue;
        }
        if (const auto options = c.choices(info.key); !options.empty()) {
            // A list to pick from (LED colour, waveform): no typing.
            auto* combo = new QComboBox;
            for (const auto& o : options) {
                if (info.key == "wave") combo->addItem(WavePreview::icon(o), UiText::choiceName(info.key, o));
                else combo->addItem(UiText::choiceName(info.key, o));
            }
            if (info.key == "wave") {
                combo->setIconSize(QSize(28, 18));
                combo->setMaxVisibleItems(int(options.size())); // all of them, without scrolling
            }
            combo->setCurrentIndex(int(c.parameter(info.key).value_or(0)));
            combo->setToolTip(UiText::parameterHelp(info.key));
            g->addWidget(new QLabel(UiText::parameterName(info.key)), row, 0);
            g->addWidget(combo, row++, 1);
            const std::string key = info.key;
            connect(combo, &QComboBox::activated, this, [this, partId, key, ref, combo](int index) {
                const Part* p = doc_->schematic().part(partId);
                if (!p || p->component->parameter(key) == double(index)) return;
                doc_->edit(tr("%1 de %2: %3").arg(UiText::parameterName(key), ref, combo->itemText(index)),
                           [&](Schematic& s) { return s.part(partId)->component->setParameter(key, index); });
            });
            continue;
        }
        if (info.key == "position" || (c.kindId() == "joystick" && (info.key == "x" || info.key == "y"))) {
            auto* slider = new QSlider(Qt::Horizontal);
            slider->setRange(0, 100);
            slider->setValue(int(std::lround(c.parameter(info.key).value_or(50.0))));
            slider->setToolTip(UiText::parameterHelp(info.key));
            auto* value = new QLabel(QStringLiteral("%1%").arg(slider->value()));
            auto* box = new QWidget;
            auto* bl = new QHBoxLayout(box);
            bl->setContentsMargins(0, 0, 0, 0);
            bl->addWidget(slider, 1);
            bl->addWidget(value);
            g->addWidget(new QLabel(UiText::parameterName(info.key)), row, 0);
            g->addWidget(box, row++, 1);
            connect(slider, &QSlider::valueChanged, value, [value](int v) { value->setText(QStringLiteral("%1%").arg(v)); });
            const std::string axis = info.key;
            auto commit = [this, partId, slider, axis] {
                const Part* p = doc_->schematic().part(partId);
                if (!p) return;
                if (axis != "position") {
                    const double other = p->component->parameter(axis == "x" ? "y" : "x").value_or(50.0);
                    if (axis == "x") view_->moveJoystick(partId, slider->value(), other);
                    else view_->moveJoystick(partId, other, slider->value());
                    return;
                }
                const double now = p->component->parameter("position").value_or(50.0);
                view_->operateInput(partId, slider->value() - now);
            };
            connect(slider, &QSlider::sliderReleased, this, commit);
            // Keyboard and clicks on the track change the value without a drag.
            connect(slider, &QSlider::valueChanged, this, [slider, commit] {
                if (!slider->isSliderDown()) commit();
            });
            continue;
        }
        auto* edit = new ValueEdit(c.parameter(info.key).value_or(0.0), QString::fromStdString(info.unit));
        edit->setMaximumWidth(QWIDGETSIZE_MAX);
        const QString help = UiText::parameterHelp(info.key);
        edit->setToolTip(help.isEmpty() ? UiText::notationHelp() : help + QLatin1Char('\n') + UiText::notationHelp());
        typed = true;
        g->addWidget(new QLabel(UiText::parameterName(info.key)), row, 0);
        g->addWidget(edit, row++, 1);
        const std::string key = info.key;
        const std::string unit = info.unit;
        connect(edit, &QLineEdit::editingFinished, this, [this, partId, edit, key, unit, ref, error] {
            const auto v = edit->value();
            const Part* p = doc_->schematic().part(partId);
            if (!p) return;
            if (!v) {
                error->setText(tr("\"%1\" não é um valor válido. Exemplos: 4,7k  10u  100m  2,2M  1E-3.").arg(edit->text()));
                error->show();
                return;
            }
            if (p->component->parameter(key) == v) return;
            const bool ok = doc_->edit(
                tr("%1 de %2: %3").arg(UiText::parameterName(key), ref, UiText::format(*v, unit)),
                [&](Schematic& s) { return s.part(partId)->component->setParameter(key, *v); });
            if (!ok) {
                error->setText(tr("%1 não aceita %2 aqui. Use um valor positivo dentro da faixa do componente.")
                                   .arg(UiText::parameterName(key), UiText::format(*v, unit)));
                error->show();
            }
        });
    }
    propsLayout_->addWidget(grid);
    if (!c.choices("wave").empty()) propsLayout_->addWidget(new WavePreview(c));
    if (typed) {
        auto* notation = new QLabel(UiText::notationHelp());
        notation->setObjectName("help");
        notation->setWordWrap(true);
        propsLayout_->addWidget(notation);
    }
    propsLayout_->addWidget(error);

    if (!c.isGround()) {
        propsLayout_->addWidget(new QLabel(tr("Precisão")));
        auto* levels = new QWidget;
        auto* lv = new QHBoxLayout(levels);
        lv->setContentsMargins(0, 0, 0, 0);
        auto* group = new QButtonGroup(levels);
        const std::pair<PrecisionLevel, QString> names[] = {
            {PrecisionLevel::Basic, tr("Básico")},
            {PrecisionLevel::Intermediate, tr("Intermediário")},
            {PrecisionLevel::Advanced, tr("Avançado")}};
        for (const auto& [level, name] : names) {
            auto* b = new QPushButton(name);
            b->setCheckable(true);
            b->setChecked(c.precision() == level);
            const QString what[] = {tr("Básico: ideal ou valores padrão do SPICE. Simula rápido."),
                                    tr("Intermediário: os parâmetros principais do datasheet."),
                                    tr("Avançado: temperatura, Monte Carlo e parâmetros térmicos.")};
            b->setToolTip(c.supports(level)
                              ? what[int(level)]
                              : what[int(level)] + QLatin1Char('\n') +
                                    tr("Este componente não tem esse nível: se escolher, o app avisa e usa o mais próximo. "
                                       "Para ter, marque o nível em Editar modelo… e salve como seu componente."));
            if (!c.supports(level)) b->setStyleSheet(themedCss(QStringLiteral("color: #6b7485;")));
            group->addButton(b);
            lv->addWidget(b);
            const PrecisionLevel lvValue = level;
            const QString lvName = name;
            connect(b, &QPushButton::clicked, this, [this, partId, lvValue, lvName, ref] {
                const Part* p = doc_->schematic().part(partId);
                if (!p || p->component->precision() == lvValue) return;
                doc_->edit(tr("Precisão de %1: %2").arg(ref, lvName), [&](Schematic& s) {
                    s.part(partId)->component->setPrecision(lvValue);
                    return true;
                });
            });
        }
        propsLayout_->addWidget(levels);
        if (c.effectivePrecision() != c.precision()) {
            auto* note = new QLabel(tr("Este componente não tem o nível escolhido: simula no mais próximo."));
            note->setObjectName("error");
            note->setWordWrap(true);
            propsLayout_->addWidget(note);
        }
    }
    if (const BoxDefinition* box = c.boxDefinition()) {
        if (box->behavior == BoxDefinition::Behavior::Microcontroller) {
            // The program the chip runs: the user's .hex or .elf.
            const ChipInfo* info = chipInfo(box->chip);
            const bool esp = info && info->esp;
            const QString files = QString::fromStdString(info ? info->programFiles : std::string("*.hex *.elf"));
            const QString chipName = QString::fromStdString(info ? info->label : box->chip);
            auto* chip = new QLabel(tr("Chip: %1 (simulado pelo %2)").arg(chipName, esp ? tr("QEMU") : tr("próprio app")));
            chip->setObjectName("help");
            propsLayout_->addWidget(chip);
            auto* row = new QWidget;
            auto* rl = new QHBoxLayout(row);
            rl->setContentsMargins(0, 0, 0, 0);
            const QString path = QString::fromStdString(box->program);
            auto* file = new QLabel(path.isEmpty() ? tr("nenhum programa") : QFileInfo(path).fileName());
            file->setToolTip(path.isEmpty() ? tr("Escolha o arquivo que o chip vai rodar (%1).").arg(files) : path);
            file->setObjectName(path.isEmpty() ? "error" : "help");
            auto* pick = new QPushButton(tr("Programa…"));
            pick->setToolTip(esp ? tr("Na IDE do Arduino: Rascunho → Exportar binário compilado. "
                                      "Escolha o arquivo que termina em .merged.bin, na pasta build do rascunho. "
                                      "Também serve o firmware.bin do PlatformIO ou do ESP-IDF.")
                                 : tr("Escolha o arquivo .hex ou .elf compilado (por exemplo pela IDE do Arduino ou pelo avr-gcc)."));
            rl->addWidget(new QLabel(tr("Programa")));
            rl->addWidget(file, 1);
            rl->addWidget(pick);
            propsLayout_->addWidget(row);
            connect(pick, &QPushButton::clicked, this, [this, partId, path, ref, files] {
                const QString f = QFileDialog::getOpenFileName(this, tr("Programa do microcontrolador"),
                                                               path.isEmpty() ? QString() : QFileInfo(path).absolutePath(),
                                                               tr("Programas (%1);;Todos os arquivos (*)").arg(files));
                if (f.isEmpty()) return;
                doc_->edit(tr("Programa de %1: %2").arg(ref, QFileInfo(f).fileName()), [&](Schematic& s) {
                    auto* b = dynamic_cast<BoxPart*>(s.part(partId)->component.get());
                    if (!b) return false;
                    b->setProgram(f.toStdString());
                    // A program with FUSES in it: the pins of the drawing follow.
                    if (const int fuse = avrClockChip(b->definition().chip) ? mcu::programLowFuse(f.toStdString()) : -1; fuse >= 0) {
                        BoxDefinition d = b->definition();
                        setLowFuse(d, fuse);
                        b->setDefinition(d);
                    }
                    return true;
                });
            });
            if (avrClockChip(box->chip)) addClockSource(partId);
            if (const ChipMemory* kept = doc_->memory(partId); kept && kept->chip == box->chip) addEraseMemory(partId);
        }
        auto* editBox = new QPushButton(tr("Editar componente…"));
        editBox->setToolTip(tr("Abre a tela Criar componente: pinos, símbolo, comportamento e verificação."));
        connect(editBox, &QPushButton::clicked, this, [this, partId] { emit editPartRequested(partId); });
        propsLayout_->addWidget(editBox);
    }
    if (isBusModuleKind(c.kindId()) && doc_->memory(partId)) addEraseMemory(partId);
    if (isSdCardKind(c.kindId())) propsLayout_->addWidget(new CardFilesBox(doc_, partId));
    if (dynamic_cast<const Semiconductor*>(&c)) {
        auto* model = new QPushButton(tr("Editar modelo…"));
        model->setToolTip(tr("Abre os parâmetros do datasheet, as variantes, os limites e a curva corrente × tensão."));
        connect(model, &QPushButton::clicked, this, [this, partId] { emit editModelRequested(partId); });
        propsLayout_->addWidget(model);
    }

    if (pcb::footprintChoices(c).size() > 1) {
        auto* solid = new QPushButton(tr("Escolher em 3D…"));
        solid->setObjectName("choose3D");
        solid->setToolTip(tr("Abre a placa e mostra, em 3D, os formatos em que esta peça é vendida."));
        connect(solid, &QPushButton::clicked, this, [this, partId] { emit choose3DRequested(partId); });
        propsLayout_->addWidget(solid);
    }

    auto* actions = new QWidget;
    auto* av = new QHBoxLayout(actions);
    av->setContentsMargins(0, 0, 0, 0);
    auto* rot = new QPushButton(tr("Girar 90° (R)"));
    auto* mir = new QPushButton(tr("Espelhar (X)"));
    connect(rot, &QPushButton::clicked, view_->action(SchematicView::Command::Rotate), &QAction::trigger);
    connect(mir, &QPushButton::clicked, view_->action(SchematicView::Command::Mirror), &QAction::trigger);
    av->addWidget(rot);
    av->addWidget(mir);
    av->addStretch(1);
    propsLayout_->addWidget(actions);

    // telas/Imagem 7: duplicate a component, adjust it and keep it.
    if (!part->component->isInstrument()) {
        auto* save = new QPushButton(tr("Salvar na minha biblioteca…"));
        save->setToolTip(tr("Guarda este componente, com os valores de agora, na Minha biblioteca. "
                            "Ele fica só no seu computador e aparece na lista de componentes."));
        connect(save, &QPushButton::clicked, this, [this, partId] { emit saveToLibraryRequested(partId); });
        propsLayout_->addWidget(save);
    }
}

} // namespace simc::ui

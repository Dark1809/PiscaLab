// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "SerialPanel.h"

#include "SchematicView.h"
#include "WaveformView.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextDocumentLayout>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace simc::ui {
namespace {
constexpr int kMaxLines = 5000;   // of text; the oldest go away
constexpr int kMaxColumns = 2000; // a program that never ends a line would stop the screen
} // namespace

SerialPanel::SerialPanel(QWidget* parent) : QWidget(parent) {
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(8, 6, 8, 6);
    v->setSpacing(6);

    auto* head = new QHBoxLayout;
    auto* title = new QLabel(tr("Monitor serial"));
    title->setStyleSheet(QStringLiteral("font-weight: bold;"));
    head->addWidget(title);
    chips_ = new QComboBox;
    chips_->setToolTip(tr("De qual chip é o texto"));
    chips_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    chips_->hide();
    head->addWidget(chips_);
    head->addStretch(1);
    span_ = new QComboBox;
    for (int s : {5, 10, 30}) span_->addItem(tr("Últimos %1 s").arg(s), s);
    span_->addItem(tr("Tudo"), 0);
    span_->setCurrentIndex(1);
    span_->setToolTip(tr("Quanto tempo o gráfico mostra"));
    head->addWidget(span_);
    pause_ = new QPushButton(tr("Pausar gráfico"));
    pause_->setCheckable(true);
    pause_->setToolTip(tr("Para o gráfico para você medir com o mouse. O programa e o texto continuam."));
    head->addWidget(pause_);
    graphButton_ = new QPushButton(tr("Gráfico"));
    graphButton_->setCheckable(true);
    graphButton_->setToolTip(tr("Desenha os números que o programa escreve. Uma linha pode ter um valor (512), vários\n"
                                "(512,300) ou valores com nome (pot:512,limite:300)."));
    head->addWidget(graphButton_);
    clear_ = new QPushButton(tr("Limpar"));
    clear_->setToolTip(tr("Apaga o texto e o gráfico deste chip. O programa continua."));
    head->addWidget(clear_);
    v->addLayout(head);

    auto* split = new QSplitter(Qt::Horizontal);
    view_ = new QPlainTextEdit;
    view_->setReadOnly(true);
    view_->setFont(QFont(QStringLiteral("monospace")));
    graph_ = new WaveformView;
    graph_->setPlaceholder(tr("O gráfico aparece quando o programa escreve linhas com números,\ncomo 512 ou pot:512,limite:300."));
    split->addWidget(view_);
    split->addWidget(graph_);
    split->setStretchFactor(0, 2);
    split->setStretchFactor(1, 3);
    split->setChildrenCollapsible(false);
    v->addWidget(split, 1);

    auto* row = new QHBoxLayout;
    input_ = new QLineEdit;
    input_->installEventFilter(this);
    row->addWidget(input_, 1);
    ending_ = new QComboBox;
    ending_->addItem(tr("Nova linha (\\n)"), QByteArray("\n"));
    ending_->addItem(tr("Retorno (\\r)"), QByteArray("\r"));
    ending_->addItem(tr("Os dois (\\r\\n)"), QByteArray("\r\n"));
    ending_->addItem(tr("Sem fim de linha"), QByteArray());
    ending_->setToolTip(tr("O que vai depois do texto. É assim que o programa sabe que a linha acabou."));
    ending_->setCurrentIndex(std::clamp(QSettings().value(QStringLiteral("serial/ending"), 0).toInt(), 0, 3));
    row->addWidget(ending_);
    send_ = new QPushButton(tr("Enviar"));
    row->addWidget(send_);
    v->addLayout(row);

    connect(chips_, &QComboBox::currentIndexChanged, this, &SerialPanel::showPort);
    connect(input_, &QLineEdit::returnPressed, this, &SerialPanel::send);
    connect(send_, &QPushButton::clicked, this, &SerialPanel::send);
    connect(clear_, &QPushButton::clicked, this, &SerialPanel::clearShown);
    connect(ending_, &QComboBox::activated, this, [](int i) { QSettings().setValue(QStringLiteral("serial/ending"), i); });
    connect(span_, &QComboBox::activated, this, &SerialPanel::drawGraph);
    connect(pause_, &QPushButton::toggled, this, [this](bool on) {
        if (!on) drawGraph();
    });
    const auto showGraph = [this, split](bool on) {
        for (QWidget* w : {static_cast<QWidget*>(graph_), static_cast<QWidget*>(span_), static_cast<QWidget*>(pause_)}) w->setVisible(on);
        if (!on) return;
        split->setSizes({400, 600});
        drawGraph();
    };
    graphButton_->setChecked(QSettings().value(QStringLiteral("serial/graph"), false).toBool());
    showGraph(graphButton_->isChecked());
    connect(graphButton_, &QPushButton::toggled, this, [showGraph](bool on) {
        QSettings().setValue(QStringLiteral("serial/graph"), on);
        showGraph(on);
    });
    // Ten drawings a second are enough for the eye.
    redraw_ = new QTimer(this);
    redraw_->setInterval(100);
    connect(redraw_, &QTimer::timeout, this, [this] {
        if (graphStale_ && graph_->isVisible() && !pause_->isChecked()) drawGraph();
    });
    redraw_->start();
    updateState();
}

SerialPanel::Port& SerialPanel::port(const QString& chip) {
    auto& p = ports_[chip];
    if (!p) {
        p = std::make_unique<Port>();
        p->document = new QTextDocument(this);
        p->document->setDocumentLayout(new QPlainTextDocumentLayout(p->document));
        p->document->setDefaultFont(view_->font());
        p->document->setMaximumBlockCount(kMaxLines);
        p->document->setUndoRedoEnabled(false);
    }
    return *p;
}

void SerialPanel::begin(const QStringList& chips, bool live) {
    const QString before = chip();
    reset();
    for (const QString& c : chips) port(c);
    {
        const QSignalBlocker quiet(chips_);
        chips_->addItems(chips);
        chips_->setCurrentIndex(std::max(0, int(chips.indexOf(before))));
    }
    chips_->setVisible(chips.size() > 1);
    live_ = live && !chips.isEmpty();
    showPort();
}

void SerialPanel::end() {
    live_ = false;
    updateState();
}

void SerialPanel::reset() {
    live_ = anyText_ = graphStale_ = false;
    pause_->setChecked(false);
    view_->setDocument(nullptr); // one of its own, before the others go
    for (auto& [name, p] : ports_) delete p->document;
    ports_.clear();
    const QSignalBlocker quiet(chips_);
    chips_->clear();
    chips_->hide();
    graph_->clear();
    updateState();
}

void SerialPanel::receive(const QString& reference, double time, const std::string& bytes) {
    const auto it = ports_.find(reference);
    if (it == ports_.end()) return;
    Port& p = *it->second;
    const std::string clean = p.filter.clean(bytes);
    if (clean.empty()) return;
    const QString text = p.decoder.decode(QByteArrayView(clean.data(), qsizetype(clean.size())));
    // Follows the end, unless the person went up to read.
    const bool shown = reference == chip();
    QScrollBar* bar = view_->verticalScrollBar();
    const bool follow = shown && bar->value() >= bar->maximum() - 1;
    QTextCursor c(p.document);
    c.movePosition(QTextCursor::End);
    if (c.block().length() > kMaxColumns) c.insertText(QStringLiteral("\n"));
    c.insertText(text);
    if (follow) bar->setValue(bar->maximum());
    if (!anyText_) {
        anyText_ = true;
        updateState();
    }
    if (p.series.add(time, clean) && shown) graphStale_ = true;
}

QString SerialPanel::chip() const { return chips_->currentText(); }

void SerialPanel::showChip(const QString& reference) {
    if (const int i = chips_->findText(reference); i >= 0) chips_->setCurrentIndex(i);
}

QString SerialPanel::text() const { return view_->toPlainText(); }

WaveformView* SerialPanel::graph() {
    if (graphStale_ && !pause_->isChecked()) drawGraph();
    return graph_;
}

void SerialPanel::showPort() {
    if (const auto it = ports_.find(chip()); it != ports_.end()) {
        view_->setDocument(it->second->document);
        view_->verticalScrollBar()->setValue(view_->verticalScrollBar()->maximum());
    }
    drawGraph();
    updateState();
}

void SerialPanel::clearShown() {
    const auto it = ports_.find(chip());
    if (it == ports_.end()) return;
    it->second->document->clear();
    it->second->series.clear();
    drawGraph();
}

void SerialPanel::send() {
    if (!live_) return;
    const QString text = input_->text();
    const QByteArray bytes = text.toUtf8() + ending_->currentData().toByteArray();
    if (bytes.isEmpty()) return;
    if (!text.isEmpty() && (history_.isEmpty() || history_.last() != text)) history_ << text;
    historyAt_ = int(history_.size());
    input_->clear();
    emit typed(chip(), bytes);
}

bool SerialPanel::eventFilter(QObject* o, QEvent* e) {
    if (o == input_ && e->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(e)->key();
        if (key == Qt::Key_Up || key == Qt::Key_Down) {
            historyAt_ = std::clamp(historyAt_ + (key == Qt::Key_Up ? -1 : 1), 0, int(history_.size()));
            input_->setText(history_.value(historyAt_));
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void SerialPanel::drawGraph() {
    graphStale_ = false;
    const auto it = ports_.find(chip());
    if (it == ports_.end() || it->second->series.times().size() < 2) {
        graph_->clear();
        return;
    }
    const auto& series = it->second->series;
    const auto& t = series.times();
    const double span = span_->currentData().toDouble();
    const auto first = span > 0 ? std::lower_bound(t.begin(), t.end(), t.back() - span) - t.begin() : std::ptrdiff_t(0);
    QVector<WaveformView::Trace> traces;
    for (const auto& c : series.curves())
        traces << WaveformView::Trace{c.label.empty() ? tr("Valor %1").arg(c.position) : QString::fromStdString(c.label), QString(),
                                      SchematicView::channelColor(int(traces.size())), QVector<double>(c.y.begin() + first, c.y.end())};
    graph_->setData(QVector<double>(t.begin() + first, t.end()), QStringLiteral("s"), std::move(traces));
}

void SerialPanel::updateState() {
    input_->setEnabled(live_);
    send_->setEnabled(live_);
    input_->setPlaceholderText(live_ ? tr("Digite aqui e aperte Enter para mandar ao programa")
                                     : tr("Para mandar texto ao programa, aperte Rodar no modo interativo"));
    view_->setPlaceholderText(ports_.empty() ? tr("O que o programa do chip escreve na serial aparece aqui.")
                                             : tr("O programa ainda não escreveu nada na serial."));
}

} // namespace simc::ui

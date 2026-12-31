// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "BoardPage.h"

#include "BoardCurrents.h"

#include "Board3DWindow.h"
#include "BoardExport.h"
#include "BoardText.h"
#include "DiagnosticText.h"
#include "BoardView.h"
#include "EditorDocument.h"
#include "FootprintDialog.h"
#include "FootprintGallery.h"
#include "FootprintPicker.h"
#include "Icons.h"
#include "MillDialog.h"
#include "OutlineCommands.h"
#include "Project.h"
#include "Theme.h"
#include "UiText.h"

#include "simc/core/Units.h"
#include "simc/pcb/BoardShape.h"
#include "simc/pcb/CurrentWidth.h"
#include "simc/pcb/Placement.h"

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QCollator>
#include <QComboBox>

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace simc::ui {

using namespace pcb;

namespace {

QDoubleSpinBox* lengthBox(double least, double most, double step) {
    auto* box = new QDoubleSpinBox;
    box->setDecimals(2);
    box->setRange(least, most);
    box->setSingleStep(step);
    box->setSuffix(QStringLiteral(" mm"));
    box->setButtonSymbols(QAbstractSpinBox::NoButtons);
    // One change of the board for each value, not for each digit.
    box->setKeyboardTracking(false);
    return box;
}

QLabel* label(const QString& text, const char* name) {
    auto* l = new QLabel(text);
    l->setObjectName(QLatin1String(name));
    l->setWordWrap(true);
    return l;
}

QString joined(const std::vector<std::string>& names) {
    QStringList l;
    for (const auto& n : names) l << QString::fromStdString(n);
    return l.join(QStringLiteral(", "));
}

bool isCopper(const BoardRef& r) { return r.type == BoardItem::Track || r.type == BoardItem::Via; }

} // namespace

BoardPage::BoardPage(EditorDocument* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    view_ = new BoardView(doc);
    auto* page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(0);
    buildToolBar(page);

    notice_ = label({}, "infoBox");
    notice_->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    connect(notice_, &QLabel::linkActivated, this, [this] { notice_->hide(); });
    notice_->hide();
    page->addWidget(notice_);

    side_ = new QTabWidget;
    selected_ = new QWidget;
    new QVBoxLayout(selected_);
    auto scroll = [](QWidget* w) {
        auto* s = new QScrollArea;
        s->setFrameShape(QFrame::NoFrame);
        s->setWidgetResizable(true);
        s->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        s->setWidget(w);
        return s;
    };
    side_->addTab(scroll(selected_), tr("Seleção"));
    side_->addTab(scroll(buildRules()), tr("Regras"));
    issues_ = new QListWidget;
    issues_->setWordWrap(true);
    issues_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    issues_->setObjectName("boardIssues");
    side_->addTab(issues_, tr("Avisos"));
    side_->addTab(scroll(buildCurrents()), tr("Corrente"));
    side_->setTabToolTip(3, tr("Largura das trilhas pela corrente que passa nelas"));
    side_->setMinimumWidth(270);
    connect(issues_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        const int i = item->data(Qt::UserRole).toInt();
        if (i < 0 || i >= int(view_->issues().size())) return;
        const BoardIssue issue = view_->issues()[i];
        view_->highlight(issue.code == BoardIssueCode::NotRouted || issue.code == BoardIssueCode::NoConnector ? issue.a : std::string());
        view_->showSpot(issue.at);
    });

    auto* commands = buildCommandLine();
    page->addWidget(buildOutlineBar());
    auto* split = new QSplitter;
    auto* left = new QWidget;
    auto* column = new QVBoxLayout(left);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(view_, 1);
    column->addWidget(commands);
    split->addWidget(left);
    split->addWidget(side_);
    split->setStretchFactor(0, 1);
    split->setSizes({1000, 290});
    split->setCollapsible(0, false);
    page->addWidget(split, 1);

    auto* bar = new QWidget;
    bar->setObjectName("boardStatus");
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(10, 4, 10, 4);
    status_ = new QLabel;
    status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    row->addWidget(status_, 1);
    progress_ = new QProgressBar;
    progress_->setRange(0, 100);
    progress_->setFixedWidth(200);
    stop_ = new QPushButton(tr("Parar"));
    connect(stop_, &QPushButton::clicked, this, [this] {
        if (cancel_) *cancel_ = true;
    });
    cursor_ = new QLabel;
    cursor_->setObjectName("coordLabel");
    links_ = new QLabel;
    links_->setObjectName("boardLinks");
    row->addWidget(progress_);
    row->addWidget(stop_);
    row->addWidget(cursor_);
    row->addWidget(links_);
    progress_->hide();
    stop_->hide();
    page->addWidget(bar);

    connect(view_, &BoardView::selectionChanged, this, [this] {
        // Later: this may come from one of the widgets it replaces.
        if (std::exchange(selectionDue_, true)) return;
        QTimer::singleShot(0, this, [this] {
            selectionDue_ = false;
            refreshSelection();
        });
    });
    connect(view_, &BoardView::checked, this, [this] {
        refreshIssues();
        refreshRules();
        refreshCurrents();
    });
    connect(view_, &BoardView::hint, this, [this](const QString& t) { say(t); });
    connect(view_, &BoardView::toolChanged, this, [this] {
        selectTool_->setChecked(view_->tool() == BoardView::Tool::Select);
        trackTool_->setChecked(view_->tool() == BoardView::Tool::Track);
        widthAction_->setVisible(view_->tool() == BoardView::Tool::Track);
        fitToolBar();
        if (view_->tool() == BoardView::Tool::Select) say({});
    });
    connect(view_, &BoardView::sideChanged, this, [this] {
        top_->setChecked(view_->side() == Side::Top);
        bottom_->setChecked(view_->side() == Side::Bottom);
        showTop_->setChecked(view_->sideVisible(Side::Top));
        showBottom_->setChecked(view_->sideVisible(Side::Bottom));
        top_->setEnabled(doc_->board().rules.hasCopper(Side::Top));
        bottom_->setEnabled(doc_->board().rules.hasCopper(Side::Bottom));
    });
    connect(view_, &BoardView::cursorMoved, this, [this](Pt p) {
        if (view_->drawsOutline()) { // as it is typed
            const QPointF q = commands_->typedAt(p);
            cursor_->setText(QStringLiteral("x %1 · y %2").arg(BoardWords::millimetres(mm(q.x()), 1), BoardWords::millimetres(mm(q.y()), 1)));
            return;
        }
        const Pt q = p - Pt{doc_->board().outline.x0, doc_->board().outline.y0};
        cursor_->setText(QStringLiteral("x %1 · y %2").arg(BoardWords::millimetres(q.x, 1), BoardWords::millimetres(q.y, 1)));
    });
    connect(view_, &BoardView::textRequested, this, &BoardPage::addText);
    connect(view_, &BoardView::contextRequested, this, &BoardPage::contextMenu);
    connect(view_, &BoardView::cornerRequested, this, &BoardPage::editCorner);
    connect(view_, &BoardView::sideRequested, this, &BoardPage::editSide);
    connect(view_, &BoardView::editRequested, this, [this](BoardRef) { side_->setCurrentIndex(0); });

    doc_ = nullptr;
    setDocument(doc);
}

BoardPage::~BoardPage() { stopWork(); }

void BoardPage::setDocument(EditorDocument* doc) {
    if (doc == doc_) return;
    stopWork();
    if (doc_) disconnect(doc_->boardStack(), nullptr, this, nullptr);
    doc_ = doc;
    view_->setDocument(doc);
    commands_->setDocument(doc);
    if (solid_) solid_->setDocument(doc);
    QUndoStack* stack = doc_->boardStack();
    connect(stack, &QUndoStack::canUndoChanged, undo_, &QAction::setEnabled);
    connect(stack, &QUndoStack::canRedoChanged, redo_, &QAction::setEnabled);
    connect(stack, &QUndoStack::undoTextChanged, this, [this](const QString& t) { undo_->setToolTip(tr("Desfazer: %1 (Ctrl+Z)").arg(t)); });
    undo_->setEnabled(stack->canUndo());
    redo_->setEnabled(stack->canRedo());
    notice_->hide();
    say({});
    refreshAll();
}

void BoardPage::refreshAll() {
    refreshRules();
    refreshCurrents();
    refreshIssues();
    refreshSelection();
}

void BoardPage::say(const QString& text, bool important) {
    status_->setText(text);
    status_->setToolTip(text);
    if (!important) return;
    notice_->setText(text.toHtmlEscaped().replace('\n', QLatin1String("<br>")) + QStringLiteral(" &nbsp;<a href='x' style='color:%1'>%2</a>").arg(themed(0x8fb8ff).name(), tr("Entendi")));
    notice_->show();
}

// --- the outline by commands ------------------------------------------------------

QWidget* BoardPage::buildCommandLine() {
    commands_ = new OutlineCommands(view_, this);
    commandLine_ = new QWidget;
    commandLine_->setObjectName("boardStatus");
    auto* l = new QVBoxLayout(commandLine_);
    l->setContentsMargins(10, 5, 10, 5);
    l->setSpacing(3);
    auto* answer = new QLabel;
    answer->setObjectName("commandAnswer");
    answer->setWordWrap(true);
    const QString usual = tr("Clique ou digite: 50 anda na direção do mouse, @50,20 anda para o lado e para cima, 50<90 usa o ângulo. F8 trava reto, ? mostra os comandos.");
    answer->setText(usual);
    l->addWidget(answer);
    auto* row = new QHBoxLayout;
    auto* asks = new QLabel;
    asks->setObjectName("commandPrompt");
    command_ = new QLineEdit;
    command_->setObjectName("commandLine");
    command_->setToolTip(tr("30,20 é um ponto a partir do canto de baixo à esquerda. @30,20 e 50<90 partem do último ponto. Só 50 anda 50 mm na direção do mouse."));
    command_->installEventFilter(this);
    row->addWidget(asks);
    row->addWidget(command_, 1);
    l->addLayout(row);
    const auto refresh = [this, asks] { asks->setText(commands_->prompt()); };
    connect(commands_, &OutlineCommands::changed, this, [this, answer, usual, refresh] {
        const QString help = commands_->help();
        answer->setStyleSheet({});
        answer->setText(help.isEmpty() ? usual : help);
        refresh();
    });
    connect(commands_, &OutlineCommands::said, this, [answer](const QString& text, bool problem) {
        answer->setStyleSheet(problem ? QStringLiteral("color:%1").arg(themed(0xff7b72).name()) : QString());
        answer->setText(text);
    });
    connect(view_, &BoardView::typed, this, [this](const QString& text) {
        if (text == QLatin1String("\n")) return runCommand();
        command_->setFocus();
        command_->insert(text);
    });
    connect(view_, &BoardView::toolChanged, this, [this] {
        command_->clear();
        commandLine_->setVisible(view_->drawsOutline());
    });
    refresh();
    commandLine_->hide();
    return commandLine_;
}

// The same commands as buttons, above the board while the outline is drawn.
QWidget* BoardPage::buildOutlineBar() {
    outlineBar_ = new QWidget;
    outlineBar_->setObjectName("outlineBar");
    auto* l = new QHBoxLayout(outlineBar_);
    l->setContentsMargins(4, 4, 4, 3);
    l->setSpacing(2);
    const auto button = [&](const char* command, const QString& name, const QString& icon, const QString& tip, bool large) {
        auto* b = new QToolButton;
        b->setObjectName(QStringLiteral("outline%1").arg(command));
        b->setText(name);
        b->setIcon(lineIcon(icon));
        b->setIconSize(large ? QSize(28, 28) : QSize(16, 16));
        b->setToolButtonStyle(large ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonTextBesideIcon);
        b->setSizePolicy(QSizePolicy::Expanding, large ? QSizePolicy::Expanding : QSizePolicy::Fixed);
        b->setToolTip(QStringLiteral("%1 (%2)").arg(tip, command));
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QToolButton::clicked, this, [this, command] {
            command_->clear();
            commands_->begin(command);
            markCommand();
            view_->setFocus();
        });
        outlineButtons_[command] = b;
        return b;
    };
    const auto group = [&](const QString& title, QLayout* inside) {
        auto* box = new QVBoxLayout;
        box->setSpacing(1);
        box->addLayout(inside, 1);
        auto* name = label(title, "hint");
        name->setAlignment(Qt::AlignCenter);
        box->addWidget(name);
        l->addLayout(box);
    };
    const auto line = [&] {
        auto* f = new QFrame;
        f->setFrameShape(QFrame::VLine);
        f->setStyleSheet(QStringLiteral("color:%1").arg(themed(0x263043).name()));
        l->addWidget(f);
    };

    auto* draw = new QHBoxLayout;
    draw->setSpacing(1);
    draw->addWidget(button("L", tr("Linha"), "outline-line", tr("Linhas, uma depois da outra. Segure o botão para riscar à mão livre"), true));
    draw->addWidget(button("A", tr("Arco"), "outline-arc", tr("Arco que continua na direção do lado de antes"), true));
    draw->addWidget(button("REC", tr("Retângulo"), "outline-rectangle", tr("Retângulo por dois cantos"), true));
    draw->addWidget(button("C", tr("Círculo"), "outline-circle", tr("Círculo por centro e raio"), true));
    group(tr("Desenhar"), draw);
    line();
    auto* change = new QGridLayout;
    change->setSpacing(1);
    // Two that make one board of many figures come first.
    change->addWidget(button("TR", tr("Cortar"), "outline-trim", tr("Corta o pedaço de linha em que você clicar, até onde outra linha cruza"), true), 0, 0, 2, 1);
    change->addWidget(button("EX", tr("Estender"), "outline-extend", tr("Leva a ponta da linha até a próxima linha no caminho"), true), 0, 1, 2, 1);
    change->addWidget(button("M", tr("Mover"), "move", tr("Move uma figura. As peças ficam onde estão"), false), 0, 2);
    change->addWidget(button("RO", tr("Girar"), "rotate", tr("Gira uma figura pelo ângulo que você digitar"), false), 0, 3);
    change->addWidget(button("F", tr("Arredondar"), "outline-fillet", tr("Arredonda os cantos em que você clicar"), false), 0, 4);
    change->addWidget(button("E", tr("Apagar"), "outline-erase", tr("Apaga só a figura ou a linha em que você clicar"), false), 0, 5);
    change->addWidget(button("MI", tr("Espelhar"), "mirror", tr("Espelha uma figura por um eixo de dois pontos"), false), 1, 2);
    change->addWidget(button("SC", tr("Escala"), "outline-scale", tr("Aumenta ou diminui uma figura"), false), 1, 3);
    change->addWidget(button("CHA", tr("Chanfrar"), "outline-chamfer", tr("Corta na diagonal os cantos em que você clicar"), false), 1, 4);
    auto* clear = button("DEL", tr("Apagar tudo"), "delete", tr("Apaga o contorno e todas as figuras, para começar numa tela vazia"), false);
    auto* undo = button("U", tr("Voltar"), "undo", tr("Volta o último ponto, ou desfaz o último comando"), false);
    auto* redo = button("REDO", tr("Refazer"), "redo", tr("Refaz o que foi desfeito"), false);
    for (auto* b : {clear, undo, redo}) b->setCheckable(false);
    for (auto* b : {undo, redo}) b->setToolButtonStyle(Qt::ToolButtonIconOnly);
    change->addWidget(clear, 1, 5);
    change->addWidget(undo, 0, 6);
    change->addWidget(redo, 1, 6);
    group(tr("Modificar"), change);
    line();
    auto* end = new QHBoxLayout;
    outlineEnd_ = new QToolButton;
    outlineEnd_->setObjectName("outlineEnd");
    outlineEnd_->setIcon(lineIcon("outline-close"));
    outlineEnd_->setIconSize({28, 28});
    outlineEnd_->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    outlineEnd_->setAutoRaise(true);
    outlineEnd_->setFocusPolicy(Qt::NoFocus);
    outlineEnd_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    connect(outlineEnd_, &QToolButton::clicked, this, [this] {
        if (view_->pen().size() >= 3) view_->closePen();
        else view_->setTool(BoardView::Tool::Select);
        view_->setFocus();
    });
    end->addWidget(outlineEnd_);
    group(tr("Terminar"), end);
    l->addStretch(1);

    connect(commands_, &OutlineCommands::changed, this, &BoardPage::markCommand);
    connect(view_, &BoardView::toolChanged, this, [this] {
        outlineBar_->setVisible(view_->drawsOutline());
        outlineTool_->setChecked(view_->drawsOutline());
    });
    markCommand();
    outlineBar_->hide();
    return outlineBar_;
}

// The button of the command in hand stays down.
void BoardPage::markCommand() {
    const QString active = commands_->active();
    for (const auto& [command, b] : outlineButtons_)
        if (b->isCheckable()) b->setChecked(command == active);
    const bool closes = view_->pen().size() >= 3;
    outlineEnd_->setText(closes ? tr("Fechar figura") : tr("Pronto"));
    outlineEnd_->setToolTip(closes ? tr("Liga o último ponto ao primeiro (C). Enter termina com a linha aberta") : tr("Volta para as peças (Esc)"));
}

void BoardPage::runCommand() {
    const QString text = command_->text();
    command_->clear();
    commands_->run(text);
}

bool BoardPage::eventFilter(QObject* o, QEvent* e) {
    if (o != command_ || e->type() != QEvent::KeyPress) return QWidget::eventFilter(o, e);
    switch (static_cast<QKeyEvent*>(e)->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space: runCommand(); return true;
    case Qt::Key_F8: view_->setOrtho(!view_->ortho()); return true;
    case Qt::Key_Escape:
        if (command_->text().isEmpty() && !commands_->giveUp()) {
            view_->setFocus();
            view_->cancel();
        }
        command_->clear();
        return true;
    case Qt::Key_Backspace:
        if (!command_->text().isEmpty()) return false;
        view_->penUndo();
        return true;
    default: return false;
    }
}

// --- tool bar ------------------------------------------------------------------

void BoardPage::buildToolBar(QVBoxLayout* page) {
    auto* bar = new QToolBar;
    bar->setObjectName("boardBar");
    bar->setIconSize({20, 20});
    toolBar_ = bar;
    page->addWidget(bar);

    auto action = [&](const QString& text, const QString& icon, const QString& tip, auto fn) {
        QAction* a = bar->addAction(text, this, fn);
        if (!icon.isEmpty()) a->setIcon(lineIcon(icon));
        a->setToolTip(tip);
        return a;
    };
    auto menuButton = [&](const QString& text, const QString& tip) {
        auto* b = new QToolButton;
        b->setText(text);
        b->setToolTip(tip);
        b->setPopupMode(QToolButton::InstantPopup);
        auto* m = new QMenu(b);
        m->setToolTipsVisible(true);
        b->setMenu(m);
        bar->addWidget(b);
        return m;
    };

    QAction* back = action(tr("← Esquema"), {}, tr("Voltar para o desenho do circuito (F6)"), [this] { emit backRequested(); });
    back->setObjectName("boardBack");
    bar->addSeparator();
    selectTool_ = action(tr("Selecionar"), QStringLiteral("select"), tr("Selecionar e mover (S)"), [this] { view_->setTool(BoardView::Tool::Select); });
    trackTool_ = action(tr("Trilha"), QStringLiteral("wire"),
                        tr("Desenhar trilha (W): clique no pino, clique nos cantos e termine em outro pino.\n"
                           "V põe uma via e troca de face, Espaço muda o canto, Backspace volta um canto."),
                        [this] { view_->setTool(BoardView::Tool::Track); });
    outlineTool_ = action(tr("Contorno"), QStringLiteral("outline"), tr("Desenhar ou mexer no contorno da placa (C)"), [this] {
        view_->setTool(view_->drawsOutline() ? BoardView::Tool::Select : BoardView::Tool::Outline);
        view_->setFocus();
    });
    outlineTool_->setObjectName("outlineTool");
    for (QAction* a : {selectTool_, trackTool_, outlineTool_}) a->setCheckable(true);
    selectTool_->setChecked(true);
    auto* width = new QComboBox;
    width->setObjectName("trackWidth");
    width->setToolTip(tr("Largura da trilha que você vai desenhar.\nAutomática: a das regras, ou a que a corrente pede, se for maior."));
    width->addItem(tr("Largura automática"), 0);
    for (int w : {200, 250, 300, 400, 500, 800, 1000, 1500, 2000, 3000}) width->addItem(BoardWords::millimetres(w), w);
    connect(width, &QComboBox::currentIndexChanged, this, [this, width] { view_->setTrackWidth(width->currentData().toInt()); });
    widthAction_ = bar->addWidget(width);
    widthAction_->setVisible(false);

    auto* group = new QActionGroup(this);
    for (Side s : {Side::Top, Side::Bottom}) {
        QPixmap dot(16, 16);
        dot.fill(themed(s == Side::Top ? 0xe2574c : 0x3f86f0));
        QAction* a = bar->addAction(QIcon(dot), BoardWords::side(s), this, [this, s] { view_->setSide(s); });
        a->setToolTip(tr("Face onde a trilha é desenhada (V troca)"));
        a->setCheckable(true);
        group->addAction(a);
        (s == Side::Top ? top_ : bottom_) = a;
        if (auto* b = qobject_cast<QToolButton*>(bar->widgetForAction(a))) b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    bar->addSeparator();
    onSelection_ = {action(tr("Girar"), QStringLiteral("rotate"), tr("Girar 90° (R)"), [this] { view_->rotateSelection(); }),
                    action(tr("Outro lado"), QStringLiteral("mirror"), tr("Passar para o outro lado da placa (F)"), [this] { view_->flipSelection(); }),
                    action(tr("Apagar"), QStringLiteral("delete"), tr("Apagar (Del)"), [this] { view_->deleteSelection(); })};
    undo_ = action(tr("Desfazer"), QStringLiteral("undo"), tr("Desfazer (Ctrl+Z)"), [this] { doc_->boardStack()->undo(); });
    redo_ = action(tr("Refazer"), QStringLiteral("redo"), tr("Refazer (Ctrl+Shift+Z)"), [this] { doc_->boardStack()->redo(); });
    undo_->setShortcut(QKeySequence::Undo);
    redo_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z));
    auto* all = new QAction(this);
    all->setShortcut(QKeySequence::SelectAll);
    connect(all, &QAction::triggered, this, [this] {
        const Board& b = doc_->board();
        std::set<BoardRef> items;
        for (const auto& p : b.parts) items.insert({BoardItem::Part, p.id});
        for (const auto& t : b.tracks) items.insert({BoardItem::Track, t.id});
        for (const auto& v : b.vias) items.insert({BoardItem::Via, v.id});
        for (const auto& t : b.texts) items.insert({BoardItem::Text, t.id});
        view_->select(items);
    });
    for (QAction* a : {undo_, redo_, all}) {
        a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        addAction(a);
    }
    bar->addSeparator();

    QAction* make = action(tr("Fazer a placa"), {}, tr("Automático: arruma as peças, desenha todas as trilhas e ajusta o tamanho da placa"), [this] { makeBoard(); });
    make->setObjectName("makeBoard");
    if (auto* b = bar->widgetForAction(make)) b->setObjectName("makeBoardButton");
    action(tr("Organizar"), {}, tr("Automático: põe perto as peças que se ligam. Peças travadas ficam no lugar. As trilhas são refeitas depois."), [this] { arrange(); });
    QMenu* routes = menuButton(tr("Rotear"), tr("Autorouter: desenha as trilhas sozinho"));
    routes->addAction(tr("Rotear o que falta"), this, [this] { route(); })->setToolTip(tr("As trilhas que já existem ficam como estão."));
    routes->addAction(tr("Rotear tudo de novo"), this, [this] { route({}, true); })->setToolTip(tr("Apaga e refaz as trilhas. As travadas ficam."));
    routes->addSeparator();
    auto* sides = new QActionGroup(this);
    const QString names[] = {tr("Trilhas nas duas faces (both)"), tr("Trilhas só embaixo (bottom)"), tr("Trilhas só em cima (top)")};
    for (int i = 0; i < 3; ++i) {
        QAction* a = routes->addAction(names[i], this, [this, i] { chooseSides(i); });
        a->setCheckable(true);
        a->setToolTip(tr("Onde fica o cobre. Se já houver trilhas, elas são refeitas na hora."));
        sideChoices_[i] = sides->addAction(a);
    }
    routes->addSeparator();
    routes->addAction(tr("Desenhar à mão"), this, [this] { view_->setTool(BoardView::Tool::Track); });
    routes->addAction(tr("Apagar todas as trilhas"), this, [this] {
        doc_->editBoard(tr("Apagar trilhas"), [](Board& b) {
            b.clearRouting(true);
            return true;
        });
    });
    QMenu* add = menuButton(tr("Adicionar"), tr("Conector, furo de parafuso ou texto"));
    add->addAction(tr("Conector…"), this, &BoardPage::addConnector);
    add->addAction(tr("Furo de parafuso (3,2 mm)"), this, [this] { view_->setTool(BoardView::Tool::Hole); });
    add->addAction(tr("Texto"), this, [this] { view_->setTool(BoardView::Tool::Text); });
    QMenu* see = menuButton(tr("Ver"), tr("O que aparece na tela"));
    see->addAction(tr("Placa inteira (Z)"), this, [this] { view_->fitToView(); });
    see->addSeparator();
    showTop_ = see->addAction(tr("Cobre de cima"));
    showBottom_ = see->addAction(tr("Cobre de baixo"));
    for (QAction* a : {showTop_, showBottom_}) {
        a->setCheckable(true);
        a->setChecked(true);
        connect(a, &QAction::triggered, this, [this, a](bool on) { view_->setSideVisible(a == showTop_ ? Side::Top : Side::Bottom, on); });
    }
    QMenu* grid = see->addMenu(tr("Grade"));
    auto* grids = new QActionGroup(grid);
    for (int g : {100, 250, 500, 635, 1270, 2540}) {
        QAction* a = grid->addAction(BoardWords::millimetres(g), this, [this, g] { view_->setGrid(g); });
        a->setCheckable(true);
        a->setChecked(g == view_->grid());
        grids->addAction(a);
    }
    action(tr("3D"), {}, tr("Ver a placa pronta em 3D, com as peças (F7)"), [this] { show3D(); })->setShortcut(Qt::Key_F7);
    QMenu* out = menuButton(tr("Exportar"), tr("Arquivos para fabricar a placa"));
    out->addAction(tr("Para a fábrica (Gerber, .zip)…"), this, [this] { exportAs(Export::Factory); });
    out->addAction(tr("Para fazer em casa (PDF em tamanho real)…"), this, [this] { exportAs(Export::Home); });
    out->addAction(tr("Para fresar numa CNC (G-code)…"), this, [this] { millBoard(); });
    out->addAction(tr("Lista de peças (.csv)…"), this, [this] { exportAs(Export::Parts); });
    for (auto* b : bar->findChildren<QToolButton*>()) b->setFocusPolicy(Qt::NoFocus);
}

Board3DWindow* BoardPage::show3D() {
    if (!solid_) {
        solid_ = new Board3DWindow(doc_, this);
        connect(solid_, &Board3DWindow::partClicked, this, [this](int part) {
            if (doc_->board().part(part)) view_->select({{BoardItem::Part, part}});
        });
    }
    solid_->show();
    solid_->raise();
    solid_->activateWindow();
    return solid_;
}

// On a narrow window, what also has a key and is in the menu of the part
// leaves room for the rest.
void BoardPage::fitToolBar() {
    auto fits = [this](bool all) {
        for (QAction* a : onSelection_) a->setVisible(all);
        toolBar_->layout()->invalidate();
        return toolBar_->sizeHint().width() <= width();
    };
    if (!fits(true)) fits(false);
}

void BoardPage::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    fitToolBar();
}

// --- what the drawing has ---------------------------------------------------------

void BoardPage::enter() {
    const bool first = !doc_->board().started;
    Board b = doc_->board();
    const SyncReport r = syncBoard(b, doc_->schematic(), info_);
    if (first) {
        b.fitOutline(mm(5));
        doc_->setBoard(std::move(b));
        view_->fitToView();
    } else if (r.changed()) {
        doc_->editBoard(tr("Trazer as mudanças do esquema"), [&](Board& target) {
            target = std::move(b);
            return true;
        });
    }
    QStringList lines;
    if (!first) {
        if (!r.added.empty()) lines << tr("Entraram na placa: %1.").arg(joined(r.added));
        if (!r.removed.empty()) lines << tr("Saíram da placa: %1.").arg(joined(r.removed));
        if (r.netsChanged && r.added.empty() && r.removed.empty()) lines << tr("As ligações mudaram no esquema. Confira as linhas amarelas.");
    }
    if (!r.ideal.empty() && (first || r.changed()))
        lines << tr("Ficaram fora: %1. São blocos lógicos ideais, que não dizem qual chip de verdade usar.").arg(joined(r.ideal));
    if (doc_->board().parts.empty()) lines << tr("Este circuito ainda não tem peças para montar. Desenhe no esquema e volte aqui.");
    if (lines.isEmpty()) notice_->hide();
    else say(lines.join('\n'), true);
    refreshAll();
    view_->setFocus();
}

QString BoardPage::netLabel(const std::string& net) const { return QString::fromStdString(doc_->board().netName(net)); }

QComboBox* BoardPage::netBox(const std::string& current, const QString& none) const {
    auto* box = new QComboBox;
    box->addItem(none, QString());
    for (const auto& [net, name] : doc_->board().netNames) box->addItem(QString::fromStdString(name), QString::fromStdString(net));
    box->setCurrentIndex(std::max(0, box->findData(QString::fromStdString(current))));
    return box;
}

// --- selection -----------------------------------------------------------------------

void BoardPage::refreshSelection() {
    const Board& b = doc_->board();
    const auto& sel = view_->selection();
    for (QAction* a : onSelection_) a->setEnabled(!sel.empty());

    auto* l = static_cast<QVBoxLayout*>(selected_->layout());
    const QString focus = selected_->focusWidget() && selected_->focusWidget()->hasFocus() ? selected_->focusWidget()->objectName() : QString();
    const std::function<void(QLayout*)> clear = [&](QLayout* from) {
        while (QLayoutItem* i = from->takeAt(0)) {
            if (QWidget* w = i->widget()) {
                w->hide();
                w->deleteLater();
            } else if (i->layout()) {
                clear(i->layout());
            }
            delete i;
        }
    };
    clear(l);

    filling_ = true;
    if (sel.empty()) {
        l->addWidget(label(tr("Como fazer a placa"), "panelTitle"));
        const QString steps[] = {
            tr("<b>1. Arrume as peças.</b> Arraste à mão (R gira, F passa para o outro lado) ou clique em <b>Organizar</b>."),
            tr("<b>2. Ligue os pinos.</b> As linhas amarelas mostram o que falta. Use <b>Trilha</b> para desenhar à mão ou <b>Rotear</b> para o automático. Dá para misturar os dois."),
            tr("<b>3. Confira.</b> A aba <b>Avisos</b> diz o que está errado e onde."),
            tr("<b>4. Exporte.</b> Gerber para a fábrica ou PDF em tamanho real para fazer em casa."),
            tr("Com pressa? <b>Fazer a placa</b> faz os passos 1 e 2 sozinho.")};
        for (const QString& s : steps) l->addWidget(label(s, "boardStep"));
    } else if (std::all_of(sel.begin(), sel.end(), isCopper)) {
        editCopper(l);
    } else if (sel.size() == 1) {
        const BoardRef r = *sel.begin();
        if (r.type == BoardItem::Part) editPart(l, *b.part(r.id));
        else
            for (const auto& t : b.texts)
                if (t.id == r.id) editText(l, t);
    } else {
        const auto parts = std::count_if(sel.begin(), sel.end(), [](const BoardRef& r) { return r.type == BoardItem::Part; });
        l->addWidget(label(tr("%n item(ns) selecionado(s)", nullptr, int(sel.size())), "panelTitle"));
        if (parts) {
            auto* lock = new QCheckBox(tr("Travar no lugar"));
            lock->setChecked(std::all_of(sel.begin(), sel.end(), [&](const BoardRef& r) { return r.type != BoardItem::Part || b.part(r.id)->locked; }));
            connect(lock, &QCheckBox::toggled, this, [this](bool on) {
                doc_->editBoard(tr("Travar"), [&](Board& t) {
                    for (const auto& r : view_->selection())
                        if (r.type == BoardItem::Part) t.part(r.id)->locked = on;
                    return true;
                });
            });
            l->addWidget(lock);
            auto* near = new QPushButton(tr("Organizar só estas"));
            near->setObjectName("arrangeThese");
            near->setToolTip(tr("Procura o melhor lugar para as peças escolhidas. As outras não se mexem."));
            connect(near, &QPushButton::clicked, this, [this] {
                std::set<int> only;
                for (const auto& r : view_->selection())
                    if (r.type == BoardItem::Part) only.insert(r.id);
                arrange(std::move(only));
            });
            l->addWidget(near);
            l->addWidget(label(tr("Alinhar"), "sectionTitle"));
            auto* row = new QHBoxLayout;
            for (const bool vertical : {false, true}) {
                auto* button = new QPushButton(vertical ? tr("Em coluna") : tr("Em linha"));
                button->setToolTip(vertical ? tr("Põe as peças na mesma posição horizontal") : tr("Põe as peças na mesma altura"));
                connect(button, &QPushButton::clicked, this, [this, vertical] {
                    doc_->editBoard(tr("Alinhar"), [&](Board& t) {
                        long long sum = 0, n = 0;
                        for (const auto& r : view_->selection())
                            if (r.type == BoardItem::Part) sum += vertical ? t.part(r.id)->pos.x : t.part(r.id)->pos.y, ++n;
                        const Coord g = view_->grid(), to = Coord(std::llround(double(sum) / n / g)) * g;
                        for (const auto& r : view_->selection())
                            if (r.type == BoardItem::Part) {
                                const Pt p = t.part(r.id)->pos;
                                t.movePart(r.id, vertical ? Pt{to - p.x, 0} : Pt{0, to - p.y});
                            }
                        t.refreshNets();
                        return true;
                    });
                });
                row->addWidget(button);
            }
            l->addLayout(row);
        }
    }
    l->addStretch(1);
    filling_ = false;
    if (!focus.isEmpty())
        for (auto* w : selected_->findChildren<QWidget*>(focus))
            if (!w->isHidden()) w->setFocus();
}

void BoardPage::editPart(QVBoxLayout* l, const BoardPart& p) {
    const int id = p.id;
    l->addWidget(label(p.value.empty() ? QString::fromStdString(p.reference)
                                       : QStringLiteral("%1 · %2").arg(QString::fromStdString(p.reference), QString::fromStdString(p.value)),
                       "panelTitle"));
    auto change = [this, id](const QString& step, auto fn) {
        if (filling_) return;
        doc_->editBoard(step, [&](Board& b) {
            if (!b.part(id)) return false;
            fn(b);
            b.refreshNets();
            return true;
        });
    };

    // How it is mounted.
    const std::vector<FootprintChoice> choices = choicesFor(p);
    if (choices.empty() && p.boardOnly) {
        l->addWidget(label(BoardWords::footprint(p.footprint), "help"));
    } else {
        l->addWidget(label(tr("Encapsulamento (footprint)"), "sectionTitle"));
        auto* box = new QComboBox;
        box->setObjectName("footprintBox");
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        int now = -1;
        for (std::size_t i = 0; i < choices.size(); ++i) {
            box->addItem(BoardWords::choice(choices[i]));
            box->setItemData(int(i), BoardWords::choice(choices[i]), Qt::ToolTipRole);
            if (choices[i] == FootprintChoice{p.footprint, p.pins, {}, {}}) now = int(i);
        }
        if (now < 0) {
            now = box->count();
            box->addItem(tr("%1, pinos à sua escolha").arg(BoardWords::footprint(p.footprint)));
        }
        // The ones of the user that have enough pads.
        std::map<int, std::string> own;
        for (const auto& o : own_.ids())
            if (o != p.footprint && makeFootprint(o)->padNumbers().size() >= p.pins.size()) {
                own[box->count()] = o;
                box->addItem(tr("%1 (meu)").arg(BoardWords::footprint(o)));
            }
        const int other = box->count();
        box->addItem(tr("Outro…"));
        box->addItem(tr("Criar ou importar…"));
        box->setCurrentIndex(now);
        box->setToolTip(box->currentText());
        connect(box, &QComboBox::activated, this, [this, id, choices, own, change, now, other](int i) {
            if (i == now) return;
            if (i == other) return chooseFootprint(id);
            if (i > other) return drawFootprint(id);
            if (const auto o = own.find(i); o != own.end()) return useFootprint(id, o->second);
            change(tr("Encapsulamento"), [&](Board& b) { setFootprint(b, id, choices[i]); });
        });
        l->addWidget(box);
        auto* gallery = new QPushButton(tr("Escolher em 3D…"));
        gallery->setObjectName("choose3D");
        gallery->setToolTip(tr("Mostra lado a lado, em 3D, os formatos em que esta peça é vendida."));
        connect(gallery, &QPushButton::clicked, this, [this, ref = p.reference] { chooseIn3D(ref); });
        l->addWidget(gallery);
        auto* row = new QHBoxLayout;
        auto* sheet = new QPushButton(tr("Testar no papel…"));
        sheet->setObjectName("testSheet");
        sheet->setToolTip(tr("PDF da peça em tamanho real: imprima e ponha a peça em cima, antes de fazer a placa."));
        connect(sheet, &QPushButton::clicked, this, [this, id] { saveTestSheet(id); });
        row->addWidget(sheet);
        auto* keep = new QPushButton(tr("Guardar a peça…"));
        keep->setObjectName("keepPart");
        keep->setToolTip(tr("Salva na sua biblioteca o componente com este encapsulamento e esta ordem de pinos."));
        connect(keep, &QPushButton::clicked, this, [this, ref = p.reference] { emit saveToLibraryRequested(QString::fromStdString(ref)); });
        row->addWidget(keep);
        l->addLayout(row);
    }

    // Which pin goes where: the part in the hand of the user decides.
    const Footprint& f = footprintOf(p);
    const auto pads = f.padNumbers();
    if (!pads.empty()) {
        l->addWidget(label(p.boardOnly ? tr("O que sai em cada pino") : tr("Pino do símbolo → furo da placa"), "sectionTitle"));
        auto* table = new QTableWidget(0, 3);
        table->setObjectName("pinTable");
        table->setHorizontalHeaderLabels({tr("Pino"), tr("Furo"), tr("Ligação")});
        table->verticalHeader()->hide();
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->setSelectionMode(QAbstractItemView::NoSelection);
        table->setFocusPolicy(Qt::NoFocus);
        auto fixed = [](const QString& text) {
            auto* i = new QTableWidgetItem(text);
            i->setFlags(Qt::ItemIsEnabled);
            i->setToolTip(text);
            return i;
        };
        if (p.boardOnly) {
            table->hideColumn(0);
            for (const auto& pad : pads) {
                const int row = table->rowCount();
                table->insertRow(row);
                table->setItem(row, 1, fixed(QString::fromStdString(pad)));
                const auto it = p.padNet.find(pad);
                QComboBox* net = netBox(it == p.padNet.end() ? std::string() : it->second, tr("nada"));
                connect(net, &QComboBox::activated, this, [change, net, id, pad] {
                    change(BoardPage::tr("Ligação do conector"), [&](Board& b) { b.part(id)->padNet[pad] = net->currentData().toString().toStdString(); });
                });
                table->setCellWidget(row, 2, net);
            }
        } else {
            // 1, 2, 10 and not 1, 10, 2.
            std::vector<std::pair<std::string, std::string>> pins(p.pins.begin(), p.pins.end());
            QCollator natural;
            natural.setNumericMode(true);
            std::stable_sort(pins.begin(), pins.end(), [&](const auto& a, const auto& b) {
                return natural.compare(QString::fromStdString(a.first), QString::fromStdString(b.first)) < 0;
            });
            for (const auto& [pin, pad] : pins) {
                const int row = table->rowCount();
                table->insertRow(row);
                table->setItem(row, 0, fixed(QString::fromStdString(pin)));
                auto* to = new QTableWidgetItem(QString::fromStdString(pad));
                to->setData(Qt::UserRole, QString::fromStdString(pin));
                to->setToolTip(tr("Dê dois cliques para trocar. Confira a ordem dos pinos no datasheet da sua peça."));
                table->setItem(row, 1, to);
                const auto it = p.padNet.find(pad.substr(0, pad.find(',')));
                table->setItem(row, 2, fixed(it == p.padNet.end() || it->second.empty() ? QStringLiteral("—") : netLabel(it->second)));
            }
            connect(table, &QTableWidget::itemChanged, this, [this, change, id, pads](QTableWidgetItem* item) {
                if (item->column() != 1 || filling_) return;
                const std::string pin = item->data(Qt::UserRole).toString().toStdString();
                std::string to;
                bool good = true;
                for (const QString& one : item->text().split(',', Qt::SkipEmptyParts)) {
                    const std::string pad = one.trimmed().toStdString();
                    good &= std::find(pads.begin(), pads.end(), pad) != pads.end();
                    to += (to.empty() ? "" : ",") + pad;
                }
                if (!good || to.empty()) {
                    say(tr("Esse encapsulamento não tem o furo %1.").arg(item->text()));
                    emit view_->selectionChanged();
                    return;
                }
                change(tr("Ordem dos pinos"), [&](Board& b) {
                    const BoardPart& q = *b.part(id);
                    FootprintChoice c{q.footprint, q.pins, {}, {}};
                    // The pin that was there takes the place of this one.
                    for (auto& [other, pad] : c.pins)
                        if (other != pin && pad == to) pad = c.pins[pin];
                    c.pins[pin] = to;
                    setFootprint(b, id, c);
                });
            });
        }
        table->resizeRowsToContents();
        int height = table->horizontalHeader()->sizeHint().height() + 4;
        for (int i = 0; i < std::min(table->rowCount(), 9); ++i) height += std::max(26, table->rowHeight(i));
        table->setFixedHeight(height);
        l->addWidget(table);
    }

    l->addWidget(label(tr("Posição (do canto de cima da placa)"), "sectionTitle"));
    const Pt corner{doc_->board().outline.x0, doc_->board().outline.y0};
    auto* row = new QHBoxLayout;
    for (const bool vertical : {false, true}) {
        auto* box = lengthBox(-1000, 1000, 0.5);
        box->setPrefix(vertical ? QStringLiteral("y ") : QStringLiteral("x "));
        box->setObjectName(vertical ? "partY" : "partX");
        box->setValue(toMm(vertical ? p.pos.y - corner.y : p.pos.x - corner.x));
        connect(box, &QDoubleSpinBox::valueChanged, this, [change, id, vertical, corner](double v) {
            change(BoardPage::tr("Mover"), [&](Board& b) {
                const Pt at = b.part(id)->pos;
                b.movePart(id, vertical ? Pt{0, corner.y + mm(v) - at.y} : Pt{corner.x + mm(v) - at.x, 0});
            });
        });
        row->addWidget(box);
    }
    l->addLayout(row);
    auto* side = new QComboBox;
    side->addItem(tr("Montada na face de cima"));
    side->addItem(tr("Montada na face de baixo"));
    side->setCurrentIndex(p.side == Side::Top ? 0 : 1);
    connect(side, &QComboBox::activated, this, [change, id](int i) {
        change(BoardPage::tr("Passar para o outro lado"), [&](Board& b) {
            if (int(b.part(id)->side) != i) b.flipPart(id);
        });
    });
    l->addWidget(side);
    auto* locked = new QCheckBox(tr("Travar no lugar"));
    locked->setToolTip(tr("O botão Organizar não mexe nesta peça."));
    locked->setChecked(p.locked);
    connect(locked, &QCheckBox::toggled, this, [change, id](bool on) { change(BoardPage::tr("Travar"), [&](Board& b) { b.part(id)->locked = on; }); });
    l->addWidget(locked);
    auto* name = new QCheckBox(tr("Escrever %1 na placa").arg(QString::fromStdString(p.reference)));
    name->setChecked(p.showReference);
    connect(name, &QCheckBox::toggled, this, [change, id](bool on) { change(BoardPage::tr("Nome na placa"), [&](Board& b) { b.part(id)->showReference = on; }); });
    l->addWidget(name);
}

void BoardPage::editCopper(QVBoxLayout* l) {
    const Board& b = doc_->board();
    const auto& sel = view_->selection();
    std::set<std::string> nets;
    double length = 0;
    int tracks = 0, vias = 0;
    Coord width = 0;
    bool locked = true;
    for (const auto& t : b.tracks)
        if (sel.count({BoardItem::Track, t.id})) {
            nets.insert(t.net);
            length += distance(t.a, t.b);
            width = !tracks || width == t.width ? t.width : -1;
            locked &= t.locked;
            ++tracks;
        }
    for (const auto& v : b.vias)
        if (sel.count({BoardItem::Via, v.id})) {
            nets.insert(v.net);
            locked &= v.locked;
            ++vias;
        }
    l->addWidget(label(tracks ? tr("Trilha") : tr("Via"), "panelTitle"));
    QStringList names;
    for (const auto& n : nets) names << (n.empty() ? tr("sem ligação") : netLabel(n));
    QString about = tr("Ligação: %1").arg(names.join(QStringLiteral(", ")));
    if (tracks) about += QStringLiteral("<br>") + tr("Comprimento: %1").arg(BoardWords::millimetres(length, 1));
    if (tracks && vias) about += QStringLiteral("<br>") + tr("Vias: %1").arg(vias);
    l->addWidget(label(about, "help"));
    if (tracks) {
        l->addWidget(label(tr("Largura"), "sectionTitle"));
        auto* box = lengthBox(0.1, 20, 0.05);
        box->setObjectName("widthBox");
        if (width > 0) box->setValue(toMm(width));
        connect(box, &QDoubleSpinBox::valueChanged, this, [this](double v) {
            if (filling_) return;
            doc_->editBoard(tr("Largura da trilha"), [&](Board& t) {
                for (const auto& r : view_->selection())
                    if (r.type == BoardItem::Track) t.track(r.id)->width = mm(v);
                return true;
            });
        });
        l->addWidget(box);
        if (width > 0) {
            const CurrentRules& c = b.currentRules;
            QString holds = tr("Aguenta cerca de %1, esquentando %2 °C.").arg(UiText::format(currentForWidth(width, c.heating, c.copper), "A", 3)).arg(c.heating);
            if (const double amps = nets.size() == 1 ? b.currentOf(*nets.begin()) : 0; amps > 0) holds += QLatin1Char(' ') + tr("Esta ligação pede %1.").arg(UiText::format(amps, "A", 3));
            auto* about = label(holds, "help");
            about->setObjectName("trackHolds");
            l->addWidget(about);
        }
    }
    auto* lock = new QCheckBox(tr("Travar"));
    lock->setToolTip(tr("\"Rotear tudo de novo\" não apaga o que está travado."));
    lock->setChecked(locked);
    connect(lock, &QCheckBox::toggled, this, [this](bool on) {
        doc_->editBoard(tr("Travar"), [&](Board& t) {
            for (const auto& r : view_->selection()) {
                if (r.type == BoardItem::Track) t.track(r.id)->locked = on;
                if (r.type == BoardItem::Via) t.via(r.id)->locked = on;
            }
            return true;
        });
    });
    l->addWidget(lock);
    if (sel.size() == 1) l->addWidget(label(tr("Dois cliques selecionam a trilha inteira."), "help"));
}

void BoardPage::editText(QVBoxLayout* l, const BoardText& text) {
    const int id = text.id;
    auto change = [this, id](auto fn) {
        if (filling_) return;
        doc_->editBoard(tr("Texto"), [&](Board& b) {
            if (!b.text(id)) return false;
            fn(*b.text(id));
            return true;
        });
    };
    l->addWidget(label(tr("Texto"), "panelTitle"));
    auto* line = new QLineEdit(QString::fromStdString(text.text));
    line->setObjectName("textLine");
    connect(line, &QLineEdit::editingFinished, this, [change, line, old = line->text()] {
        if (!line->text().trimmed().isEmpty() && line->text() != old) change([&](BoardText& t) { t.text = line->text().toStdString(); });
    });
    l->addWidget(line);
    l->addWidget(label(tr("Altura das letras"), "sectionTitle"));
    auto* height = lengthBox(0.6, 30, 0.5);
    height->setObjectName("textHeight");
    height->setValue(toMm(text.height));
    connect(height, &QDoubleSpinBox::valueChanged, this, [change](double v) { change([&](BoardText& t) { t.height = mm(v); }); });
    l->addWidget(height);
}

void BoardPage::chooseFootprint(int partId) {
    const BoardPart* p = doc_->board().part(partId);
    if (!p) return;
    const std::string id = FootprintPicker::pick(this, own_, p->footprint);
    if (id.empty()) refreshSelection();
    else useFootprint(partId, id);
}

std::vector<FootprintChoice> BoardPage::choicesFor(const BoardPart& p) const {
    for (const auto& s : doc_->schematic().parts())
        if (!p.boardOnly && s.component->reference() == p.reference) return footprintChoices(*s.component);
    return {};
}

void BoardPage::chooseIn3D(const std::string& reference) {
    const auto& parts = doc_->board().parts;
    const auto p = std::find_if(parts.begin(), parts.end(), [&](const BoardPart& q) { return q.reference == reference; });
    if (p == parts.end()) return;
    const int id = p->id;
    view_->select({{BoardItem::Part, id}});
    auto choices = choicesFor(*p);
    const std::size_t usual = choices.size(); // then the ones of the user
    int now = -1;
    for (std::size_t i = 0; i < usual; ++i)
        if (choices[i] == FootprintChoice{p->footprint, p->pins, {}, {}}) now = int(i);
    if (now < 0 && !p->footprint.empty()) { // with pins the user changed, or not a usual one
        now = int(choices.size());
        choices.push_back({p->footprint, p->pins, {}, {}});
    }
    for (const auto& o : own_.ids())
        if (o != p->footprint && makeFootprint(o)->padNumbers().size() >= p->pins.size()) choices.push_back({o, {}, {}, {}});
    if (choices.empty()) return;
    FootprintGallery gallery(*p, Board3DWindow::look(*doc_, *p), choices, now, this);
    if (gallery.exec() != QDialog::Accepted) return;
    const int i = gallery.chosen();
    if (i < 0 || i == now) return;
    if (std::size_t(i) >= usual) return useFootprint(id, choices[i].footprint);
    doc_->editBoard(tr("Encapsulamento"), [&](Board& b) {
        if (!b.part(id)) return false;
        setFootprint(b, id, choices[i]);
        b.refreshNets();
        return true;
    });
}

void BoardPage::useFootprint(int partId, const std::string& id) {
    const auto f = makeFootprint(id);
    if (!f || !doc_->board().part(partId)) return;
    const auto pads = f->padNumbers();
    doc_->editBoard(tr("Encapsulamento"), [&](Board& b) {
        const BoardPart& p = *b.part(partId);
        FootprintChoice c{id, p.pins, {}, {}};
        for (const auto& s : doc_->schematic().parts()) {
            if (p.boardOnly || s.component->reference() != p.reference) continue;
            // The order the user already checked stays while the pads exist.
            bool fits = isOwnFootprint(id) && int(c.pins.size()) == s.component->pinCount();
            for (const auto& [pin, to] : c.pins)
                for (const QString& one : QString::fromStdString(to).split(','))
                    fits &= std::find(pads.begin(), pads.end(), one.toStdString()) != pads.end();
            if (!fits) c.pins = pinsInOrder(*s.component, *f);
        }
        setFootprint(b, partId, c);
        return true;
    });
}

void BoardPage::drawFootprint(int partId) {
    const BoardPart* p = doc_->board().part(partId);
    if (!p) return;
    FootprintDialog dialog(QString::fromStdString(p->reference), int(p->pins.size()), footprintOf(*p), this);
    if (dialog.exec() != QDialog::Accepted) {
        refreshSelection();
        return;
    }
    const Footprint f = dialog.footprint();
    QString error, kept;
    if (dialog.keep()) kept = own_.save(f, &error);
    useFootprint(partId, registerFootprint(f));
    refreshSelection();
    if (!error.isEmpty()) QMessageBox::warning(this, tr("Encapsulamento"), error);
    else if (!kept.isEmpty()) say(tr("Encapsulamento guardado em %1.").arg(kept));
}

bool BoardPage::saveTestSheet(int partId, QString path) {
    const BoardPart* p = doc_->board().part(partId);
    if (!p) return false;
    const QString name = QStringLiteral("%1, %2").arg(QString::fromStdString(p->reference), BoardWords::footprint(p->footprint));
    if (path.isEmpty()) path = BoardExport::askTestSheet(this, name);
    if (path.isEmpty()) return false;
    QString error;
    const bool ok = BoardExport::testSheet(footprintOf(*p), name, path, &error);
    if (ok) say(tr("Salvo em %1.").arg(path), true);
    else QMessageBox::warning(this, tr("Não foi possível exportar"), error);
    return ok;
}

// --- rules ------------------------------------------------------------------------------

void BoardPage::changeRules(const QString& step, const std::function<void(Board&)>& fn) {
    if (filling_) return;
    doc_->editBoard(step, [&](Board& b) {
        fn(b);
        return true;
    });
}

QWidget* BoardPage::buildRules() {
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    auto form = [&](const QString& title) {
        l->addWidget(label(title, "sectionTitle"));
        auto* f = new QFormLayout;
        f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        l->addLayout(f);
        return f;
    };

    QFormLayout* f = form(tr("Como a placa vai ser feita"));
    rules_.preset = new QComboBox;
    rules_.preset->setObjectName("rulesPreset");
    rules_.preset->addItems({tr("Numa fábrica"), tr("Em casa"), tr("Do meu jeito")});
    rules_.preset->setToolTip(tr("Fábrica: trilhas finas e duas faces com furos metalizados.\nEm casa: uma face, trilhas largas e furos fáceis de furar; o que cruza vira um fio por cima (jumper)."));
    connect(rules_.preset, &QComboBox::activated, this, [this](int i) {
        changeRules(tr("Regras da placa"), [i](Board& b) {
            const auto preset = Rules::Preset(i);
            if (preset == Rules::Preset::Factory) b.rules = Rules::factory();
            else if (preset == Rules::Preset::HomeMade) b.rules = Rules::homeMade();
            else b.rules.preset = preset;
            if (b.rules.layers == 1) matchSides(b);
        });
        say(tr("As trilhas que já existem não mudam sozinhas. Use Rotear → Rotear tudo de novo para seguir as regras novas."));
    });
    f->addRow(rules_.preset);

    f = form(tr("Restrições do automático"));
    rules_.sides = new QComboBox;
    rules_.sides->setObjectName("trackSides");
    rules_.sides->addItems({tr("Trilhas nas duas faces (both)"), tr("Trilhas só embaixo (bottom)"), tr("Trilhas só em cima (top)")});
    rules_.sides->setToolTip(tr("Onde fica o cobre. Se já houver trilhas, elas são refeitas na hora."));
    connect(rules_.sides, &QComboBox::activated, this, &BoardPage::chooseSides);
    f->addRow(rules_.sides);
    rules_.jumpers = new QCheckBox(tr("Pode cruzar com fio por cima"));
    rules_.jumpers->setObjectName("allowWires");
    rules_.jumpers->setToolTip(tr("Uma face só: a trilha que precisa cruzar outra vira um fio (jumper) pelo outro lado.\nDesmarcado, o app não usa nenhum fio e avisa o que ficou sem ligar."));
    connect(rules_.jumpers, &QCheckBox::toggled, this, [this](bool on) {
        changeRules(tr("Restrições do automático"), [on](Board& b) { b.rules.jumpers = on; });
        if (!filling_ && !doc_->board().tracks.empty()) say(tr("Vale para as trilhas novas. Use Fazer a placa ou Rotear → Rotear tudo de novo."));
    });
    f->addRow(rules_.jumpers);
    for (const bool wide : {true, false}) {
        auto* box = lengthBox(0, 600, 1);
        box->setObjectName(wide ? "maxWidth" : "maxHeight");
        box->setSpecialValueText(tr("livre"));
        box->setToolTip(tr("Fazer a placa e Organizar tentam caber nesta medida. Zero deixa livre.\nServe para a chapa que você tem ou para o preço da fábrica. Na placa redonda ou livre vale o tamanho dela."));
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, wide](double v) {
            changeRules(tr("Restrições do automático"), [&](Board& b) { (wide ? b.limits.width : b.limits.height) = mm(v); });
        });
        f->addRow(wide ? tr("Largura máxima") : tr("Altura máxima"), box);
        (wide ? rules_.mostWidth : rules_.mostHeight) = box;
    }
    rules_.practice = new QCheckBox(tr("Arrumar como um projetista"));
    rules_.practice->setObjectName("goodPractice");
    rules_.practice->setToolTip(tr("Capacitor de filtro perto do pino do chip que ele alimenta, e regulador ou transistor que esquenta (TO-220) perto da borda."));
    connect(rules_.practice, &QCheckBox::toggled, this, [this](bool on) {
        changeRules(tr("Restrições do automático"), [on](Board& b) { b.limits.practice = on; });
    });
    f->addRow(rules_.practice);

    f = form(tr("Medidas"));
    auto measure = [&](const QString& name, const QString& tip, Coord Rules::*field, double least, double most) {
        auto* box = lengthBox(least, most, 0.05);
        box->setToolTip(tip);
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, field](double v) {
            changeRules(tr("Regras da placa"), [&](Board& b) {
                b.rules.*field = mm(v);
                b.rules.preset = Rules::Preset::Custom;
            });
        });
        f->addRow(name, box);
        return box;
    };
    rules_.track = measure(tr("Trilha"), tr("Largura das trilhas de sinal"), &Rules::track, 0.1, 10);
    rules_.power = measure(tr("Trilha de alimentação"), tr("Largura das trilhas de GND, +5 V e das outras marcadas abaixo"), &Rules::power, 0.1, 20);
    rules_.clearance = measure(tr("Espaço entre cobres"), tr("Menor distância entre cobres que não podem encostar"), &Rules::clearance, 0.1, 5);
    rules_.edge = measure(tr("Espaço até a borda"), tr("Menor distância do cobre até a borda da placa"), &Rules::edge, 0, 10);
    rules_.viaSize = measure(tr("Via"), tr("Diâmetro do cobre da via (a passagem de uma face para a outra)"), &Rules::viaSize, 0.4, 5);
    rules_.viaDrill = measure(tr("Furo da via"), tr("Diâmetro do furo da via"), &Rules::viaDrill, 0.2, 3);

    f = form(tr("Forma e tamanho da placa"));
    rules_.form = new QComboBox;
    rules_.form->setObjectName("boardForm");
    rules_.form->addItems({tr("Retângulo"), tr("Cantos redondos"), tr("Redonda"), tr("Livre")});
    rules_.form->setToolTip(tr("Redonda: largura e altura iguais dão um círculo.\nLivre: você põe e arrasta os cantos.\nNa redonda e na livre, as peças é que se arrumam dentro do tamanho escolhido."));
    connect(rules_.form, &QComboBox::activated, this, [this](int i) { changeForm(i); });
    f->addRow(tr("Forma"), rules_.form);
    rules_.radius = lengthBox(0.1, 300, 0.5);
    rules_.radius->setObjectName("boardRadius");
    connect(rules_.radius, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        changeRules(tr("Forma da placa"), [&](Board& b) { setForm(b, BoardForm::Rounded, mm(v)); });
    });
    f->addRow(tr("Raio dos cantos"), rules_.radius);
    rules_.formRows = f;
    rules_.width = lengthBox(5, 600, 1);
    rules_.height = lengthBox(5, 600, 1);
    for (auto* box : {rules_.width, rules_.height})
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, box](double v) {
            changeRules(tr("Tamanho da placa"), [&](Board& b) {
                Box to = b.outline;
                if (box == rules_.width) to.x1 = to.x0 + mm(v);
                else to.y1 = to.y0 + mm(v);
                stretchBoard(b, to);
            });
        });
    f->addRow(tr("Largura"), rules_.width);
    f->addRow(tr("Altura"), rules_.height);
    auto* fit = new QPushButton(tr("Ajustar às peças"));
    connect(fit, &QPushButton::clicked, this, [this] {
        changeRules(tr("Tamanho da placa"), [](Board& b) {
            b.bare = false;
            b.fitOutline();
        });
        view_->fitToView();
    });
    f->addRow(fit);
    auto* corners = new QPushButton(tr("Mexer no contorno"));
    corners->setToolTip(tr("Arrastar, criar e apagar os cantos, e curvar os lados da placa (C)"));
    connect(corners, &QPushButton::clicked, this, [this] {
        view_->setTool(BoardView::Tool::Outline);
        view_->setFocus();
    });
    auto* pen = new QPushButton(tr("Desenhar do zero"));
    pen->setObjectName("drawOutline");
    pen->setToolTip(tr("Apaga o contorno e começa numa tela vazia, com quantas figuras você quiser. A tecla P desenha sem apagar nada"));
    connect(pen, &QPushButton::clicked, this, &BoardPage::drawFromNothing);
    f->addRow(pen);
    f->addRow(corners);

    f = form(tr("Plano de terra (cobre que preenche o resto)"));
    rules_.fillTop = new QComboBox;
    rules_.fillBottom = new QComboBox;
    for (auto* box : {rules_.fillTop, rules_.fillBottom})
        connect(box, &QComboBox::activated, this, [this, box] {
            const std::string net = box->currentData().toString().toStdString();
            changeRules(tr("Plano de terra"), [&](Board& b) { b.fill[box == rules_.fillTop ? 0 : 1] = net; });
        });
    rules_.fillTopLabel = new QLabel(tr("Em cima"));
    f->addRow(rules_.fillTopLabel, rules_.fillTop);
    rules_.fillBottomLabel = new QLabel(tr("Embaixo"));
    f->addRow(rules_.fillBottomLabel, rules_.fillBottom);

    l->addWidget(label(tr("Ligações de alimentação (trilha mais larga)"), "sectionTitle"));
    rules_.powerNets = new QListWidget;
    rules_.powerNets->setFixedHeight(120);
    connect(rules_.powerNets, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        const std::string net = item->data(Qt::UserRole).toString().toStdString();
        const bool on = item->checkState() == Qt::Checked;
        changeRules(tr("Ligações de alimentação"), [&](Board& b) {
            if (on) b.powerNets.insert(net);
            else b.powerNets.erase(net);
        });
    });
    l->addWidget(rules_.powerNets);
    l->addStretch(1);
    return w;
}

void BoardPage::drawFromNothing() {
    view_->setTool(BoardView::Tool::Outline);
    view_->removeOutline();
    view_->setTool(BoardView::Tool::Pen);
    view_->setFocus();
}

void BoardPage::changeForm(int index) {
    const auto form = BoardForm(index);
    if (!doc_->board().bare && form == formOf(doc_->board())) return;
    changeRules(tr("Forma da placa"), [&](Board& b) {
        if (form == BoardForm::Round) {
            // A circle, as large as the parts need.
            const Coord side = std::max(b.outline.width(), b.outline.height());
            setForm(b, BoardForm::Rectangle);
            b.outline = {b.outline.x0, b.outline.y0, b.outline.x0 + side, b.outline.y0 + side};
        }
        setForm(b, form);
        if (form == BoardForm::Round && !b.parts.empty()) b.fitOutline();
    });
    if (!view_->isFitted()) view_->fitToView();
    view_->setTool(form == BoardForm::Free ? BoardView::Tool::Outline : BoardView::Tool::Select);
    if (form == BoardForm::Free) view_->setFocus();
}

void BoardPage::editCorner(int corner) {
    const auto corners = cornersOf(doc_->board());
    if (corner < 0 || corner >= int(corners.size())) return;
    const Pt base{doc_->board().outline.x0, doc_->board().outline.y0};
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Canto da placa"));
    auto* f = new QFormLayout(&dialog);
    auto* x = lengthBox(-1000, 1000, 1);
    auto* y = lengthBox(-1000, 1000, 1);
    auto* r = lengthBox(0, 500, 0.5);
    x->setObjectName("cornerX");
    y->setObjectName("cornerY");
    r->setObjectName("cornerRadius");
    x->setValue(toMm(corners[corner].at.x - base.x));
    y->setValue(toMm(corners[corner].at.y - base.y));
    r->setValue(std::min(500.0, toMm(corners[corner].radius)));
    f->addRow(tr("Da esquerda"), x);
    f->addRow(tr("De cima"), y);
    f->addRow(tr("Raio (0 = canto vivo)"), r);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    f->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    changeRules(tr("Contorno da placa"), [&](Board& b) {
        auto now = cornersOf(b);
        moveCornerTo(now, corner, base + Pt{mm(x->value()), mm(y->value())});
        now[std::size_t(corner)].radius = mm(r->value());
        setCorners(b, std::move(now));
    });
}

void BoardPage::editSide(int after) {
    const auto corners = cornersOf(doc_->board());
    if (after < 0 || after >= int(corners.size())) return;
    const double length = distance(corners[after].at, corners[(after + 1) % corners.size()].at) / 1000.0;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Lado da placa"));
    auto* f = new QFormLayout(&dialog);
    f->addRow(tr("De canto a canto"), new QLabel(BoardWords::millimetres(mm(length), 2)));
    auto* bend = lengthBox(-1.5 * length, 1.5 * length, 0.5);
    bend->setObjectName("sideBend");
    bend->setValue(toMm(corners[after].bend));
    bend->setToolTip(tr("Quanto o meio do lado sai da linha reta. Metade do comprimento dá meio círculo. Negativo curva para dentro."));
    f->addRow(tr("Curva (0 = reto)"), bend);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    f->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    changeRules(tr("Contorno da placa"), [&](Board& b) {
        auto now = cornersOf(b);
        now[std::size_t(after)].bend = mm(bend->value());
        setCorners(b, std::move(now));
    });
}

void BoardPage::refreshRules() {
    if (!doc_) return;
    const Board& b = doc_->board();
    const bool was = std::exchange(filling_, true);
    const Rules& r = b.rules;
    rules_.preset->setCurrentIndex(int(r.preset));
    const int sides = r.layers > 1 ? 0 : r.copper == Side::Bottom ? 1 : 2;
    rules_.sides->setCurrentIndex(sides);
    sideChoices_[sides]->setChecked(true);
    rules_.jumpers->setChecked(r.jumpers);
    rules_.jumpers->setVisible(r.layers == 1);
    rules_.mostWidth->setValue(toMm(b.limits.width));
    rules_.mostHeight->setValue(toMm(b.limits.height));
    rules_.practice->setChecked(b.limits.practice);
    rules_.track->setValue(toMm(r.track));
    rules_.power->setValue(toMm(r.power));
    rules_.clearance->setValue(toMm(r.clearance));
    rules_.edge->setValue(toMm(r.edge));
    rules_.viaSize->setValue(toMm(r.viaSize));
    rules_.viaDrill->setValue(toMm(r.viaDrill));
    const BoardForm form = formOf(b);
    rules_.form->setCurrentIndex(b.bare ? -1 : int(form));
    rules_.formRows->setRowVisible(rules_.radius, form == BoardForm::Rounded);
    if (form == BoardForm::Rounded) rules_.radius->setValue(toMm(b.corners[0].radius));
    rules_.width->setValue(toMm(b.outline.width()));
    rules_.height->setValue(toMm(b.outline.height()));
    for (auto [box, net] : {std::pair{rules_.fillTop, b.fill[0]}, std::pair{rules_.fillBottom, b.fill[1]}}) {
        box->clear();
        box->addItem(tr("não"), QString());
        // The supplies first: that is what the free copper is for.
        for (const bool power : {true, false})
            for (const auto& [id, name] : b.netNames)
                if ((b.powerNets.count(id) > 0) == power) box->addItem(QString::fromStdString(name), QString::fromStdString(id));
        box->setCurrentIndex(std::max(0, box->findData(QString::fromStdString(net))));
    }
    rules_.fillTop->setVisible(r.hasCopper(Side::Top));
    rules_.fillTopLabel->setVisible(r.hasCopper(Side::Top));
    rules_.fillBottom->setVisible(r.hasCopper(Side::Bottom));
    rules_.fillBottomLabel->setVisible(r.hasCopper(Side::Bottom));
    std::vector<std::pair<QString, bool>> want, have;
    for (const auto& [id, name] : b.netNames) want.push_back({QString::fromStdString(id), b.powerNets.count(id) > 0});
    for (int i = 0; i < rules_.powerNets->count(); ++i)
        have.push_back({rules_.powerNets->item(i)->data(Qt::UserRole).toString(), rules_.powerNets->item(i)->checkState() == Qt::Checked});
    if (want != have) {
        rules_.powerNets->clear();
        for (const auto& [id, on] : want) {
            auto* item = new QListWidgetItem(netLabel(id.toStdString()), rules_.powerNets);
            item->setData(Qt::UserRole, id);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            item->setCheckState(on ? Qt::Checked : Qt::Unchecked);
        }
    }
    filling_ = was;
}

// --- current ----------------------------------------------------------------------------

QWidget* BoardPage::buildCurrents() {
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->addWidget(label(tr("Quanto mais corrente, mais larga a trilha. Trilha fina demais esquenta e pode queimar."), "help"));
    auto* measure = new QPushButton(tr("Medir na simulação"));
    measure->setObjectName("measureCurrents");
    measure->setToolTip(tr("Simula o circuito como está desenhado, com as chaves na posição de agora, e anota a corrente de cada ligação.\nMudou o circuito? Meça de novo."));
    connect(measure, &QPushButton::clicked, this, [this] { measureCurrents(); });
    l->addWidget(measure);

    auto* f = new QFormLayout;
    f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto number = [&](const QString& name, const QString& tip, const QString& before, const QString& after, double most, int decimals, double CurrentRules::*field) {
        auto* box = new QDoubleSpinBox;
        box->setDecimals(decimals);
        box->setRange(1, most);
        box->setPrefix(before);
        box->setSuffix(after);
        box->setButtonSymbols(QAbstractSpinBox::NoButtons);
        box->setKeyboardTracking(false);
        box->setToolTip(tip);
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, field](double v) {
            changeRules(tr("Corrente das trilhas"), [&](Board& b) { b.currentRules.*field = v; });
        });
        f->addRow(name, box);
        return box;
    };
    currents_.factor = number(tr("Fator de cagaço"),
                              tr("Margem de segurança: a corrente medida é multiplicada por este número.\n"
                                 "A simulação pode não pegar o pior caso, como um motor travado ou outra chave ligada."),
                              QStringLiteral("× "), {}, 100, 1, &CurrentRules::factor);
    currents_.factor->setObjectName("currentFactor");
    currents_.heating = number(tr("Pode esquentar"), tr("Quantos graus a trilha pode ficar acima do ar em volta. O comum é 10 °C."), {}, QStringLiteral(" °C"), 100, 0,
                               &CurrentRules::heating);
    currents_.copper = new QComboBox;
    currents_.copper->setToolTip(tr("Espessura do cobre da placa. A comum é 35 µm, que as fábricas chamam de 1 oz."));
    for (auto [um, oz] : {std::pair{18, "½ oz"}, std::pair{35, "1 oz"}, std::pair{70, "2 oz"}, std::pair{105, "3 oz"}})
        currents_.copper->addItem(QStringLiteral("%1 µm (%2)").arg(um).arg(QString::fromUtf8(oz)), um);
    connect(currents_.copper, &QComboBox::activated, this, [this] {
        const double um = currents_.copper->currentData().toDouble();
        changeRules(tr("Corrente das trilhas"), [&](Board& b) { b.currentRules.copper = um; });
    });
    f->addRow(tr("Cobre"), currents_.copper);
    l->addLayout(f);

    auto* table = currents_.nets = new QTableWidget(0, 4);
    table->setObjectName("currentTable");
    table->setHorizontalHeaderLabels({tr("Ligação"), tr("Medida"), tr("Total"), tr("Trilha")});
    table->horizontalHeaderItem(1)->setToolTip(tr("Corrente que a simulação mediu"));
    table->horizontalHeaderItem(2)->setToolTip(tr("Corrente que a trilha tem de aguentar. Sem nada digitado, é a medida vezes o fator."));
    table->horizontalHeaderItem(3)->setToolTip(tr("Largura das próximas trilhas desta ligação, em milímetros"));
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setMinimumHeight(230);
    connect(table, &QTableWidget::itemSelectionChanged, this, [this, table] {
        if (filling_) return;
        const int row = table->currentRow();
        view_->highlight(row < 0 ? std::string() : table->item(row, 0)->data(Qt::UserRole).toString().toStdString());
    });
    connect(table, &QTableWidget::itemChanged, this, [this, table](QTableWidgetItem* item) {
        if (filling_ || item->column() != 2) return;
        const std::string net = table->item(item->row(), 0)->data(Qt::UserRole).toString().toStdString();
        QString text = item->text().trimmed();
        if (text.endsWith(QLatin1Char('A'))) text.chop(1);
        const auto amps = parseValue(text.trimmed().toStdString());
        if (!text.isEmpty() && (!amps || !(*amps >= 0) || *amps > 1000)) {
            say(tr("Não entendi a corrente. Escreva como 1,5 ou 800m, e deixe vazio para usar a medida."));
            QTimer::singleShot(0, this, [this] { refreshCurrents(); });
            return;
        }
        changeRules(tr("Corrente das trilhas"), [&](Board& b) {
            auto& c = b.currents[net];
            c.typed = text.isEmpty() ? std::nullopt : amps;
            if (!c.typed && c.simulated == 0) b.currents.erase(net);
        });
    });
    l->addWidget(table, 1);
    l->addWidget(label(tr("Já sabe a corrente? Dê dois cliques em Total e digite, como 1,5 ou 800m. Apague para voltar à medida."), "help"));
    auto* again = new QPushButton(tr("Refazer as trilhas"));
    again->setToolTip(tr("Apaga e refaz as trilhas com estas larguras. As travadas ficam."));
    connect(again, &QPushButton::clicked, this, [this] { route({}, true); });
    l->addWidget(again);
    return w;
}

void BoardPage::refreshCurrents() {
    if (!doc_) return;
    const Board& b = doc_->board();
    const bool was = std::exchange(filling_, true);
    currents_.factor->setValue(b.currentRules.factor);
    currents_.heating->setValue(b.currentRules.heating);
    int copper = currents_.copper->findData(int(b.currentRules.copper));
    if (copper < 0) {
        currents_.copper->addItem(QStringLiteral("%1 µm").arg(b.currentRules.copper), b.currentRules.copper);
        copper = currents_.copper->count() - 1;
    }
    currents_.copper->setCurrentIndex(copper);

    // The largest currents first, but only when the list changes: a row must
    // not run away from the hand that types in it.
    QTableWidget* t = currents_.nets;
    std::set<std::string> shown;
    for (int i = 0; i < t->rowCount(); ++i) shown.insert(t->item(i, 0)->data(Qt::UserRole).toString().toStdString());
    std::set<std::string> want;
    std::map<std::string, double> measured;
    for (const auto& [net, name] : b.netNames) want.insert(net);
    for (const auto& [net, c] : b.currents) measured[net] = c.simulated;
    if (want != shown || t->property("measured").toInt() != int(measured.size())) {
        t->setProperty("measured", int(measured.size()));
        std::vector<std::string> order(want.begin(), want.end());
        std::stable_sort(order.begin(), order.end(), [&](const auto& x, const auto& y) {
            const auto key = [&](const std::string& n) { return std::pair(b.currentOf(n), int(b.powerNets.count(n))); };
            return key(x) > key(y);
        });
        t->setRowCount(0);
        for (const auto& net : order) {
            const int row = t->rowCount();
            t->insertRow(row);
            for (int c = 0; c < 4; ++c) {
                auto* item = new QTableWidgetItem;
                item->setFlags(c == 2 ? Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable : Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                t->setItem(row, c, item);
            }
            t->item(row, 0)->setData(Qt::UserRole, QString::fromStdString(net));
        }
    }
    const auto amps = [](double a) { return a < 1e-6 ? QStringLiteral("0") : UiText::format(a, "A", a < 1e-3 || a >= 0.1 ? 3 : 2); };
    for (int row = 0; row < t->rowCount(); ++row) {
        const std::string net = t->item(row, 0)->data(Qt::UserRole).toString().toStdString();
        const auto it = b.currents.find(net);
        const bool typed = it != b.currents.end() && it->second.typed;
        t->item(row, 0)->setText(netLabel(net));
        t->item(row, 0)->setToolTip(netLabel(net));
        t->item(row, 1)->setText(it == b.currents.end() || (typed && it->second.simulated == 0) ? QStringLiteral("—") : amps(it->second.simulated));
        QTableWidgetItem* total = t->item(row, 2);
        total->setText(it == b.currents.end() ? QString() : amps(b.currentOf(net)));
        QFont font = t->font();
        font.setBold(typed);
        total->setFont(font);
        total->setToolTip(typed ? tr("Digitado por você") : it == b.currents.end() ? tr("Dê dois cliques para digitar") : tr("Medida × %1").arg(UiText::format(b.currentRules.factor, "", 3)));
        t->item(row, 3)->setText(BoardWords::millimetres(b.widthFor(net)).remove(QStringLiteral(" mm")));
        t->item(row, 3)->setToolTip(b.currentWidth(net) > (b.powerNets.count(net) ? b.rules.power : b.rules.track) ? tr("A corrente pede esta largura") : tr("Largura das regras: já basta para a corrente"));
    }
    filling_ = was;
}

void BoardPage::measureCurrents() {
    const Analysis analysis = analysis_ ? analysis_() : Analysis{TranAnalysis::fromSamples(0.1, 5000)};
    auto drawing = std::make_shared<Schematic>(doc_->schematic());
    start(tr("Medir a corrente"), tr("Simulando o circuito para medir a corrente de cada ligação…"), [analysis, drawing](Board& b, const auto& progress) {
        const BoardCurrents found = ui::measureCurrents(*drawing, analysis, [&](double f) { return progress(f, {}); });
        if (found.stopped) return tr("Você parou a medição. Nada mudou.");
        if (!found.ok()) {
            QString why;
            for (const auto& d : found.diagnostics.items())
                if (d.severity == Severity::Error && why.isEmpty()) why = DiagnosticText::describe(d);
            return tr("Não deu para medir: a simulação não terminou. Rode o circuito no esquema para ver o motivo.") + (why.isEmpty() ? why : QLatin1Char(' ') + why);
        }
        for (auto& [net, c] : b.currents) c.simulated = 0;
        for (const auto& [net, amps] : found.amps)
            if (b.netNames.count(net)) b.currents[net].simulated = amps;
        QString text = tr("Medido em %1 de simulação, com as chaves como estão. Clique em Refazer as trilhas para usar as larguras.").arg(UiText::format(found.seconds, "s", 3));
        for (const auto& d : found.diagnostics.items()) text += QLatin1Char(' ') + DiagnosticText::describe(d);
        return text;
    });
}

// --- check ----------------------------------------------------------------------------------

void BoardPage::refreshIssues() {
    if (!doc_) return;
    const auto& list = view_->issues();
    issues_->clear();
    std::vector<int> order(list.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = int(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return list[a].serious > list[b].serious; });
    std::set<std::tuple<BoardIssueCode, std::string, std::string>> told;
    for (int i : order) {
        // Two nets that touch in many places are one thing to fix.
        const bool pair = list[i].code == BoardIssueCode::Short || list[i].code == BoardIssueCode::TooClose;
        if (pair && !told.insert({list[i].code, std::min(list[i].a, list[i].b), std::max(list[i].a, list[i].b)}).second) continue;
        QPixmap dot(10, 10);
        dot.fill(themed(list[i].serious ? 0xff5b5b : 0xf2c46d));
        auto* item = new QListWidgetItem(QIcon(dot), BoardWords::issue(list[i], doc_->board()), issues_);
        item->setData(Qt::UserRole, i);
        item->setToolTip(tr("Clique para ver onde é"));
    }
    if (list.empty()) {
        auto* item = new QListWidgetItem(doc_->board().parts.empty() ? tr("A placa está vazia.") : tr("Tudo certo: nenhum aviso."), issues_);
        item->setData(Qt::UserRole, -1);
    }
    side_->setTabText(2, list.empty() ? tr("Avisos") : tr("Avisos (%1)").arg(issues_->count()));
    const BoardLinks& links = view_->links();
    links_->setText(tr("%1 de %2 ligações feitas").arg(links.total - int(links.missing.size())).arg(links.total));
}

// --- automatic work ---------------------------------------------------------------------------

void BoardPage::start(const QString& step, const QString& doing, Work work) {
    if (thread_ || doc_->board().parts.empty()) return;
    view_->cancel();
    view_->setTool(BoardView::Tool::Select);
    view_->highlight({});
    notice_->hide();
    auto board = std::make_shared<Board>(doc_->board());
    auto answer = std::make_shared<QString>();
    cancel_ = std::make_shared<std::atomic<bool>>(false);
    toolBar_->setEnabled(false);
    side_->setEnabled(false);
    view_->setEnabled(false);
    progress_->setValue(0);
    progress_->show();
    stop_->show();
    say(doing);
    thread_ = QThread::create([this, board, answer, cancel = cancel_, work = std::move(work)] {
        int shown = -1;
        *answer = work(*board, [&](double f, const QString& text) {
            const int percent = int(std::clamp(f, 0.0, 1.0) * 100);
            if (percent != shown || !text.isEmpty()) {
                shown = percent;
                // Waited for in stopWork(), so the page is still there.
                QMetaObject::invokeMethod(this, [this, percent, text] {
                    progress_->setValue(percent);
                    if (!text.isEmpty()) status_->setText(text);
                }, Qt::QueuedConnection);
            }
            return !*cancel;
        });
    });
    connect(thread_, &QThread::finished, this, [this, step, board, answer] {
        thread_->deleteLater();
        thread_ = nullptr;
        cancel_.reset();
        toolBar_->setEnabled(true);
        side_->setEnabled(true);
        view_->setEnabled(true);
        progress_->hide();
        stop_->hide();
        doc_->editBoard(step, [&](Board& b) {
            b = std::move(*board);
            return true;
        });
        view_->fitToView();
        view_->setFocus();
        say(*answer);
        emit workFinished();
    });
    thread_->start();
}

void BoardPage::stopWork() {
    if (!thread_) return;
    *cancel_ = true;
    disconnect(thread_, nullptr, this, nullptr);
    thread_->wait();
    delete thread_;
    thread_ = nullptr;
    cancel_.reset();
    toolBar_->setEnabled(true);
    side_->setEnabled(true);
    view_->setEnabled(true);
    progress_->hide();
    stop_->hide();
}

static QString routeResult(int missing) {
    return missing ? BoardPage::tr("%n ligação(ões) ficou(aram) sem caminho. Afaste as peças, use duas faces ou desenhe à mão.", nullptr, missing)
                   : BoardPage::tr("Pronto: todas as ligações foram feitas.");
}

void BoardPage::arrange(std::set<int> only) {
    start(tr("Organizar peças"), tr("Organizando as peças…"), [only = std::move(only)](Board& b, const auto& progress) {
        ArrangeOptions o;
        o.only = only;
        arrangeParts(b, o, [&](double f) { return progress(f, {}); });
        if (!only.empty()) return tr("Só as peças escolhidas mudaram de lugar. Use Rotear → Rotear o que falta para ligar de novo.");
        return tr("Peças organizadas. Agora ligue os pinos: Rotear faz sozinho e Trilha faz à mão.") + (b.tooLarge() ? QLatin1Char(' ') + tr("Não coube no tamanho máximo que você pediu.") : QString());
    });
}

void BoardPage::route(std::set<std::string> nets, bool restart) {
    start(tr("Rotear"), tr("Procurando caminho para as trilhas…"), [nets = std::move(nets), restart](Board& b, const auto& progress) {
        RouteOptions o;
        o.nets = nets;
        o.restart = restart;
        const RouteReport r = autoRoute(b, o, [&](const RouteProgress& p) {
            return progress(p.fraction, p.pending ? tr("Rodada %1: faltam %2 ligações…").arg(p.round).arg(p.pending) : QString());
        });
        return r.stopped ? tr("Você parou o autorouter. O que já estava pronto ficou.") : routeResult(r.missing);
    });
}

// 0 = both sides, 1 = bottom only, 2 = top only.
void BoardPage::chooseSides(int choice) {
    const Rules& now = doc_->board().rules;
    const int layers = choice == 0 ? 2 : 1;
    const Side copper = choice == 2 ? Side::Top : Side::Bottom;
    if (thread_ || (layers == now.layers && copper == now.copper)) return;
    const bool wires = layers == 1 && (now.layers > 1 || now.jumpers); // forbidden stays forbidden
    auto apply = [layers, copper, wires](Board& b) {
        // At home there is only one side to choose; the rest is another way.
        if (layers > 1 || b.rules.preset != Rules::Preset::HomeMade) b.rules.preset = Rules::Preset::Custom;
        b.rules.layers = layers;
        b.rules.copper = copper;
        b.rules.jumpers = wires;
        matchSides(b);
    };
    const QString note = choice == 2 ? QLatin1Char(' ') + tr("As peças de furo que estão em cima serão soldadas por cima, no mesmo lado delas.") : QString();
    if (doc_->board().tracks.empty()) {
        changeRules(tr("Faces das trilhas"), apply);
        say((choice == 0 ? tr("As trilhas novas podem ir nas duas faces.") : choice == 1 ? tr("As trilhas novas vão só embaixo.") : tr("As trilhas novas vão só em cima.")) + note);
        return;
    }
    start(tr("Faces das trilhas"), tr("Refazendo as trilhas…"), [apply, note](Board& b, const auto& progress) {
        apply(b);
        const RouteReport r = autoRoute(b, {{}, true}, [&](const RouteProgress& p) { return progress(p.fraction, QString()); });
        if (r.stopped) return tr("Você parou o autorouter. O que já estava pronto ficou.");
        QString text = routeResult(r.missing);
        if (const int wires = b.wireCount()) text += QLatin1Char(' ') + tr("Para cruzar, %n fio(s) (jumper) passa(m) pelo outro lado.", nullptr, wires);
        return text + note;
    });
}

void BoardPage::makeBoard() {
    start(tr("Fazer a placa"), tr("Fazendo a placa: arrumando as peças e as trilhas…"), [](Board& b, const auto& progress) {
        QString extra;
        if (const auto loose = netsWithoutConnector(b); !loose.empty() && loose.size() <= 12) {
            // Without it the board could not be powered.
            QStringList names;
            for (const auto& n : loose) names << QString::fromStdString(b.netName(n));
            const int id = pcb::addConnector(b, "TERMINAL-" + std::to_string(std::max<std::size_t>(2, loose.size())), loose);
            if (id) extra = QLatin1Char(' ') + tr("Entrou o conector %1 para %2.").arg(QString::fromStdString(b.part(id)->reference), names.join(QStringLiteral(", ")));
        }
        QString text = routeResult(buildBoard(b, [&](double f) { return progress(f, {}); })) + extra;
        if (const int wires = b.rules.layers == 1 ? b.wireCount() : 0) text += QLatin1Char(' ') + tr("Para cruzar, %n fio(s) (jumper) passa(m) pelo outro lado.", nullptr, wires);
        if (b.tooLarge()) text += QLatin1Char(' ') + tr("Não coube no tamanho máximo que você pediu.");
        return text;
    });
}

// --- adding ----------------------------------------------------------------------------------------

void BoardPage::addConnector() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Conector"));
    auto* l = new QVBoxLayout(&dialog);
    l->addWidget(label(tr("Por onde a energia e os sinais entram e saem da placa."), "help"));
    auto* kind = new QComboBox;
    kind->addItem(tr("Borne de parafuso (5,08 mm)"), "TERMINAL-");
    kind->addItem(tr("Barra de pinos (2,54 mm)"), "HEADER-");
    kind->addItem(tr("Barra fêmea (2,54 mm)"), "SOCKET-");
    kind->addItem(tr("JST XH (2,5 mm)"), "JST-XH-");
    l->addWidget(kind);
    l->addWidget(label(tr("Marque o que sai nele, um pino para cada"), "sectionTitle"));
    auto* list = new QListWidget;
    const auto loose = netsWithoutConnector(doc_->board());
    // What has no power yet comes first, already marked.
    std::vector<std::string> nets = loose;
    for (const auto& [net, name] : doc_->board().netNames)
        if (std::find(nets.begin(), nets.end(), net) == nets.end()) nets.push_back(net);
    for (const auto& n : nets) {
        auto* item = new QListWidgetItem(netLabel(n), list);
        item->setData(Qt::UserRole, QString::fromStdString(n));
        item->setCheckState(std::find(loose.begin(), loose.end(), n) != loose.end() ? Qt::Checked : Qt::Unchecked);
    }
    l->addWidget(list);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    l->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    std::vector<std::string> chosen;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->checkState() == Qt::Checked) chosen.push_back(list->item(i)->data(Qt::UserRole).toString().toStdString());
    const std::string family = kind->currentData().toString().toStdString();
    const bool row = family == "HEADER-" || family == "SOCKET-";
    const std::size_t least = row ? 1 : 2, most = row ? 40 : 12;
    if (chosen.size() > most) {
        say(tr("Esse conector vai até %1 pinos. Use mais de um.").arg(most), true);
        return;
    }
    int id = 0;
    doc_->editBoard(tr("Conector"), [&](Board& b) {
        id = pcb::addConnector(b, family + std::to_string(std::max(least, chosen.size())), chosen);
        return id != 0;
    });
    if (id) view_->select({{BoardItem::Part, id}});
}

void BoardPage::addText(Pt at) {
    bool ok = false;
    const QString text = QInputDialog::getText(this, tr("Texto na placa"), tr("O que escrever?"), QLineEdit::Normal, {}, &ok).trimmed();
    view_->setTool(BoardView::Tool::Select);
    if (!ok || text.isEmpty()) return;
    int id = 0;
    doc_->editBoard(tr("Texto"), [&](Board& b) {
        BoardText t;
        t.id = id = b.newId();
        t.pos = at;
        t.text = text.toStdString();
        t.side = b.rules.layers == 1 ? Side::Top : view_->side();
        b.texts.push_back(t);
        return true;
    });
    view_->select({{BoardItem::Text, id}});
}

void BoardPage::contextMenu(Pt at, const QPoint& global) {
    QMenu menu(this);
    const Board& b = doc_->board();
    const auto& sel = view_->selection();
    std::string net;
    double best = 1e18;
    for (const auto& c : b.copper())
        if (const double d = gap(c.shape, at); !c.net.empty() && d <= 0 && d < best) net = c.net, best = d;
    if (!net.empty()) {
        const QString name = netLabel(net);
        menu.addAction(tr("Rotear a ligação %1").arg(name), this, [this, net] { route({net}); });
        menu.addAction(tr("Mostrar a ligação %1").arg(name), this, [this, net] { view_->highlight(net); });
        menu.addAction(tr("Apagar as trilhas de %1").arg(name), this, [this, net] {
            doc_->editBoard(tr("Apagar trilhas"), [&](Board& t) {
                auto same = [&](const auto& x) { return x.net == net; };
                const auto before = t.tracks.size() + t.vias.size();
                t.tracks.erase(std::remove_if(t.tracks.begin(), t.tracks.end(), same), t.tracks.end());
                t.vias.erase(std::remove_if(t.vias.begin(), t.vias.end(), same), t.vias.end());
                return t.tracks.size() + t.vias.size() != before;
            });
        });
        menu.addSeparator();
    }
    std::set<std::string> nets;
    for (const auto& r : sel)
        if (r.type == BoardItem::Part)
            for (const auto& [pad, n] : b.part(r.id)->padNet)
                if (!n.empty()) nets.insert(n);
    if (!nets.empty()) menu.addAction(tr("Rotear as ligações desta peça"), this, [this, nets] { route(nets); });
    if (!sel.empty()) {
        menu.addAction(tr("Girar"), this, [this] { view_->rotateSelection(); });
        menu.addAction(tr("Passar para o outro lado"), this, [this] { view_->flipSelection(); });
        menu.addAction(tr("Apagar"), this, [this] { view_->deleteSelection(); });
    }
    if (sel.empty()) {
        menu.addAction(tr("Rotear o que falta"), this, [this] { route(); });
        menu.addAction(tr("Desenhar trilha"), this, [this] { view_->setTool(BoardView::Tool::Track); });
        menu.addAction(tr("Desenhar o contorno da placa do zero"), this, &BoardPage::drawFromNothing);
        if (!b.bare) menu.addAction(tr("Apagar o contorno da placa"), this, [this] {
            view_->setTool(BoardView::Tool::Outline);
            view_->removeOutline();
        });
        menu.addAction(tr("Mexer no contorno da placa"), this, [this] { view_->setTool(BoardView::Tool::Outline); });
        menu.addAction(tr("Placa inteira (Z)"), this, [this] { view_->fitToView(); });
    }
    menu.exec(global);
}

// --- export ----------------------------------------------------------------------------------------

void BoardPage::millBoard() {
    if (doc_->board().parts.empty()) {
        say(tr("A placa está vazia."), true);
        return;
    }
    MillDialog dialog(doc_->board(), name_.isEmpty() ? tr("placa") : name_, this);
    dialog.exec();
    if (!dialog.savedIn().isEmpty()) say(tr("Arquivos salvos em %1. Comece pelo LEIA-ME.").arg(dialog.savedIn()), true);
}

bool BoardPage::exportAs(Export what, QString path) {
    const Board& b = doc_->board();
    if (b.parts.empty()) {
        say(tr("A placa está vazia."), true);
        return false;
    }
    const bool ask = path.isEmpty();
    const QString name = name_.isEmpty() ? tr("placa") : name_;
    if (ask) {
        const QString file = what == Export::Factory ? name + QStringLiteral("-gerber.zip")
                             : what == Export::Home  ? name + QStringLiteral("-placa.pdf")
                                                     : name + QStringLiteral("-pecas.csv");
        const QString filter = what == Export::Factory ? tr("Gerber (*.zip)") : what == Export::Home ? tr("PDF (*.pdf)") : tr("Planilha (*.csv)");
        const QString folder = !doc_->filePath().isEmpty()                      ? QFileInfo(doc_->filePath()).absolutePath()
                               : QFileInfo::exists(Project::defaultFolder()) ? Project::defaultFolder()
                                                                             : QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        path = QFileDialog::getSaveFileName(this, tr("Exportar a placa"), QDir(folder).filePath(file), filter);
        if (path.isEmpty()) return false;
        const QString suffix = file.mid(file.lastIndexOf('.'));
        if (!path.endsWith(suffix, Qt::CaseInsensitive)) path += suffix;
    }
    QString error;
    const bool ok = what == Export::Factory ? BoardExport::fabricationZip(b, name, path, &error)
                    : what == Export::Home  ? BoardExport::homePdf(b, name, path, &error)
                                            : BoardExport::partsList(b, path, &error);
    if (!ok) {
        QMessageBox::warning(this, tr("Não foi possível exportar"), error);
        return false;
    }
    const auto serious = std::count_if(view_->issues().begin(), view_->issues().end(), [](const BoardIssue& i) { return i.serious; });
    QString text = tr("Salvo em %1.").arg(path);
    if (serious && what != Export::Parts) text += '\n' + tr("Atenção: a placa tem %n problema(s) que podem impedir de funcionar. Veja a aba Avisos.", nullptr, int(serious));
    say(text, true);
    if (serious && what != Export::Parts) side_->setCurrentIndex(2);
    return true;
}

} // namespace simc::ui

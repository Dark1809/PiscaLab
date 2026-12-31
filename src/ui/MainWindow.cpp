// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "MainWindow.h"
#include "Language.h"
#include "ScreenFit.h"
#include "Theme.h"

#include "AnalysisPanel.h"
#include "DiagnosticText.h"
#include "BoardPage.h"
#include "EditorDocument.h"
#include "Examples.h"
#include "ExampleCatalog.h"
#include "Brand.h"
#include "UpdateCheck.h"
#include "BugReportDialog.h"
#include "Icons.h"
#include "NewProjectDialog.h"
#include "PageBar.h"
#include "SchematicPrint.h"
#include "SheetDialog.h"
#include "ProgramWatch.h"
#include "Project.h"
#include "StartPage.h"
#include "LibraryDialog.h"
#include "LibraryPanel.h"
#include "LogicAnalyzerView.h"
#include "MultimeterPanel.h"
#include "ScopePanel.h"
#include "SerialPanel.h"
#include "ToolBox.h"
#include "QuickParts.h"
#include "PropertiesPanel.h"
#include "SchematicFile.h"
#include "SchematicView.h"
#include "SemiconductorEditor.h"
#include "GeneratorDialog.h"
#include "DatasheetDialog.h"
#include "ImportDialog.h"
#include "ComponentCreator.h"
#include "UiText.h"
#include "WaveformView.h"

#include "simc/pcb/KicadFootprint.h"
#include "simc/core/BoxPart.h"
#include "simc/core/Modules.h"
#include "simc/core/Digital.h"
#include "simc/core/MonteCarlo.h"
#include "simc/core/Semiconductors.h"
#include "simc/core/Units.h"
#include "simc/core/Sources.h"
#include "simc/instruments/InstrumentEngine.h"
#include "simc/instruments/Multimeter.h"
#include "simc/instruments/Scope.h"
#include "simc/sim-digital/EventSimulator.h"
#include "simc/sim/McuCoSim.h"
#include "simc/sim/NgspiceEngine.h"
#include "simc/mcu/BackendFactory.h"
#include "simc/mcu/Firmware.h"
#include "simc/core/AvrClock.h"
#include "simc/mcu/Esp32Image.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QPointer>
#include <QComboBox>
#include <QListWidget>
#include <QSettings>
#include <QCloseEvent>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QDesktopServices>
#include <QResizeEvent>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPixmap>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QDialog>
#include <QToolButton>
#include <QTimer>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <random>
#include <set>

namespace simc::ui {

namespace {
// Calls `fn` when the watched window is closed by the user.
class CloseWatcher : public QObject {
public:
    CloseWatcher(QObject* parent, std::function<void()> fn) : QObject(parent), fn_(std::move(fn)) {}
    bool eventFilter(QObject*, QEvent* e) override {
        if (e->type() == QEvent::Close) fn_();
        return false;
    }

private:
    std::function<void()> fn_;
};

// Takes the width of the window whatever the number of tabs, which then
// scroll. A tool bar would hide a widget that asks for more than there is.
class TabStrip : public QWidget {
public:
    QSize sizeHint() const override { return {200, QWidget::sizeHint().height()}; }
    QSize minimumSizeHint() const override { return {200, QWidget::minimumSizeHint().height()}; }
    TabStrip() { setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
};
} // namespace

namespace {
QVector<double> toQVector(const std::vector<double>& v) { return QVector<double>(v.begin(), v.end()); }

// Where the open and save windows start: the folder of the projects, or
// Documentos while it does not exist yet.
QString fileDialogFolder() {
    const QString dir = Project::defaultFolder();
    return QFileInfo::exists(dir) ? dir : QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

const char* kFileFilter = QT_TRANSLATE_NOOP("simc::ui::MainWindow", "Circuito (*.simc)");
} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    // Libraries are only read here; they are written by explicit actions.
    libs_ = std::make_unique<library::LibraryManager>(library::Paths::standard());
    libs_->load();
    doc_ = new EditorDocument(this);
    view_ = new SchematicView(doc_, this);
    buildUi();
    buildMenus();

    connect(&runner_, &SimulationRunner::started, this, &MainWindow::onStarted);
    connect(&runner_, &SimulationRunner::progress, this, &MainWindow::onProgress);
    connect(&runner_, &SimulationRunner::finished, this, &MainWindow::onFinished);
    programs_ = new ProgramWatch(this);
    connect(programs_, &ProgramWatch::changed, this, &MainWindow::onProgramsChanged);
    connect(doc_, &EditorDocument::changed, this, &MainWindow::onDocumentChanged);
    connect(doc_, &EditorDocument::pageChanged, this, &MainWindow::onPageChanged);
    connect(doc_->undoStack(), &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);
    connect(doc_->boardStack(), &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);
    connect(doc_, &EditorDocument::memoryChanged, this, &MainWindow::updateTitle);

    defaultAnalysis_ = analysisPanel_->state();
    circuits_.push_back({doc_, freeTitle(), {}, defaultAnalysis_, true, false});
    current_ = 0;
    doc_->reset(Examples::rc());
    QMetaObject::invokeMethod(view_, &SchematicView::fitToView, Qt::QueuedConnection);
}

MainWindow::~MainWindow() {
    // A live run has no end of its own, and the runner waits for its thread.
    if (eventSim_) eventSim_->requestStop();
    runner_.stop();
    // The history says goodbye while the other circuits are already gone.
    disconnect(doc_, nullptr, this, nullptr);
    disconnect(doc_->undoStack(), nullptr, this, nullptr);
    disconnect(doc_->boardStack(), nullptr, this, nullptr);
    if (board_) board_->stopWork();
}

void MainWindow::buildUi() {
    // The application opens maximized (main.cpp); this is the size it takes
    // when the user restores the window.
    resizeToScreen(this, {1440, 900});

    // The open circuits, one tab each, after the tab of the start screen.
    tabRow_ = addToolBar(tr("Circuitos abertos"));
    tabRow_->setObjectName("tabRow");
    tabRow_->setMovable(false);
    tabRow_->toggleViewAction()->setVisible(false);
    tabBar_ = new QTabBar;
    tabBar_->setObjectName("circuitTabs");
    tabBar_->setExpanding(false);
    tabBar_->setDrawBase(false);
    tabBar_->setElideMode(Qt::ElideMiddle);
    tabBar_->setUsesScrollButtons(true);
    tabBar_->setFocusPolicy(Qt::NoFocus);
    tabBar_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    tabBar_->addTab(lineIcon(QStringLiteral("home")), tr("Início"));
    tabBar_->setTabToolTip(0, tr("Tela inicial. Os circuitos abertos continuam nas abas."));
    connect(tabBar_, &QTabBar::currentChanged, this, [this](int tab) {
        if (tab == 0) showStartPage();
        else activateCircuit(tab - 1);
    });
    auto* strip = new TabStrip;
    auto* stripRow = new QHBoxLayout(strip);
    stripRow->setContentsMargins(0, 0, 0, 0);
    stripRow->setSpacing(4);
    stripRow->addWidget(tabBar_);
    newTab_ = new QToolButton;
    newTab_->setObjectName("newTab");
    newTab_->setText(QStringLiteral("+"));
    newTab_->setToolTip(tr("Abrir mais um circuito"));
    newTab_->setPopupMode(QToolButton::InstantPopup);
    stripRow->addWidget(newTab_);
    stripRow->addStretch(1);
    tabRow_->addWidget(strip);
    addToolBarBreak();

    // Top bar: run/stop, simulation state.
    auto* top = addToolBar(tr("Simulação"));
    top->setObjectName("topBar");
    top->setMovable(false);
    topBar_ = top;
    // Two ways to simulate: interactive with instruments (like Proteus) or
    // SPICE, clicking on the drawing to choose what to plot (like LTspice).
    modeBox_ = new QComboBox;
    modeBox_->addItem(tr("Modo interativo"));
    modeBox_->addItem(tr("Modo SPICE"));
    modeBox_->setToolTip(tr("Interativo: instrumentos e entradas ao vivo, como no Proteus.\n"
                            "SPICE: roda uma vez e você clica nos fios e componentes para ver as curvas, como no LTspice."));
    modeBox_->setCurrentIndex(QSettings().value(QStringLiteral("simulation/spiceMode"), false).toBool() ? 1 : 0);
    top->addWidget(modeBox_);
    // Analysis settings share the top row, to leave room for the drawing.
    analysisPanel_ = new AnalysisPanel;
    analysisAction_ = top->addWidget(analysisPanel_);
    auto* spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    spacerAction_ = top->addWidget(spacer);
    runAction_ = new QAction(tr("Rodar (F5)"), this);
    runAction_->setShortcut(Qt::Key_F5);
    stopAction_ = new QAction(tr("Parar"), this);
    stopAction_->setEnabled(false);
    connect(runAction_, &QAction::triggered, this, &MainWindow::runSimulation);
    connect(stopAction_, &QAction::triggered, this, &MainWindow::stopSimulation);
    top->addAction(runAction_);
    top->addAction(stopAction_);
    if (auto* b = top->widgetForAction(runAction_)) b->setObjectName("runButton");
    boardAction_ = new QAction(tr("Placa (PCB)"), this);
    boardAction_->setToolTip(tr("Montar a placa de circuito impresso deste circuito (F6)"));
    boardAction_->setShortcut(Qt::Key_F6);
    connect(boardAction_, &QAction::triggered, this, [this] {
        if (onBoardPage()) showSchematic();
        else showBoard();
    });
    top->addAction(boardAction_);
    addAction(boardAction_); // the bar is hidden while the board is in front
    timeLabel_ = new QLabel(tr("editando · simulação parada"));
    timeLabel_->setObjectName("timeLabel");
    timeAction_ = top->addWidget(timeLabel_);
    addToolBarBreak();
    analysisRow_ = addToolBar(tr("Análise"));
    analysisRow_->setObjectName("analysisRow");
    analysisRow_->setMovable(false);
    analysisRow_->hide();
    connect(analysisPanel_, &AnalysisPanel::lengthChanged, this, &MainWindow::fitTopBar, Qt::QueuedConnection);


    using C = SchematicView::Command;
    // Panels and windows can be shown or hidden (laptops).
    libraryAction_ = new QAction(tr("Barra lateral"), this);
    propertiesAction_ = new QAction(tr("Propriedades"), this);
    resultsAction_ = new QAction(tr("Formas de onda e analisador (janela)"), this);
    multimeterAction_ = new QAction(tr("Multímetro"), this);
    libraryAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_1));
    propertiesAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_2));
    resultsAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_3));
    multimeterAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_4));
    serialAction_ = new QAction(tr("Monitor serial"), this);
    serialAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_6));
    for (QAction* a : {libraryAction_, propertiesAction_, resultsAction_, multimeterAction_, serialAction_}) {
        a->setCheckable(true);
        a->setToolTip(tr("Mostrar ou esconder (%1)").arg(a->shortcut().toString()));
        addAction(a);
    }

    // Floating tool box over the drawing (like EasyEDA).
    toolBox_ = new ToolBox(view_);
    const std::pair<C, const char*> tools[] = {
        {C::Select, "select"}, {C::Wire, "wire"},     {C::Label, "label"},   {C::Box, "box"}, {C::Text, "text"}, {C::Move, "move"},
        {C::Rotate, "rotate"}, {C::Mirror, "mirror"}, {C::Delete, "delete"}};
    for (const auto& [c, icon] : tools) toolBox_->addTool(view_->action(c), QString::fromLatin1(icon));
    toolBox_->addSeparator();
    toolBox_->addTool(view_->action(C::Undo), QStringLiteral("undo"));
    toolBox_->addTool(view_->action(C::Redo), QStringLiteral("redo"));
    toolBox_->addSeparator();
    toolBox_->addTool(view_->action(C::VoltageProbe), QStringLiteral("probe-v"));
    toolBox_->addTool(view_->action(C::CurrentProbe), QStringLiteral("probe-i"));
    toolBox_->addTool(view_->action(C::GridSnap), QStringLiteral("magnet"));
    toolBox_->addSeparator();
    toolBox_->addTool(view_->action(C::AddComponent), QStringLiteral("library"));
    toolBox_->addTool(resultsAction_, QStringLiteral("scope"));
    toolBox_->addTool(multimeterAction_, QStringLiteral("meter"));
    toolBox_->addTool(serialAction_, QStringLiteral("serial"));
    quickParts_ = new QuickParts(libs_.get(), view_, toolBox_);
    quickPartsAction_ = new QAction(tr("Componentes básicos"), this);
    quickPartsAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_5));
    quickPartsAction_->setCheckable(true);
    quickPartsAction_->setChecked(QSettings().value(QStringLiteral("quickparts/shown"), true).toBool());
    addAction(quickPartsAction_);
    quickParts_->setWanted(quickPartsAction_->isChecked());
    connect(quickPartsAction_, &QAction::toggled, this, [this](bool on) {
        quickParts_->setWanted(on);
        QSettings().setValue(QStringLiteral("quickparts/shown"), on);
    });

    // Results.
    wave_ = new WaveformView;
    opTable_ = new QTableWidget(0, 2);
    opTable_->setHorizontalHeaderLabels({tr("Grandeza"), tr("Valor")});
    opTable_->horizontalHeader()->setStretchLastSection(true);
    opTable_->verticalHeader()->hide();
    opTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    netlistView_ = new QPlainTextEdit;
    netlistView_->setReadOnly(true);
    netlistView_->setPlaceholderText(tr("A netlist SPICE é gerada sozinha a partir do desenho. Ela aparece aqui só para conferência."));
    logView_ = new QPlainTextEdit;
    logView_->setReadOnly(true);
    for (auto* e : {netlistView_, logView_}) e->setFont(QFont(QStringLiteral("monospace")));
    tabs_ = new QTabWidget;
    logic_ = new LogicAnalyzerView;
    // Oscilloscope: the waveforms plus the measurements of each channel.
    measureTable_ = new QTableWidget(0, 0);
    measureTable_->verticalHeader()->setVisible(true);
    measureTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    measureTable_->setSelectionMode(QAbstractItemView::NoSelection);
    measureTable_->setMinimumWidth(260);
    scopePanel_ = new ScopePanel;
    auto* scopeSide = new QWidget;
    auto* scopeSideLayout = new QVBoxLayout(scopeSide);
    scopeSideLayout->setContentsMargins(0, 0, 0, 0);
    scopeSideLayout->setSpacing(0);
    scopeSideLayout->addWidget(scopePanel_);
    scopeSideLayout->addWidget(measureTable_, 1);
    scopeSide->setMaximumWidth(420);
    scopePanel_->hide();
    signalList_ = new QListWidget;
    signalList_->setToolTip(tr("Modo SPICE: marque os sinais para ver. Também dá para clicar nos fios e "
                               "componentes do desenho."));
    signalList_->setMaximumWidth(200);
    signalList_->hide();
    connect(signalList_, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        const std::string key = item->data(Qt::UserRole).toString().toStdString();
        const bool on = item->checkState() == Qt::Checked;
        const bool has = std::find(chosen_.begin(), chosen_.end(), key) != chosen_.end();
        if (on != has) toggleSignal(key);
    });
    auto* scope = new QSplitter(Qt::Horizontal);
    scope->addWidget(signalList_);
    scope->addWidget(wave_);
    scope->addWidget(scopeSide);
    scope->setStretchFactor(0, 0);
    scope->setStretchFactor(1, 1);
    scope->setStretchFactor(2, 0);
    tabs_->addTab(scope, tr("Formas de onda"));
    tabs_->addTab(logic_, tr("Analisador lógico"));
    tabs_->addTab(opTable_, tr("Ponto de operação"));
    tabs_->addTab(netlistView_, tr("Netlist gerada"));
    tabs_->addTab(logView_, tr("Log do simulador"));

    // The results (waveforms, logic analyzer, tables) live in their own
    // window, which can go beside the drawing or to another monitor.
    resultsWindow_ = new QWidget(this, Qt::Window);
    resultsWindow_->setWindowTitle(tr("Resultados · osciloscópio e analisador lógico"));
    auto* rw = new QVBoxLayout(resultsWindow_);
    rw->setContentsMargins(0, 0, 0, 0);
    rw->addWidget(tabs_);
    resizeToScreen(resultsWindow_, {1000, 460});
    resultsWindow_->installEventFilter(new CloseWatcher(resultsWindow_, [this] { resultsAction_->setChecked(false); }));

    library_ = new LibraryPanel(doc_, view_, libs_.get());
    properties_ = new PropertiesPanel(doc_, view_);
    multimeter_ = new MultimeterPanel;
    auto* right = new QSplitter(Qt::Vertical);
    right->addWidget(multimeter_);
    right->addWidget(properties_);
    right->setStretchFactor(1, 1);
    rightColumn_ = right;
    connect(library_, &LibraryPanel::manageRequested, this, &MainWindow::showLibraries);
    connect(properties_, &PropertiesPanel::saveToLibraryRequested, this, [this](int id) { saveToLibrary(id); });
    connect(properties_, &PropertiesPanel::choose3DRequested, this, [this](int id) {
        const auto* part = doc_->schematic().part(id);
        if (!part) return;
        const std::string reference = part->component->reference();
        // Later: the panel that asked is rebuilt when the board opens.
        QTimer::singleShot(0, this, [this, reference] {
            showBoard();
            if (board_) board_->chooseIn3D(reference);
        });
    });
    connect(properties_, &PropertiesPanel::editModelRequested, this, [this](int id) { editModel(id); });
    connect(properties_, &PropertiesPanel::editPartRequested, this, [this](int id) { createComponent(id); });
    connect(properties_, &PropertiesPanel::variantRequested, this,
            [this](int id, const QString& v) { setVariant(id, v.toStdString()); });
    properties_->setLibraries(libs_.get());

    auto* split = new QSplitter;
    split->addWidget(library_);
    // The serial monitor goes under the drawing, to see both at once.
    serial_ = new SerialPanel;
    auto* middle = new QSplitter(Qt::Vertical);
    auto* sheets = new QWidget;
    auto* sheetsColumn = new QVBoxLayout(sheets);
    sheetsColumn->setContentsMargins(0, 0, 0, 0);
    sheetsColumn->setSpacing(0);
    sheetsColumn->addWidget(view_, 1);
    pageBar_ = new PageBar(doc_);
    sheetsColumn->addWidget(pageBar_);
    connect(pageBar_, &PageBar::propertiesRequested, this, [this] { editSheet(true); });
    middle->addWidget(sheets);
    middle->addWidget(serial_);
    middle->setStretchFactor(0, 1);
    middle->setSizes({600, 230});
    middle->setChildrenCollapsible(false);
    serial_->hide();
    connect(serialAction_, &QAction::toggled, this, [this](bool on) {
        // A drawing that filled its area fills the new one.
        if (view_->isFitted()) QTimer::singleShot(0, view_, &SchematicView::fitToView);
        serial_->setVisible(on);
        if (on && simulating_ && talking_) statusLabel_->setText(tr("Microcontrolador rodando em tempo real. Parar encerra."));
    });
    connect(serial_, &SerialPanel::typed, this, [this](const QString& chip, const QByteArray& bytes) {
        if (talking_ && !talking_->sendSerial(chip.toStdString(), bytes.toStdString()))
            statusLabel_->setText(tr("%1 está sem programa: ninguém recebeu o texto.").arg(chip));
    });
    split->addWidget(middle);
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    split->setSizes({210, 1000, 250});
    editorPage_ = split;
    pages_ = new QStackedWidget;
    pages_->addWidget(split);
    setCentralWidget(pages_);
    library_->setMinimumWidth(160);
    properties_->setMinimumWidth(210);

    connect(libraryAction_, &QAction::toggled, library_, &QWidget::setVisible);
    connect(propertiesAction_, &QAction::toggled, this, [this](bool on) {
        properties_->setVisible(on);
        updateRightColumn();
    });
    connect(multimeterAction_, &QAction::toggled, this, [this](bool on) {
        multimeter_->setVisible(on);
        updateRightColumn();
    });
    multimeter_->hide();
    connect(multimeter_, &MultimeterPanel::settingsChanged, this, &MainWindow::updateMultimeter);
    connect(multimeter_, &MultimeterPanel::placeRedLead, this, [this] { view_->action(SchematicView::Command::DmmPlus)->trigger(); });
    connect(multimeter_, &MultimeterPanel::placeBlackLead, this, [this] { view_->action(SchematicView::Command::DmmMinus)->trigger(); });
    connect(wave_, &WaveformView::cursorsChanged, this, &MainWindow::updateMultimeter);
    connect(scopePanel_, &ScopePanel::settingsChanged, this, [this] { wave_->setScope(scopePanel_->settings()); });
    connect(scopePanel_, &ScopePanel::autosetRequested, this, &MainWindow::autosetScope);
    connect(scopePanel_, &ScopePanel::timeCursorsToggled, wave_, &WaveformView::setTimeCursors);
    // Dragging or zooming the screen turns the panel knobs too.
    connect(wave_, &WaveformView::scopeEdited, this, [this] { scopePanel_->setSettings(wave_->scope()); });
    connect(scopePanel_, &ScopePanel::levelCursorsChanged, wave_, &WaveformView::setLevelCursors);
    connect(wave_, &WaveformView::cursorsChanged, this, [this] {
        scopePanel_->setTimeCursorsChecked(wave_->cursorA() && wave_->cursorB());
        scopePanel_->setLevelCursorsChecked(wave_->levelCursors().on);
    });
    connect(resultsAction_, &QAction::toggled, this, [this](bool on) {
        if (on == resultsWindow_->isVisible()) return;
        if (on) {
            resultsWindow_->show();
            resultsWindow_->raise();
        } else {
            resultsWindow_->hide();
        }
    });
    libraryAction_->setChecked(true);
    propertiesAction_->setChecked(true);
    // Results stay hidden until there is something to show.
    resultsAction_->setChecked(false);
    // Small screens: the properties panel starts hidden too.
    if (screenArea(this).width() < 1500) propertiesAction_->setChecked(false);
    connect(view_, &SchematicView::selectionChanged, this, [this] {
        // Selecting one part brings its properties back.
        if (view_->selection().size() == 1 && !propertiesAction_->isChecked()) propertiesAction_->setChecked(true);
    });

    // Status bar: state, cursor, warnings.
    statusLabel_ = new QLabel(tr("Pronto."));
    statusLabel_->setObjectName("statusText");
    coordLabel_ = new QLabel;
    coordLabel_->setObjectName("coordLabel");
    warningLabel_ = new QLabel;
    warningLabel_->setObjectName("warningLabel");
    progress_ = new QProgressBar;
    progress_->setRange(0, 100);
    progress_->setMaximumWidth(160);
    progress_->hide();
    statusBar()->addWidget(statusLabel_, 1);
    statusBar()->addPermanentWidget(coordLabel_);
    statusBar()->addPermanentWidget(progress_);
    statusBar()->addPermanentWidget(warningLabel_);

    connect(view_, &SchematicView::inputChanged, this, &MainWindow::onInputChanged);
    connect(view_, &SchematicView::sheetRequested, this, [this] { editSheet(); });
    connect(view_, &SchematicView::instrumentActivated, this, &MainWindow::onInstrumentActivated);
    connect(view_, &SchematicView::plotPointRequested, this, [this](GridPoint p) {
        // Which net is under the click: the same as a voltage probe there.
        Schematic copy(doc_->pageInCircuit() ? doc_->circuit() : doc_->pageDrawing());
        const int id = copy.addProbe(Probe{0, ProbeKind::Voltage, p, {}});
        auto b = copy.buildCircuit();
        Diagnostics d;
        const NetMap nets = b.circuit->resolveNets(d);
        const auto it = b.voltageProbePin.find(id);
        if (it == b.voltageProbePin.end()) return;
        const std::string net = nets.netOf(it->second);
        if (net == "0") {
            statusLabel_->setText(tr("Esse ponto é o terra: 0 V."));
            return;
        }
        toggleSignal("v:" + net);
    });
    connect(view_, &SchematicView::plotPartRequested, this, [this](int partId) {
        auto b = doc_->circuit().buildCircuit();
        const auto it = b.partToComponent.find(partId);
        if (it == b.partToComponent.end()) return;
        if (const Component* c = b.circuit->find(it->second)) toggleSignal("i:" + c->spiceName());
    });
    connect(modeBox_, &QComboBox::currentIndexChanged, this, [this](int index) {
        QSettings().setValue(QStringLiteral("simulation/spiceMode"), index == 1);
        if (simulating_) stopSimulation();
        view_->setPlotPicking(false);
        view_->setNotice({});
        signalList_->setVisible(index == 1);
        statusLabel_->setText(index == 1 ? tr("Modo SPICE: aperte F5; depois clique nos fios e componentes para ver as curvas.")
                                         : tr("Modo interativo: F5 roda e as entradas mudam ao vivo; Parar libera a edição."));
    });
    connect(view_, &SchematicView::cursorMoved, this, [this](GridPoint p) {
        coordLabel_->setText(tr("x %1 · y %2").arg(p.x).arg(p.y));
    });
    connect(view_, &SchematicView::hintChanged, this, [this](const QString& h) {
        statusLabel_->setText(h.isEmpty() ? tr("Pronto.") : h);
    });

    setStyleSheet(themedCss(QStringLiteral(R"(
        QMainWindow, QWidget { background: #111621; color: #e6eaf2; }
        QMenuBar, QToolBar { background: #0d1119; border: none; }
        QMenuBar::item:selected, QMenu::item:selected { background: #1e2a40; }
        QMenu { background: #151b27; border: 1px solid #2a3344; }
        QToolBar { padding: 2px; spacing: 2px; }
        QToolButton { padding: 4px 8px; border: 1px solid transparent; border-radius: 6px; background: transparent; }
        QToolButton:hover { background: #1a2130; }
        QToolButton:checked { background: #1e2a40; border-color: #3a5a99; }
        QToolBar#topBar QToolButton { border-color: #2a3344; background: #1a2130; padding: 4px 12px; }
        QToolBar#boardBar { border-bottom: 1px solid #1c2433; padding: 3px 4px; }
        QWidget#outlineBar { background: #10151f; border-bottom: 1px solid #1c2433; }
        QWidget#outlineBar QToolButton { padding: 3px 8px; }
        QToolBar#boardBar QToolButton { padding: 5px 9px; }
        QToolBar#boardBar QToolButton#makeBoardButton { background: #2fd27a; color: #08130c; font-weight: bold; }
        QToolBar#boardBar QToolButton#makeBoardButton:hover { background: #4be092; }
        QToolBar#boardBar QToolButton#makeBoardButton:disabled { background: #1d3a2a; color: #6f8f7c; }
        QLabel#boardStep { padding: 3px 0; }
        QWidget#boardStatus, QWidget#boardStatus QLabel { background: #0d1119; }
        QWidget#corner, QLabel#cornerVersion { background: #0d1119; }
        QLabel#cornerVersion { color: #9aa4b5; }
        QToolButton#cornerReport { background: #1a2130; padding: 3px 10px; }
        QToolButton#cornerReport:hover { background: #1e2a40; }
        QToolButton#cornerUpdate { background: #6ea8ff; color: #08130c; font-weight: bold; padding: 3px 12px; }
        QToolBar#tabRow { padding: 4px 4px 0 4px; }
        QTabBar#circuitTabs::tab { background: #151b27; color: #9aa4b5; padding: 5px 10px; margin-right: 3px;
            border: 1px solid #2a3344; border-bottom: none; border-top-left-radius: 7px; border-top-right-radius: 7px;
            max-width: 240px; }
        QTabBar#circuitTabs::tab:hover { background: #1a2130; }
        QTabBar#circuitTabs::tab:selected { background: #1e2a40; color: #e6eaf2; border-color: #3a5a99; }
        QTabBar#pageTabs::tab { background: #151b27; color: #9aa4b5; padding: 3px 10px; margin-right: 3px;
            border: 1px solid #2a3344; border-top: none; border-bottom-left-radius: 6px; border-bottom-right-radius: 6px;
            max-width: 200px; }
        QTabBar#pageTabs::tab:hover { background: #1a2130; }
        QTabBar#pageTabs::tab:selected { background: #1e2a40; color: #e6eaf2; border-color: #3a5a99; }
        QToolButton#newPage { font-weight: bold; padding: 0 7px; }
        QToolButton#linkPages { padding: 2px 8px; }
        QToolButton#linkPages::menu-indicator { image: none; width: 0; }
        QToolButton#closeTab { padding: 0 4px; border: none; border-radius: 4px; color: #9aa4b5; }
        QToolButton#closeTab:hover { background: #2a3344; color: #e6eaf2; }
        QToolButton#newTab { font-size: 16px; font-weight: bold; padding: 1px 9px; }
        QToolButton#newTab::menu-indicator { image: none; width: 0; }
        QToolBar#topBar QToolButton#runButton { background: #2fd27a; color: #08130c; font-weight: bold; border: none; }
        QToolBar#topBar QToolButton#runButton:disabled { background: #1d3a2a; color: #6f8f7c; }
        QToolButton:disabled { color: #5b6577; }
        QComboBox, QLineEdit, QSpinBox, QListWidget, QTreeWidget, QTableWidget, QPlainTextEdit, QUndoView {
            background: #0d1119; border: 1px solid #2a3344; border-radius: 6px; padding: 3px; }
        QPushButton { background: #1a2130; border: 1px solid #2a3344; border-radius: 6px; padding: 5px 10px; }
        QPushButton:checked { background: #1e3a66; border-color: #4f7cd6; }
        QListWidget::item, QTreeWidget::item { padding: 4px; }
        QListWidget::item:selected, QTreeWidget::item:selected, QUndoView::item:selected { background: #1e2a40; }
        QListWidget, QTreeWidget, QUndoView, QTableWidget { selection-background-color: #1e2a40; selection-color: #e6eaf2; }
        QComboBox::drop-down { border: none; width: 20px; }
        QSpinBox::up-button, QSpinBox::down-button { border: none; width: 16px; }
        QComboBox::down-arrow, QSpinBox::down-arrow { image: url(:/interface/seta-baixo.png); width: 10px; height: 7px; }
        QSpinBox::up-arrow { image: url(:/interface/seta-cima.png); width: 10px; height: 7px; }
        QCheckBox::indicator, QAbstractItemView::indicator { width: 14px; height: 14px; border: 1px solid #5b6577;
            border-radius: 4px; background: #0d1119; }
        QCheckBox::indicator:checked, QAbstractItemView::indicator:checked { border-color: #9aa4b5;
            image: url(:/interface/marcado.png); }
        QCheckBox::indicator:disabled { background: #1a2130; border-color: #2a3344; }
        QScrollBar { background: transparent; border: none; }
        QScrollBar:vertical { width: 12px; }
        QScrollBar:horizontal { height: 12px; }
        QScrollBar::handle { background: #3a4455; border-radius: 4px; margin: 2px; }
        QScrollBar::handle:vertical { min-height: 28px; }
        QScrollBar::handle:horizontal { min-width: 28px; }
        QScrollBar::handle:hover { background: #5b6577; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
        QToolBar QLabel, QStatusBar QLabel, QWidget#analysisBar, QWidget#analysisPage { background: transparent; }
        QHeaderView::section { background: #151b27; color: #9aa4b5; border: none; padding: 3px; }
        QTabWidget::pane { border: 1px solid #2a3344; }
        QTabBar::tab { background: #151b27; padding: 6px 12px; color: #9aa4b5; }
        QTabBar::tab:selected { background: #1e2a40; color: #e6eaf2; }
        QFrame#startSide { background: #0d1119; border-right: 1px solid #1c2433; }
        QFrame#startSide QLabel { background: transparent; }
        QFrame#startSide QPushButton { background: transparent; border: 1px solid transparent; border-radius: 8px;
            padding: 8px 10px; text-align: left; font-size: 14px; }
        QFrame#startSide QComboBox { background: #111621; padding: 5px 8px; }
        QFrame#startSide QPushButton:hover { background: #1a2130; }
        QFrame#startSide QPushButton:focus { border-color: #4f7cd6; }
        QFrame#startSide QPushButton#startNew { background: #2fd27a; color: #08130c; font-weight: bold; text-align: center;
            padding: 11px; }
        QFrame#startSide QPushButton#startNew:hover { background: #4be092; }
        QFrame#startSide QPushButton#startNew:focus { border-color: #e6eaf2; }
        QLabel#startName { font-size: 24px; font-weight: bold; }
        QLabel#startHeading { font-size: 17px; font-weight: bold; }
        QFrame#startEmpty { border: 1px dashed #2a3344; border-radius: 10px; }
        QFrame#startEmpty QLabel { border: none; }
        QPushButton#primaryButton { background: #2fd27a; color: #08130c; font-weight: bold; border: none; padding: 6px 16px; }
        QPushButton#primaryButton:disabled { background: #1d3a2a; color: #6f8f7c; }
        QLabel#panelTitle { font-weight: bold; font-size: 15px; padding: 2px 0; }
        QLabel#sectionTitle { color: #9aa4b5; font-size: 11px; padding-top: 8px; }
        QLabel#help { color: #9aa4b5; }
        QLabel#error { color: #f5a623; }
        QLabel#timeLabel, QLabel#coordLabel { font-family: monospace; color: #9aa4b5; padding: 0 8px; }
        QLabel#warningLabel { color: #f5a623; font-family: monospace; padding: 0 8px; }
        QStatusBar { background: #0d1119; color: #c9d1de; }
        QProgressBar { border: 1px solid #2a3344; border-radius: 4px; text-align: center; }
        QProgressBar::chunk { background: #2fd27a; }
        QSplitter::handle { background: #0d1119; }
        QLabel#badge, QLabel#badgeOk, QLabel#badgeWarn, QLabel#badgeInfo {
            border: 1px solid #2a3344; border-radius: 8px; padding: 0 6px; font-size: 11px; color: #9aa4b5; }
        QLabel#badgeOk { color: #6fdc9a; border-color: #2c6b45; background: #12261b; }
        QLabel#badgeWarn { color: #f2c46d; border-color: #6b5521; background: #2a2210; }
        QLabel#badgeInfo { color: #8fb8ff; border-color: #34508a; background: #142039; }
        QLabel#number { border: 1px solid #2a3344; border-radius: 13px; background: #1a2130; font-weight: bold; }
        QLabel#infoBox { border: 1px solid #3a5a99; border-radius: 8px; background: #142039; padding: 8px; }
    )")));
}

void MainWindow::createComponent(int partId) {
    ComponentCreator dialog(libs_.get(), &doc_->circuit(), this);
    connect(&dialog, &ComponentCreator::saved, library_, &LibraryPanel::reloadLibrary);
    if (const Part* part = partId > 0 ? doc_->schematic().part(partId) : nullptr)
        if (const BoxDefinition* d = part->component->boxDefinition()) {
            BoxDefinition now = *d;
            const std::string reference = part->component->reference();
            const auto& parts = doc_->board().parts;
            // What it uses on the board of this project wins.
            if (const auto on = std::find_if(parts.begin(), parts.end(), [&](const auto& p) { return !p.boardOnly && p.reference == reference; });
                on != parts.end() && !on->footprint.empty()) {
                now.footprint = pcb::footprintText(on->footprint);
                now.footprintPins = on->pins;
            }
            dialog.editPart(now, QString::fromStdString(d->title));
            connect(&dialog, &ComponentCreator::applied, this, [this, partId, reference](const BoxDefinition& nd, const QString&) {
                doc_->edit(tr("Editar componente"), [&](Schematic& s) {
                    Part* p = s.part(partId);
                    auto* box = p ? dynamic_cast<BoxPart*>(p->component.get()) : nullptr;
                    if (!box) return false;
                    box->setDefinition(nd);
                    return true;
                });
                const Part* p = doc_->schematic().part(partId);
                const std::string id = pcb::footprintId(nd.footprint);
                const auto f = p ? pcb::makeFootprint(id) : std::nullopt;
                if (!f) return;
                doc_->editBoard(tr("Editar componente"), [&](pcb::Board& b) {
                    pcb::BoardPart* on = b.partByReference(reference);
                    if (!on || on->boardOnly) return false;
                    const pcb::FootprintChoice c{id, nd.footprintPins.empty() ? pcb::pinsInOrder(*p->component, *f) : nd.footprintPins, {}, {}};
                    if (on->footprint == c.footprint && on->pins == c.pins) return false;
                    pcb::setFootprint(b, on->id, c);
                    return true;
                });
            });
        }
    dialog.exec();
}

void MainWindow::showLibraries() {
    LibraryDialog dialog(libs_.get(), this);
    connect(&dialog, &LibraryDialog::librariesChanged, library_, &LibraryPanel::reloadLibrary);
    dialog.exec();
}

namespace {
// Runs every Monte Carlo netlist; the result is the first (nominal) run
// with the vectors of the others added as "<name>#mc<k>", put on the
// nominal x axis.
SimulationResult runMonteCarlo(const std::vector<Netlist>& runs) {
    SimulationResult base = NgspiceEngine::instance().run(runs.front());
    const SimVector* scale = base.scale();
    if (!base.ok() || !scale) return base;
    const std::vector<double> x = scale->real;
    const std::string scaleName = scale->name;
    int done = 1;
    for (std::size_t k = 1; k < runs.size(); ++k) {
        const SimulationResult r = NgspiceEngine::instance().run(runs[k]);
        const SimVector* rs = r.scale();
        if (!r.ok() || !rs) continue;
        ++done;
        for (const auto& v : r.vectors) {
            if (v.name == scaleName) continue;
            SimVector out;
            out.name = v.name + "#mc" + std::to_string(k);
            if (v.isComplex()) {
                if (v.complex.size() != x.size()) continue; // AC: same frequencies
                out.complex = v.complex;
            } else if (v.real.size() == x.size() && rs->real == x) {
                out.real = v.real;
            } else {
                out.real.reserve(x.size());
                for (double xi : x) out.real.push_back(r.valueAt(v, xi).value_or(NAN));
            }
            base.vectors.push_back(std::move(out));
        }
    }
    base.log += "\n* Monte Carlo: " + std::to_string(done) + " rodadas\n";
    return base;
}

// Puts a new model on a part, keeping its name and precision level.
std::unique_ptr<Component> keepIdentity(std::unique_ptr<Component> next, const Component& old) {
    if (!next) return nullptr;
    next->setReference(old.reference());
    next->setPrecision(old.precision());
    return next;
}
} // namespace

void MainWindow::setMonteCarloRuns(int runs) {
    mcRuns_ = std::clamp(runs, 1, 200);
    if (mcAction_)
        mcAction_->setText(mcRuns_ > 1 ? tr("Monte Carlo: %1 rodadas…").arg(mcRuns_) : tr("Monte Carlo: desligado…"));
}

void MainWindow::editModel(int partId) {
    const Part* part = partId >= 0 ? doc_->schematic().part(partId) : nullptr;
    SemiconductorEditor editor(libs_.get(), part ? part->component.get() : nullptr, this);
    connect(&editor, &SemiconductorEditor::librarySaved, library_, &LibraryPanel::reloadLibrary);
    if (editor.exec() != QDialog::Accepted || !editor.hasPart()) return;
    part = doc_->schematic().part(partId);
    if (!part) return;
    const QString ref = QString::fromStdString(part->component->reference());
    auto next = keepIdentity(editor.result(part->component->reference()), *part->component);
    if (!next) return;
    auto shared = std::shared_ptr<Component>(std::move(next));
    doc_->edit(tr("Modelo de %1 editado").arg(ref), [&](Schematic& s) {
        Part* p = s.part(partId);
        if (!p) return false;
        p->component = shared->clone();
        return true;
    });
}

bool MainWindow::setVariant(int partId, const std::string& variantId) {
    const Part* part = doc_->schematic().part(partId);
    if (!part || part->component->libraryId().empty()) return false;
    const auto r = libs_->find(part->component->libraryId());
    if (!r) return false;
    const library::Variant* v = r->def->variant(variantId);
    if (!v || v->id != variantId || variantId == part->component->variantId()) return false;
    auto next = keepIdentity(library::instantiate(*r->def, variantId, part->component->reference()), *part->component);
    if (!next) return false;
    const QString ref = QString::fromStdString(part->component->reference());
    const QString label = QString::fromStdString(v->partNumber.empty() ? v->id : v->partNumber);
    auto shared = std::shared_ptr<Component>(std::move(next));
    return doc_->edit(tr("Variante de %1: %2").arg(ref, label), [&](Schematic& s) {
        Part* p = s.part(partId);
        if (!p) return false;
        p->component = shared->clone();
        return true;
    });
}

bool MainWindow::saveToLibrary(int partId, const QString& givenName) {
    const Part* part = doc_->schematic().part(partId);
    if (!part || part->component->isInstrument()) return false;
    const Component& c = *part->component;

    // Start from the library entry it was placed from, or from the basic
    // component of the same kind.
    const library::ComponentDef* src = nullptr;
    if (!c.libraryId().empty())
        if (const auto r = libs_->find(c.libraryId())) src = r->def;
    if (!src)
        for (const auto& lib : libs_->libraries())
            for (const auto& d : lib.components)
                if (!src && lib.basic && d.base == c.kindId()) src = &d;

    QString name = givenName;
    if (name.isEmpty()) {
        const QString base = src ? Language::libraryText(src->name) : UiText::kindName(c.kindId());
        bool ok = false;
        name = QInputDialog::getText(this, tr("Salvar na minha biblioteca"),
                                     tr("Nome do componente (é como ele vai aparecer na lista):"), QLineEdit::Normal,
                                     tr("%1 (meu)").arg(base), &ok)
                   .trimmed();
        if (!ok || name.isEmpty()) return false;
    }

    library::ComponentDef def;
    if (src) def = *src;
    else {
        def.category = "Meus componentes";
        def.levels = {"basico"};
    }
    def.id.clear();
    def.folder.clear();
    def.name = name.toStdString();
    def.author.clear();
    def.license.clear();
    def.origin = {"usuario", "", "", ""};
    library::Variant v;
    if (src)
        if (const library::Variant* sv = src->variant(c.variantId())) v = *sv;
    def.base = c.kindId();
    if (v.id.empty()) v.id = "padrao";
    v.isDefault = true;
    v.parameters.clear();
    for (const auto& info : c.parameters())
        if (const auto value = c.parameter(info.key)) v.parameters.emplace_back(info.key, *value);
    // As it is mounted on the board of this project.
    if (const auto on = std::find_if(doc_->board().parts.begin(), doc_->board().parts.end(), [&](const auto& p) { return p.reference == c.reference(); });
        on != doc_->board().parts.end() && !on->boardOnly && !on->footprint.empty()) {
        library::setFootprint(v, pcb::footprintText(on->footprint), on->pins);
    } else if (const BoxDefinition* box = c.boxDefinition(); box && !box->footprint.empty()) {
        library::setFootprint(v, box->footprint, box->footprintPins);
    }
    def.variants = {v};
    if (const BoxDefinition* box = c.boxDefinition()) {
        def.box = *box;
        def.modelText = box->modelText;
        def.modelName = box->modelName;
        def.modelSubckt = !box->modelText.empty();
        def.modelFile = box->modelText.empty() ? std::string() : std::string("modelo.cir");
    }

    std::string err;
    if (!libs_->saveToUserLibrary(def, &err)) {
        QMessageBox::warning(this, tr("Salvar na minha biblioteca"),
                             tr("Não consegui salvar: %1").arg(QString::fromStdString(err)));
        return false;
    }
    library_->reloadLibrary();
    statusBar()->showMessage(tr("\"%1\" salvo na Minha biblioteca (%2).")
                                 .arg(name, LibraryText::shortPath(libs_->paths().userLibrary().string())),
                             6000);
    return true;
}

// The same as QMenu::addAction with a shortcut, which is only in Qt 6.3.
template <class... Receiver>
static QAction* withKey(QMenu* menu, const QString& text, const QKeySequence& key, Receiver&&... receiver) {
    QAction* a = menu->addAction(text, std::forward<Receiver>(receiver)...);
    a->setShortcut(key);
    return a;
}

void MainWindow::buildMenus() {
    using C = SchematicView::Command;
    auto* file = menuBar()->addMenu(tr("&Arquivo"));
    QAction* newAction = withKey(file, tr("Novo projeto…"), QKeySequence::New, this, &MainWindow::newProject);
    QAction* quickAction = file->addAction(tr("Circuito rápido (sem projeto)"), this, [this] { openInEditor(Schematic()); });
    QAction* openAction = withKey(file, tr("Abrir projeto…"), QKeySequence::Open, this, &MainWindow::open);
    editorActions_ << withKey(file, tr("Salvar"), QKeySequence::Save, this, [this] { save(false); });
    editorActions_ << withKey(file, tr("Salvar como…"), QKeySequence::SaveAs, this, [this] { save(true); });
    editorActions_ << withKey(file, tr("Fechar a aba"), QKeySequence::Close, this, [this] { closeCircuit(current_); });
    file->addSeparator();
    sheetAction_ = file->addAction(tr("Folha do esquema…"), this, [this] { editSheet(); });
    sheetAction_->setObjectName(QStringLiteral("editSheet"));
    QAction* pdfAction = withKey(file, tr("Exportar esquema em PDF…"), QKeySequence::Print, this, [this] { exportSchematic(); });
    pdfAction->setObjectName(QStringLiteral("exportSchematic"));
    editorActions_ << sheetAction_ << pdfAction;
    file->addSeparator();
    auto* examples = file->addMenu(tr("Abrir exemplo"));
    for (const auto& ex : exampleCatalog(libs_->paths().basicLibrary))
        examples->addAction(ex.title, this, [this, id = ex.id] { openExample(id); })->setToolTip(ex.description);
    auto* more = new QMenu(newTab_);
    more->addActions({newAction, quickAction, openAction});
    more->addSeparator();
    more->addMenu(examples);
    newTab_->setMenu(more);
    file->addSeparator();
    file->addAction(tr("Bibliotecas de componentes…"), this, &MainWindow::showLibraries);
    file->addAction(tr("Criar componente…"), this, [this] { createComponent(); });
    file->addAction(tr("Ler datasheet em PDF…"), this, [this] {
        DatasheetDialog dialog(DatasheetDialog::Purpose::NewComponent, "diode", libs_.get(), this);
        connect(&dialog, &DatasheetDialog::librarySaved, library_, &LibraryPanel::reloadLibrary);
        dialog.exec();
    });
    file->addAction(tr("Importar modelo do fabricante…"), this, [this] {
        ImportDialog dialog(libs_.get(), this);
        connect(&dialog, &ImportDialog::imported, library_, &LibraryPanel::reloadLibrary);
        dialog.exec();
    });
    file->addAction(tr("Gerar modelo de diodo a partir do datasheet…"), this, [this] {
        GeneratorDialog dialog(libs_.get(), tr("diodo novo"), false, this);
        connect(&dialog, &GeneratorDialog::librarySaved, library_, &LibraryPanel::reloadLibrary);
        dialog.exec();
    });
    file->addAction(tr("Editar modelo de semicondutor…"), this, [this] {
        // The selected part, when it is a semiconductor.
        const auto& sel = view_->selection();
        int id = -1;
        if (sel.size() == 1 && sel.begin()->type == ItemType::Part)
            if (const Part* p = doc_->schematic().part(sel.begin()->id);
                p && dynamic_cast<const Semiconductor*>(p->component.get()))
                id = p->id;
        editModel(id);
    });
    file->addSeparator();
    withKey(file, tr("Sair"), QKeySequence::Quit, this, &QWidget::close);

    auto* edit = menuBar()->addMenu(tr("&Editar"));
    // The toolbar shows only arrows for undo/redo; the menu spells them out.
    for (auto [c, name] : {std::pair{C::Undo, tr("Desfazer")}, std::pair{C::Redo, tr("Refazer")}}) {
        QAction* target = view_->action(c);
        QAction* item = edit->addAction(name, target, &QAction::trigger);
        item->setShortcut(target->shortcut());
        item->setShortcutContext(Qt::WidgetShortcut); // the real shortcut stays on the canvas action
        item->setEnabled(target->isEnabled());
        connect(target, &QAction::enabledChanged, item, &QAction::setEnabled);
    }
    edit->addSeparator();
    for (C c : {C::Copy, C::Paste, C::Delete, C::SelectAll}) edit->addAction(view_->action(c));
    edit->addSeparator();
    for (C c : {C::AddComponent, C::Wire, C::Label, C::Box, C::Text, C::Move, C::Rotate, C::Mirror}) edit->addAction(view_->action(c));

    auto* viewMenu = menuBar()->addMenu(tr("&Ver"));
    viewMenu->addAction(boardAction_);
    viewMenu->addSeparator();
    viewMenu->addAction(view_->action(C::Fit));
    viewMenu->addAction(view_->action(C::GridSnap));
    viewMenu->addSeparator();
    viewMenu->addAction(libraryAction_);
    viewMenu->addAction(propertiesAction_);
    viewMenu->addAction(resultsAction_);
    viewMenu->addAction(multimeterAction_);
    viewMenu->addAction(serialAction_);
    viewMenu->addAction(quickPartsAction_);
    viewMenu->addSeparator();
    // Also from the start screen, where this menu is hidden.
    for (auto [step, name, keys] : {std::tuple{1, tr("Próximo circuito aberto"), QKeySequence(Qt::CTRL | Qt::Key_Tab)},
                                    std::tuple{-1, tr("Circuito aberto anterior"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab)}}) {
        QAction* a = viewMenu->addAction(name, this, [this, step = step] {
            const int n = circuitCount();
            if (n > 0) activateCircuit(onStartPage() ? current_ : (current_ + step + n) % n);
        });
        a->setShortcut(keys);
        addAction(a);
    }

    auto* sim = menuBar()->addMenu(tr("&Simulação"));
    sim->addAction(runAction_);
    sim->addAction(stopAction_);
    sim->addSeparator();
    mcAction_ = sim->addAction(tr("Monte Carlo: desligado…"), this, [this] {
        bool ok = false;
        const int n = QInputDialog::getInt(
            this, tr("Monte Carlo"),
            tr("Quantas rodadas? (1 = desligado)\n\n"
               "Funciona nos dois modos (interativo e SPICE). Cada rodada sorteia novos valores, dentro da tolerância ou da faixa mín./máx. do "
               "datasheet, para os componentes no nível Avançado. As curvas de todas as rodadas aparecem juntas no gráfico."),
            mcRuns_, 1, 200, 1, &ok);
        if (ok) setMonteCarloRuns(n);
    });
    sim->addSeparator();
    sim->addAction(view_->action(C::VoltageProbe));
    sim->addAction(view_->action(C::CurrentProbe));
    sim->addAction(view_->action(C::DmmPlus));
    sim->addAction(view_->action(C::DmmMinus));

    editorMenus_ = {edit, viewMenu, sim};
    drawingActions_ = {libraryAction_, propertiesAction_, resultsAction_, multimeterAction_, serialAction_, quickPartsAction_};
    editorActions_ << drawingActions_ << boardAction_;

    auto* prefs = menuBar()->addMenu(tr("&Preferências"));
    auto choices = [this, prefs](const QString& title, const auto& items, const QString& current, auto choose) {
        auto* menu = prefs->addMenu(title);
        auto* group = new QActionGroup(menu);
        for (const auto& [id, name] : items) {
            QAction* a = menu->addAction(name, this, [choose, id = id] { choose(id); });
            a->setCheckable(true);
            a->setChecked(id == current);
            group->addAction(a);
        }
    };
    choices(tr("Tema"), Theme::all(), Theme::current(), [this](const QString& id) { chooseTheme(id); });
    choices(tr("Idioma (Language)"), Language::all(), Language::current(), [this](const QString& code) { chooseLanguage(code); });

    auto* help = menuBar()->addMenu(tr("A&juda"));
    if (!Language::manualFile().isEmpty())
        help->addAction(tr("Manual de uso (PDF)"), this, [this] {
            const QString file = Language::manualFile();
            if (!QDesktopServices::openUrl(QUrl::fromLocalFile(file)))
                QMessageBox::information(this, tr("Manual de uso (PDF)"), tr("Não foi possível abrir o PDF. Ele está em %1").arg(file));
        })->setObjectName(QStringLiteral("openManual"));
    withKey(help, tr("Atalhos do teclado"), QKeySequence(Qt::Key_F1), this, [this] {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Atalhos do teclado"));
        auto* l = new QVBoxLayout(&dialog);
        l->addWidget(PropertiesPanel::createShortcutsTable(), 1);
        l->addWidget(new QLabel(UiText::notationTable()));
        dialog.resize(440, 640);
        dialog.exec();
    });
    help->addAction(tr("Relatar um defeito…"), this, &MainWindow::reportBug)->setObjectName(QStringLiteral("reportBug"));
    if (UpdateCheck::instance().available()) {
        QAction* notice = help->addAction(tr("Avisar quando houver versão nova"));
        notice->setCheckable(true);
        notice->setChecked(UpdateCheck::enabled());
        notice->setToolTip(tr("Uma vez por dia, pergunta ao GitHub qual é a última versão. Nada é instalado sozinho."));
        help->setToolTipsVisible(true);
        connect(notice, &QAction::toggled, this, [](bool on) { UpdateCheck::instance().setEnabled(on); });
    }
    help->addAction(tr("Sobre"), this, [this] {
        QMessageBox box(this);
        box.setWindowTitle(tr("Sobre o %1").arg(Brand::name()));
        const qreal dpr = devicePixelRatioF();
        QPixmap art(QSizeF(QSizeF(190, 200) * dpr).toSize());
        art.setDevicePixelRatio(dpr);
        art.fill(Qt::transparent);
        QPainter p(&art);
        Brand::paintLogo(p, QRectF(30, 0, 130, 130), Brand::Style::Traces);
        Brand::paintName(p, QRectF(0, 136, 190, 64), Brand::Style::Traces);
        p.end();
        box.setIconPixmap(art);
        box.setText(tr("<b>%3</b> %1<br>%4.<br>"
                              "Licença GPLv3. Usa ngspice (BSD modificado) e Qt (LGPLv3).<br>"
                              "Compilação: %2")
                               .arg(QStringLiteral(SIMC_VERSION), QStringLiteral(SIMC_BUILD_INFO), Brand::name(), Brand::tagline()));
        box.exec();
    });
    buildCorner();
}

void MainWindow::reportBug() {
    BugReportDialog(onStartPage() ? nullptr : &doc_->schematic(), logView_->toPlainText(), netlistView_->toPlainText(), this).exec();
}

// Right end of the menu bar: report a bug, the version, and a button when
// there is a newer one.
void MainWindow::buildCorner() {
    auto* corner = new QWidget;
    corner->setObjectName(QStringLiteral("corner"));
    auto* row = new QHBoxLayout(corner);
    row->setContentsMargins(0, 3, 8, 3);
    row->setSpacing(10);
    auto* report = new QToolButton;
    report->setObjectName(QStringLiteral("cornerReport"));
    report->setIcon(lineIcon(QStringLiteral("bug")));
    report->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    report->setText(tr("Relatar um defeito"));
    report->setFocusPolicy(Qt::NoFocus);
    connect(report, &QToolButton::clicked, this, &MainWindow::reportBug);
    auto* version = new QLabel(QStringLiteral("v" SIMC_VERSION));
    version->setObjectName(QStringLiteral("cornerVersion"));
    updateButton_ = new QToolButton;
    updateButton_->setObjectName(QStringLiteral("cornerUpdate"));
    updateButton_->setFocusPolicy(Qt::NoFocus);
    connect(updateButton_, &QToolButton::clicked, this,
            [] { QDesktopServices::openUrl(UpdateCheck::instance().newer().page); });
    row->addWidget(report);
    row->addWidget(version);
    row->addWidget(updateButton_);
    menuBar()->setCornerWidget(corner);
    connect(&UpdateCheck::instance(), &UpdateCheck::changed, this,
            [this] { showUpdate(UpdateCheck::instance().newer().version); });
    showUpdate(UpdateCheck::instance().newer().version);
}

void MainWindow::showUpdate(const QString& version) {
    updateButton_->setText(tr("Atualizar para %1").arg(version));
    updateButton_->setToolTip(tr("Abre a página da versão nova, com o que mudou e o instalador."));
    updateButton_->setVisible(!version.isEmpty());
    // The menu bar only looks at the size of the corner when it is laid out.
    QWidget* corner = menuBar()->cornerWidget();
    corner->layout()->activate();
    corner->adjustSize();
    QResizeEvent resized(menuBar()->size(), menuBar()->size());
    QCoreApplication::sendEvent(menuBar(), &resized);
}

// --- files ----------------------------------------------------------------

void MainWindow::updateTitle() {
    syncTabs();
    if (onStartPage()) {
        setWindowTitle(Brand::name());
        return;
    }
    const QString name = current_ >= 0 ? circuitName(circuits_[current_]) : QString();
    setWindowTitle(QStringLiteral("%1%2 — %3").arg(name, doc_->isModified() ? QStringLiteral("*") : QString(), Brand::name()));
}

bool MainWindow::maybeSave() {
    finishRun(); // closing ends the simulation
    if (simulating_) stopSimulation();
    if (current_ < 0 || !doc_->isModified()) return true;
    const auto answer = QMessageBox::question(
        this, tr("Salvar alterações?"),
        tr("O circuito %1 tem alterações que não foram salvas. Quer salvar antes?").arg(circuitName(circuits_[current_])),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Cancel) return false;
    if (answer == QMessageBox::Save) return save(false);
    return true;
}

bool MainWindow::save(bool askPath) {
    QString path = doc_->filePath();
    if (askPath || path.isEmpty()) {
        path = QFileDialog::getSaveFileName(this, tr("Salvar circuito"), path.isEmpty() ? fileDialogFolder() : path, tr(kFileFilter));
        if (path.isEmpty()) return false;
        if (!path.endsWith(QLatin1String(".simc"))) path += QLatin1String(".simc");
        if (const int other = circuitWithFile(path); other >= 0 && other != current_) {
            QMessageBox::warning(this, tr("Não foi possível salvar"),
                                 tr("O arquivo %1 está aberto em outra aba. Feche aquela aba ou escolha outro nome.").arg(path));
            return false;
        }
    }
    QString error;
    if (!SchematicFile::save(doc_->schematic(), path, &error, &doc_->board(), &doc_->memories())) {
        QMessageBox::warning(this, tr("Não foi possível salvar"), error);
        return false;
    }
    doc_->setFilePath(path);
    doc_->markSaved();
    RecentProjects::add(path);
    statusLabel_->setText(tr("Salvo em %1.").arg(path));
    updateTitle();
    return true;
}

bool MainWindow::editSheet(bool properties) {
    if (current_ < 0 || simulating_) return false;
    const int slot = doc_->page();
    const Schematic& all = doc_->schematic();
    const bool several = all.pages().size() > 1;
    SheetDialog dialog(doc_->pageDrawing(), circuitName(circuits_[current_]), this);
    if (properties || several) dialog.setPages(all, slot);
    if (properties) dialog.setShown(all.sheet(slot).shown);
    if (dialog.exec() != QDialog::Accepted) return false;
    const DrawingSheet before = all.sheet(slot), after = dialog.sheet();
    const std::string name = dialog.pageName().toStdString();
    const auto links = dialog.links();
    int place = 0;
    while (all.pages()[place].slot != slot) ++place;
    const bool renamed = !name.empty() && name != UiText::pageName(all, place).toStdString();
    const bool relinked = std::any_of(links.begin(), links.end(), [&](const auto& l) { return all.linked(slot, l.first) != l.second; });
    if (!before.shown && !after.shown && !renamed && !relinked) return false;
    const QString what = renamed || relinked ? tr("Propriedades da folha")
                         : !after.shown      ? tr("Tirar a folha")
                         : before.shown      ? tr("Mudar a folha")
                                             : tr("Pôr a folha %1").arg(QLatin1String(DrawingSheet::paperName(after.paper)));
    doc_->edit(what, [&](Schematic& s) {
        s.setSheet(after, slot);
        if (renamed) s.renamePage(slot, name);
        for (const auto& [other, on] : links) s.setLinked(slot, other, on);
        return true;
    });
    const bool moved = before.shown != after.shown || before.paper != after.paper || before.landscape != after.landscape ||
                       before.step != after.step || before.x != after.x || before.y != after.y;
    if (moved) view_->fitToView();
    return after.shown;
}

bool MainWindow::exportSchematic(QString path) {
    if (current_ < 0) return false;
    // The page comes first: without it there is nothing to lay on the paper.
    if (!doc_->pageDrawing().sheet().shown) {
        if (simulating_) {
            statusLabel_->setText(tr("Aperte Parar antes de criar a folha do esquema."));
            return false;
        }
        if (!editSheet()) return false;
    }
    // The other sheets that have no frame yet come out with one like this;
    // the empty ones are left out.
    const DrawingSheet like = doc_->schematic().sheet(doc_->page());
    Schematic all = doc_->schematic();
    std::set<int> used;
    for (int i = 0; i < int(doc_->schematic().pages().size()); ++i) {
        const int slot = doc_->schematic().pages()[i].slot;
        const Schematic one = doc_->schematic().only({slot});
        if (!one.sheet().shown && one.empty()) continue;
        used.insert(slot);
        if (one.sheet().shown) continue;
        DrawingSheet fresh = SheetDialog::suggested(one, UiText::pageName(all, i));
        fresh.company = like.company;
        fresh.author = like.author;
        fresh.logo = like.logo;
        fresh.date = like.date;
        fresh.revision = like.revision;
        all.setSheet(fresh, slot);
    }
    if (used.size() < all.pages().size()) {
        all = all.only(used);
        auto pages = all.pages(); // counted again, without the empty ones
        for (auto& p : pages) p.sheet.place = p.sheet.total = 0;
        all.setPages(std::move(pages));
    }
    PrintDialog dialog(all, doc_->page(), this);
    if (dialog.exec() != QDialog::Accepted) return false;
    const QString name = circuitName(circuits_[current_]);
    if (path.isEmpty()) {
        const QString folder = doc_->filePath().isEmpty() ? fileDialogFolder() : QFileInfo(doc_->filePath()).absolutePath();
        const QString file = name + QStringLiteral("-esquema") + (dialog.paper() ? '-' + QString::fromLatin1(DrawingSheet::paperName(*dialog.paper())) : QString()) + QStringLiteral(".pdf");
        path = QFileDialog::getSaveFileName(this, tr("Salvar o esquema em PDF"), QDir(folder).filePath(file), tr("PDF (*.pdf)"));
        if (path.isEmpty()) return false;
        if (!path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive)) path += QStringLiteral(".pdf");
    }
    QString error;
    if (!SchematicPrint::pdf(dialog.chosen(), dialog.paper(), dialog.colour(), like.title.empty() ? name : QString::fromStdString(like.title), path, &error)) {
        QMessageBox::warning(this, tr("Não foi possível exportar"), error);
        return false;
    }
    statusLabel_->setText(tr("Salvo em %1.").arg(path));
    return true;
}

void MainWindow::open() {
    const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Abrir projeto"), fileDialogFolder(), tr(kFileFilter));
    for (const QString& path : paths) openFile(path);
}

void MainWindow::newProject() {
    NewProjectDialog dialog(exampleCatalog(libs_->paths().basicLibrary), this);
    if (dialog.exec() != QDialog::Accepted) return;
    QString path, error;
    if (!Project::create(dialog.folder(), dialog.name(), dialog.startingCircuit(), &path, &error)) {
        QMessageBox::warning(this, tr("Não foi possível criar o projeto"), error);
        return;
    }
    if (dialog.startsLive()) setSpiceMode(false);
    openFile(path);
}

void MainWindow::openExample(const QString& id) {
    for (const auto& ex : exampleCatalog(libs_->paths().basicLibrary))
        if (ex.id == id) {
            if (ex.live) setSpiceMode(false); // to see it live
            openInEditor(ex.build(), {}, ex.title);
            return;
        }
}

// Logic wired to analog parts (a push button, a real LED, a 7-segment display)
// only comes to life in the accurate mode.
static bool needsAccurateMode(const Schematic& s) {
    return std::any_of(s.parts().begin(), s.parts().end(), [](const Part& p) {
        const std::string kind = p.component->kindId();
        if (kind == "vgen") return p.component->parameter("wave").value_or(0.0) != 0.0; // DC is a plain supply
        return !p.component->isDigital() && kind != "ground" && kind != "vdc" && kind != "vterm" &&
               !p.component->isPassThrough() && kind != "conn-dc" && kind != "conn-usbc"; // plain supplies
    });
}

// Where a live run ends if nobody stops it: ngspice needs an end.
static constexpr double kLiveLimit = 24 * 3600.0;

// What the loose inputs of logic parts do to the circuit, or nothing.
static QString looseInputsNotice(const Circuit& circuit, const NetMap& nets) {
    std::set<std::string> fed; // nets where a level may come from
    for (const auto& c : circuit.components())
        for (int i = 0; i < c->pinCount(); ++i)
            if (!c->isPassThrough() && (!c->isDigital() || c->pins()[i].role == PinRole::Output)) fed.insert(nets.netOf(c->pin(i)));
    QStringList loose;
    for (const auto& c : circuit.components())
        for (int i = 0; c->isDigital() && i < c->pinCount(); ++i)
            if (c->pins()[i].role == PinRole::Input && !fed.count(nets.netOf(c->pin(i))))
                loose << QString::fromStdString(c->reference() + "." + c->pins()[i].name);
    if (loose.isEmpty()) return {};
    const int more = int(loose.size()) - 4;
    QString names = loose.mid(0, 4).join(QStringLiteral(", "));
    if (more > 0) names += MainWindow::tr(" e mais %1").arg(more);
    return MainWindow::tr("Falta fio em: %1 · Entrada solta não é 0 nem 1, e a peça não funciona direito · Ligue no GND para 0 ou no +5 V para 1").arg(names);
}

void MainWindow::openInEditor(Schematic s, const QString& path, const QString& title, pcb::Board board, EditorDocument::Memories memories) {
    leaveCircuit();
    // A blank circuit that nobody touched gives its place.
    const bool reuse = current_ >= 0 && doc_->filePath().isEmpty() && doc_->undoStack()->count() == 0 && !doc_->board().started &&
                       (circuits_[current_].untouched || doc_->schematic().empty());
    if (!reuse) {
        EditorDocument* doc = current_ < 0 ? doc_ : new EditorDocument(this);
        circuits_.push_back({doc, {}, {}, defaultAnalysis_, false, false});
        current_ = circuitCount() - 1;
    }
    circuits_[current_].untouched = false;
    circuits_[current_].title = !path.isEmpty() ? QString() : !title.isEmpty() ? title : freeTitle();
    restoreCircuit(current_);
    showEditor();
    const bool digital = std::any_of(s.parts().begin(), s.parts().end(), [](const Part& p) { return p.component->isDigital(); });
    if (digital) analysisPanel_->setDigitalMode(needsAccurateMode(s) ? AnalysisPanel::DigitalMode::Accurate : AnalysisPanel::DigitalMode::Fast);
    doc_->reset(std::move(s), path, std::move(board), std::move(memories));
    // The editor gets its final size only after this event.
    QMetaObject::invokeMethod(view_, &SchematicView::fitToView, Qt::QueuedConnection);
    view_->setFocus();
}

// --- open circuits ------------------------------------------------------------

void MainWindow::leaveCircuit() {
    // A value being typed goes to the part it belongs to.
    if (QWidget* w = focusWidget()) w->clearFocus();
    if (simulating_) stopSimulation();
    dropRun();
    if (current_ < 0) return;
    if (board_) board_->stopWork();
    if (!onStartPage()) circuits_[current_].onBoard = onBoardPage();
    circuits_[current_].viewport = view_->viewport();
    circuits_[current_].analysis = analysisPanel_->state();
}

void MainWindow::clearResults() {
    chosen_.clear();
    signalList_->clear();
    plotted_.clear();
    probeVector_.clear();
    scopeStopTime_ = -1;
    wave_->clear();
    logic_->clear();
    opTable_->setRowCount(0);
    measureTable_->setRowCount(0);
    netlistView_->clear();
    logView_->clear();
    ++serialRun_;
    serial_->reset();
    updateMultimeter();
}

void MainWindow::useDocument(EditorDocument* doc) {
    disconnect(doc_, nullptr, this, nullptr);
    disconnect(doc_->undoStack(), nullptr, this, nullptr);
    disconnect(doc_->boardStack(), nullptr, this, nullptr);
    doc_ = doc;
    connect(doc_, &EditorDocument::changed, this, &MainWindow::onDocumentChanged);
    connect(doc_->undoStack(), &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);
    connect(doc_->boardStack(), &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);
    connect(doc_, &EditorDocument::memoryChanged, this, &MainWindow::updateTitle);
    if (board_) board_->setDocument(doc_);
    view_->setDocument(doc_);
    library_->setDocument(doc_);
    properties_->setDocument(doc_);
    pageBar_->setDocument(doc_);
    clearResults();
    onDocumentChanged();
}

void MainWindow::restoreCircuit(int index) {
    current_ = index;
    const OpenCircuit c = circuits_[index];
    useDocument(c.doc);
    analysisPanel_->setState(c.analysis);
    view_->setViewport(c.viewport);
    if (c.viewport.fitted) QMetaObject::invokeMethod(view_, &SchematicView::fitToView, Qt::QueuedConnection);
}

void MainWindow::activateCircuit(int index) {
    if (index < 0 || index >= circuitCount() || (index == current_ && !onStartPage())) return;
    const bool stopped = simulating_;
    leaveCircuit();
    restoreCircuit(index);
    showEditor();
    view_->setFocus();
    if (circuits_[index].onBoard) showBoard();
    if (stopped) statusLabel_->setText(tr("A simulação parou, porque você mudou de aba."));
}

bool MainWindow::closeCircuit(int index) {
    if (index < 0 || index >= circuitCount()) return true;
    if (index == current_) finishRun();
    if (circuits_[index].doc->isModified()) {
        activateCircuit(index); // the user sees what the question is about
        if (!maybeSave()) return false;
    }
    removeCircuit(index);
    return true;
}

void MainWindow::removeCircuit(int index) {
    if (index != current_) {
        circuits_[index].doc->deleteLater();
        circuits_.erase(circuits_.begin() + index);
        if (index < current_) --current_;
        syncTabs();
        return;
    }
    leaveCircuit();
    EditorDocument* closed = doc_;
    circuits_.erase(circuits_.begin() + index);
    if (circuits_.empty()) {
        current_ = -1;
        doc_->reset(Schematic());
        showStartPage();
        return;
    }
    const bool home = onStartPage();
    restoreCircuit(std::min(index, circuitCount() - 1));
    closed->deleteLater();
    if (!home) {
        showEditor();
        view_->setFocus();
        if (circuits_[current_].onBoard) showBoard();
    }
    updateTitle();
}

int MainWindow::circuitWithFile(const QString& path) const {
    const auto same = [](const QString& a, const QString& b) {
        const QString ca = QFileInfo(a).canonicalFilePath(), cb = QFileInfo(b).canonicalFilePath();
        return ca.isEmpty() || cb.isEmpty() ? QFileInfo(a).absoluteFilePath() == QFileInfo(b).absoluteFilePath() : ca == cb;
    };
    for (int i = 0; i < circuitCount(); ++i)
        if (const QString& p = circuits_[i].doc->filePath(); !p.isEmpty() && same(p, path)) return i;
    return -1;
}

QString MainWindow::circuitName(const OpenCircuit& c) const {
    return c.doc->filePath().isEmpty() ? c.title : QFileInfo(c.doc->filePath()).completeBaseName();
}

QString MainWindow::freeTitle() const {
    for (int n = 1;; ++n) {
        const QString title = tr("Sem nome %1").arg(n);
        if (std::none_of(circuits_.begin(), circuits_.end(), [&](const OpenCircuit& c) { return c.title == title; })) return title;
    }
}

void MainWindow::syncTabs() {
    const QSignalBlocker quiet(tabBar_);
    while (tabBar_->count() > circuitCount() + 1) tabBar_->removeTab(tabBar_->count() - 1);
    while (tabBar_->count() < circuitCount() + 1) {
        const int tab = tabBar_->addTab(QString());
        auto* close = new QToolButton;
        close->setObjectName("closeTab");
        close->setText(QStringLiteral("×"));
        close->setFocusPolicy(Qt::NoFocus);
        close->setToolTip(tr("Fechar a aba (Ctrl+W)"));
        // Later: closing the tab destroys this button.
        connect(close, &QToolButton::clicked, this, [this, close] {
            for (int i = 1; i < tabBar_->count(); ++i)
                if (tabBar_->tabButton(i, QTabBar::RightSide) == close) {
                    closeCircuit(i - 1);
                    return;
                }
        }, Qt::QueuedConnection);
        tabBar_->setTabButton(tab, QTabBar::RightSide, close);
    }
    for (int i = 0; i < circuitCount(); ++i) {
        const OpenCircuit& c = circuits_[i];
        // In a tab "&" would underline the next letter.
        const QString text = circuitName(c).replace('&', QLatin1String("&&")) + (c.doc->isModified() ? QStringLiteral(" ●") : QString());
        if (tabBar_->tabText(i + 1) != text) tabBar_->setTabText(i + 1, text);
        tabBar_->setTabToolTip(i + 1, c.doc->filePath().isEmpty() ? tr("%1 (ainda não foi salvo)").arg(circuitName(c)) : c.doc->filePath());
    }
    tabBar_->setCurrentIndex(onStartPage() ? 0 : current_ + 1);
    // With nothing open, the start screen has no need for tabs.
    tabRow_->setVisible(circuitCount() > 0);
}

void MainWindow::adopt(MainWindow& other) {
    EditorDocument* mine = doc_;
    circuits_ = std::move(other.circuits_);
    current_ = std::exchange(other.current_, -1);
    other.circuits_.clear();
    for (const OpenCircuit& c : circuits_) c.doc->setParent(this);
    if (current_ < 0) {
        doc_->reset(Schematic());
        updateTitle();
        return;
    }
    restoreCircuit(current_);
    mine->deleteLater();
}

void MainWindow::dropRun() {
    // The thread may be over with its result still on the way here.
    if (awaitingResult_) {
        dropResult_ = true;
        if (eventSim_) eventSim_->requestStop();
        runner_.stop();
    }
    lastResult_.reset();
}

void MainWindow::showEditor() {
    pages_->setCurrentWidget(editorPage_);
    topBar_->show();
    fitTopBar();
    statusBar()->show();
    for (QMenu* m : editorMenus_) m->menuAction()->setVisible(true);
    for (QAction* a : editorActions_) a->setEnabled(true);
    runAction_->setEnabled(!simulating_);
    updateTitle();
}

// Rodar and Parar are always in sight. What does not fit beside them leaves
// in this order: the computed step, the simulation time, and at last the
// analysis settings, which go to a row of their own.
void MainWindow::fitTopBar() {
    if (onStartPage() || onBoardPage()) {
        analysisRow_->hide();
        return;
    }
    // Room for the longest usual texts, so that the bar does not change while
    // the simulation runs.
    int time = 0;
    for (const QString& s : {tr("editando · simulação parada"), tr("resposta em frequência calculada")})
        time = std::max(time, timeLabel_->fontMetrics().horizontalAdvance(s));
    timeLabel_->setMinimumWidth(time + 12);

    auto arrange = [this](bool hints, bool showTime, bool ownRow) {
        analysisPanel_->setHintsVisible(hints);
        timeAction_->setVisible(showTime);
        if (ownRow != analysisRow_->actions().contains(analysisAction_)) {
            (ownRow ? topBar_ : analysisRow_)->removeAction(analysisAction_);
            if (ownRow) analysisRow_->addAction(analysisAction_);
            else topBar_->insertAction(spacerAction_, analysisAction_);
            analysisPanel_->show();
        }
        analysisRow_->setVisible(ownRow);
        analysisPanel_->layout()->activate();
        topBar_->layout()->invalidate();
        return topBar_->sizeHint().width() <= width();
    };
    if (!arrange(true, true, false) && !arrange(false, true, false) && !arrange(false, false, false) &&
        !arrange(true, true, true))
        arrange(true, false, true);
}

void MainWindow::resizeEvent(QResizeEvent* e) {
    QMainWindow::resizeEvent(e);
    fitTopBar();
    // The system maximizes the window some time after it is shown: a drawing
    // that was filling the old size fills the new one. If the user already
    // zoomed or moved the drawing, it stays as it is.
    if (view_ && view_->isFitted()) QMetaObject::invokeMethod(view_, &SchematicView::fitToView, Qt::QueuedConnection);
}

bool MainWindow::onStartPage() const { return start_ && pages_->currentWidget() == start_; }

// --- printed circuit board ------------------------------------------------------

bool MainWindow::onBoardPage() const { return board_ && pages_->currentWidget() == board_; }

void MainWindow::showBoard() {
    if (current_ < 0 || onBoardPage()) return;
    if (QWidget* w = focusWidget()) w->clearFocus(); // a value being typed
    if (simulating_) stopSimulation();
    if (!board_) {
        board_ = new BoardPage(doc_);
        pcb::PartInfo info;
        info.value = [](const Component& c) {
            // A chip has no value: its name says what to buy.
            if (const BoxDefinition* d = c.boxDefinition(); d && !d->title.empty()) return d->title;
            return UiText::valueText(c).toStdString();
        };
        info.footprint = [this](const Component& c) {
            pcb::FootprintChoice choice;
            // A part made by the user carries its own.
            if (const BoxDefinition* d = c.boxDefinition(); d && !d->footprint.empty()) {
                choice.footprint = d->footprint;
                choice.pins = d->footprintPins;
            } else {
                const auto r = c.libraryId().empty() ? std::nullopt : libs_->find(c.libraryId());
                const library::Variant* v = r ? r->def->variant(c.variantId()) : nullptr;
                if (!v) return choice;
                choice.footprint = library::footprintOf(*v);
                choice.pins = v->footprintPins;
            }
            choice.footprint = pcb::footprintId(choice.footprint);
            return choice;
        };
        board_->setPartInfo(std::move(info));
        board_->setAnalysis([this] { return analysisPanel_->analysis().value_or(OpAnalysis{}); });
        board_->setFootprintFolder(OwnFootprints::standardFolder(libs_->paths()));
        connect(board_, &BoardPage::saveToLibraryRequested, this, [this](const QString& reference) {
            for (const auto& p : doc_->schematic().parts())
                if (p.component->reference() == reference.toStdString()) {
                    saveToLibrary(p.id);
                    return;
                }
        });
        connect(board_, &BoardPage::backRequested, this, &MainWindow::showSchematic);
        pages_->addWidget(board_);
    }
    circuits_[current_].untouched = false;
    circuits_[current_].onBoard = true;
    board_->setCircuitName(circuitName(circuits_[current_]));
    resultsAction_->setChecked(false);
    pages_->setCurrentWidget(board_);
    topBar_->hide();
    analysisRow_->hide();
    statusBar()->hide();
    // What acts on the drawing waits for it to come back.
    for (QMenu* m : editorMenus_) m->menuAction()->setVisible(false);
    for (QAction* a : drawingActions_) a->setEnabled(false);
    runAction_->setEnabled(false);
    updateTitle();
    board_->enter();
}

void MainWindow::showSchematic() {
    if (!onBoardPage()) return;
    board_->stopWork();
    circuits_[current_].onBoard = false;
    showEditor();
    view_->setFocus();
}

void MainWindow::chooseTheme(const QString& id) {
    if (id == Theme::current()) return;
    appSettings().setValue(QStringLiteral("aparencia/tema"), id);
    Theme::setCurrent(id);
    Theme::applyPalette();
    QApplication::setWindowIcon(Brand::icon());
    rebuild();
}

void MainWindow::chooseLanguage(const QString& code) {
    if (code == Language::current()) return;
    appSettings().setValue(QStringLiteral("aparencia/idioma"), code);
    Language::apply(code);
    rebuild();
}

void MainWindow::rebuild() {
    // Later: the menu or list that was clicked belongs to this window.
    QTimer::singleShot(0, this, [this] {
        const bool home = onStartPage(), board = onBoardPage();
        leaveCircuit();
        auto* next = new MainWindow;
        next->adopt(*this);
        next->setAttribute(Qt::WA_DeleteOnClose, testAttribute(Qt::WA_DeleteOnClose));
        if (home) next->showStartPage();
        else if (board) next->showBoard();
        next->setGeometry(normalGeometry());
        if (isMaximized()) next->showMaximized();
        else next->show();
        hide();
        deleteLater();
    });
}

void MainWindow::showStartPage() {
    if (!start_) {
        start_ = new StartPage(exampleCatalog(libs_->paths().basicLibrary));
        connect(start_, &StartPage::newProjectRequested, this, &MainWindow::newProject);
        connect(start_, &StartPage::openRequested, this, &MainWindow::open);
        connect(start_, &StartPage::blankRequested, this, [this] { openInEditor(Schematic()); });
        connect(start_, &StartPage::librariesRequested, this, &MainWindow::showLibraries);
        connect(start_, &StartPage::createComponentRequested, this, [this] { createComponent(); });
        connect(start_, &StartPage::themeChosen, this, &MainWindow::chooseTheme);
        connect(start_, &StartPage::languageChosen, this, &MainWindow::chooseLanguage);
        connect(start_, &StartPage::exampleChosen, this, &MainWindow::openExample);
        connect(start_, &StartPage::projectChosen, this, [this](const QString& path) {
            if (!openFile(path)) start_->refresh();
        });
        pages_->addWidget(start_);
    } else {
        start_->refresh();
    }
    if (!onStartPage()) leaveCircuit();
    if (current_ >= 0 && circuits_[current_].untouched && doc_->filePath().isEmpty() && doc_->undoStack()->count() == 0 && !doc_->board().started) {
        circuits_.erase(circuits_.begin() + current_);
        current_ = -1;
        doc_->reset(Schematic());
    }
    resultsAction_->setChecked(false);
    multimeterAction_->setChecked(false);
    pages_->setCurrentWidget(start_);
    topBar_->hide();
    analysisRow_->hide();
    statusBar()->hide();
    // The menus and shortcuts of the editor have nothing to act on here.
    for (QMenu* m : editorMenus_) m->menuAction()->setVisible(false);
    for (QAction* a : editorActions_) a->setEnabled(false);
    runAction_->setEnabled(false);
    updateTitle();
}

bool MainWindow::openFile(const QString& path) {
    if (const int open = circuitWithFile(path); open >= 0) {
        activateCircuit(open);
        RecentProjects::add(path);
        return true;
    }
    Schematic s;
    pcb::Board board;
    QString error;
    EditorDocument::Memories memories;
    if (!SchematicFile::load(s, path, &error, &board, &memories)) {
        QMessageBox::warning(this, tr("Não foi possível abrir"), error);
        return false;
    }
    openInEditor(std::move(s), path, {}, std::move(board), std::move(memories));
    RecentProjects::add(path);
    return true;
}

void MainWindow::closeEvent(QCloseEvent* e) {
    finishRun();
    for (int i = 0; i < circuitCount(); ++i) {
        if (!circuits_[i].doc->isModified()) continue;
        activateCircuit(i); // the user sees what the question is about
        if (!maybeSave()) {
            e->ignore();
            return;
        }
    }
    if (simulating_) stopSimulation();
    runner_.stop();
    e->accept();
}

// --- document state ----------------------------------------------------------

void MainWindow::onDocumentChanged() {
    updateTitle();
    // A probe placed during the analysis shows up at once: the interactive
    // run goes on with it, and in SPICE mode the analysis runs again.
    std::string probes;
    for (const auto& pr : doc_->schematic().probes())
        probes += std::to_string(int(pr.kind)) + ":" + std::to_string(pr.pos.x) + "," + std::to_string(pr.pos.y) + ":" +
                  pr.partReference + ";";
    const bool probesMoved = probes != probeSignature_;
    probeSignature_ = probes;
    if (probesMoved && simulating_) {
        onInputChanged();
    } else if (probesMoved && spiceMode() && lastResult_ && lastResult_->ok()) {
        QTimer::singleShot(0, this, [this] {
            if (runner_.isRunning()) return;
            stopAction_->setEnabled(true);
            startRun();
        });
    } else if (!simulating_ && !doc_->circuitKept()) {
        // The drawing changed: the old results no longer match it.
        plotPage_ = -1;
        view_->setPlotPicking(false);
    }
    // The multimeter panel appears by itself when a lead is on the drawing.
    {
        bool leads = false;
        for (const auto& pr : doc_->schematic().probes()) leads |= !isScopeChannel(pr.kind);
        if (leads && !multimeterAction_->isChecked()) multimeterAction_->setChecked(true);
    }
    checkCircuit();
}

void MainWindow::checkCircuit() {
    // Assembly warnings, shown live. They never block the simulation.
    auto built = doc_->circuit().buildCircuit();
    Diagnostics d;
    built.circuit->resolveNets(d);
    if (d.items().empty()) {
        warningLabel_->setText(doc_->circuit().empty() ? QString() : tr("sem avisos"));
        warningLabel_->setToolTip({});
    } else {
        QStringList lines;
        for (const auto& item : d.items()) lines << DiagnosticText::describe(item);
        const Diagnostic& f = d.items().front();
        QString shortText;
        if (f.code == DiagCode::UnconnectedPin)
            shortText = tr("%1 pino %2 solto").arg(QString::fromStdString(f.subject), QString::fromStdString(f.detail));
        else if (f.code == DiagCode::NoGround) shortText = tr("sem terra");
        else if (f.code == DiagCode::EmptyCircuit) shortText = tr("circuito vazio");
        else shortText = lines.front();
        warningLabel_->setText(tr("%n aviso(s): %1", nullptr, int(lines.size())).arg(shortText));
        warningLabel_->setToolTip(lines.join('\n'));
    }
    QStringList sources;
    for (const auto& p : doc_->circuit().parts())
        if (dynamic_cast<const IndependentSource*>(p.component.get()))
            sources << QString::fromStdString(p.component->reference());
    analysisPanel_->setSources(sources);
    bool hasDigital = false;
    for (const auto& p : doc_->circuit().parts()) hasDigital |= p.component->isDigital();
    analysisPanel_->setHasDigital(hasDigital);
    fitTopBar();
}

void MainWindow::onPageChanged() {
    checkCircuit();
    if (simulating_ && !doc_->pageInCircuit())
        statusLabel_->setText(tr("Esta folha não está ligada à que está rodando: ela fica parada."));
    // The curves are of the sheets that ran.
    if (!simulating_ && plotPage_ >= 0) view_->setPlotPicking(doc_->schematic().linked(plotPage_, doc_->page()));
}

void MainWindow::showDiagnostics(const Diagnostics& d) {
    if (d.items().empty()) return;
    QStringList lines;
    for (const auto& item : d.items()) lines << DiagnosticText::describe(item);
    statusLabel_->setText(lines.first() + (lines.size() > 1 ? tr("  (+%1)").arg(lines.size() - 1) : QString()));
    statusLabel_->setToolTip(lines.join('\n'));
}

// --- simulation -------------------------------------------------------------

void MainWindow::runSimulation() {
    if (runner_.isRunning()) return;
    if (spiceMode()) {
        // SPICE mode: one run, the drawing stays editable.
        stopAction_->setEnabled(true);
        startRun();
        return;
    }
    setSimulating(true);
    startRun();
}

bool MainWindow::spiceMode() const { return modeBox_ && modeBox_->currentIndex() == 1; }

void MainWindow::setSpiceMode(bool on) { modeBox_->setCurrentIndex(on ? 1 : 0); }

QString MainWindow::signalName(const std::string& key) const {
    const std::string k = key.substr(2);
    if (key[0] == 'v') {
        const auto it = netName_.find(k);
        return QStringLiteral("V(%1)").arg(it != netName_.end() ? it->second : QString::fromStdString(k));
    }
    const auto it = currentRef_.find(k);
    return QStringLiteral("I(%1)").arg(it != currentRef_.end() ? it->second : QString::fromStdString(k).toUpper());
}

void MainWindow::fillSignalChooser(const SimulationResult& r) {
    signalList_->setVisible(spiceMode());
    if (!spiceMode()) return;
    // What can be plotted: every node voltage and the current of every part.
    std::vector<std::string> keys;
    for (const auto& n : r.nets.netNames())
        if (n != "0" && r.voltage(n)) keys.push_back("v:" + n);
    for (const auto& [spice, ref] : currentRef_)
        if (r.deviceCurrent(spice)) keys.push_back("i:" + spice);
    // Forget choices that no longer exist; start with the named nodes (or
    // the first four) the first time.
    chosen_.erase(std::remove_if(chosen_.begin(), chosen_.end(),
                                 [&](const std::string& k) { return std::find(keys.begin(), keys.end(), k) == keys.end(); }),
                  chosen_.end());
    if (chosen_.empty()) {
        for (const auto& l : doc_->circuit().labels()) {
            const std::string k = "v:" + sanitizeNodeName(l.text);
            if (std::find(keys.begin(), keys.end(), k) != keys.end() &&
                std::find(chosen_.begin(), chosen_.end(), k) == chosen_.end())
                chosen_.push_back(k);
        }
        for (const auto& k : keys)
            if (chosen_.empty() || (chosen_.size() < 4 && doc_->circuit().labels().empty() && k[0] == 'v' &&
                                    std::find(chosen_.begin(), chosen_.end(), k) == chosen_.end()))
                chosen_.push_back(k);
    }
    const QSignalBlocker block(signalList_);
    signalList_->clear();
    for (const auto& k : keys) {
        auto* item = new QListWidgetItem(signalName(k), signalList_);
        item->setData(Qt::UserRole, QString::fromStdString(k));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        const bool on = std::find(chosen_.begin(), chosen_.end(), k) != chosen_.end();
        item->setCheckState(on ? Qt::Checked : Qt::Unchecked);
    }
}

void MainWindow::toggleSignal(const std::string& key) {
    const auto it = std::find(chosen_.begin(), chosen_.end(), key);
    if (it != chosen_.end()) chosen_.erase(it);
    else chosen_.push_back(key);
    {
        const QSignalBlocker block(signalList_);
        for (int i = 0; i < signalList_->count(); ++i) {
            auto* item = signalList_->item(i);
            const std::string k = item->data(Qt::UserRole).toString().toStdString();
            item->setCheckState(std::find(chosen_.begin(), chosen_.end(), k) != chosen_.end() ? Qt::Checked : Qt::Unchecked);
        }
    }
    if (lastResult_ && lastResult_->ok()) showWaveforms(*lastResult_, false);
    if (!resultsAction_->isChecked()) resultsAction_->setChecked(true);
    tabs_->setCurrentWidget(wave_->parentWidget());
}

void MainWindow::onInstrumentActivated(ItemRef item) {
    const Schematic& s = doc_->schematic();
    auto showTab = [this](QWidget* w) {
        resultsAction_->setChecked(true);
        resultsWindow_->raise();
        resultsWindow_->activateWindow();
        tabs_->setCurrentWidget(w);
    };
    if (item.type == ItemType::Probe) {
        for (const auto& pr : s.probes())
            if (pr.id == item.id) {
                if (isScopeChannel(pr.kind)) showTab(wave_->parentWidget());
                else multimeterAction_->setChecked(true);
            }
        return;
    }
    if (item.type == ItemType::Label) {
        showTab(logic_->rows().isEmpty() ? wave_->parentWidget() : static_cast<QWidget*>(logic_));
        return;
    }
    if (const Part* p = s.part(item.id)) {
        const auto* box = dynamic_cast<const BoxPart*>(p->component.get());
        if (box && box->isMicrocontroller()) {
            serialAction_->setChecked(true);
            serial_->showChip(QString::fromStdString(box->reference()));
        } else if (p->component->isDigital()) showTab(logic_);
        else if (p->component->isInstrument()) showTab(wave_->parentWidget());
    }
}

void MainWindow::setSimulating(bool on) {
    if (on && !simulating_) simStart_ = std::make_unique<Schematic>(doc_->schematic());
    if (!on && simStart_) {
        // Parar: switches, buttons and potentiometers go back to how they
        // were before Rodar.
        // The probes placed during the run stay, and keep their ids: the
        // results that are about to arrive go by them.
        Schematic back = *simStart_;
        back.takeProbes(doc_->schematic());
        doc_->restoreLive(back);
        simStart_.reset();
    }
    if (on && !simulating_) runPage_ = doc_->page();
    simulating_ = on;
    doc_->holdCircuit(on);
    view_->setSimulating(on);
    pageBar_->setSimulating(on);
    if (!on) view_->setPinLevels({});
    view_->setNotice({});
    // While simulating only the inputs can change; Parar unlocks the rest.
    // The library stays open to browse; placing waits for Parar.
    properties_->setEnabled(!on);
    analysisPanel_->setEnabled(!on);
    library_->setSimulating(on);
    quickParts_->setSimulating(on);
    sheetAction_->setEnabled(!on);
    runAction_->setEnabled(!on);
    stopAction_->setEnabled(on);
    if (!on) {
        rerunPending_ = false;
        reloaded_.clear();
        programs_->clear();
        timeLabel_->setText(tr("editando · simulação parada"));
    }
}

void MainWindow::onInputChanged() {
    if (!simulating_) return; // edited outside a simulation: nothing to redo
    if (!doc_->pageInCircuit()) return; // on a sheet that is not running
    reloaded_.clear(); // said already
    if (liveRun_ && eventSim_ && runner_.isRunning()) {
        // The logic keeps running (and counting) with the switch moved.
        for (const auto& p : doc_->schematic().parts())
            if (p.component->kindId() == "lswitch")
                eventSim_->setSwitch(p.component->reference(), p.component->liveValue() > 0.5);
        return;
    }
    if (liveInputs_ && runner_.isRunning()) {
        // The chip keeps running: the new positions go in through the
        // external sources (docs/co-simulacao.md).
        {
            std::lock_guard<std::mutex> lock(liveInputs_->mutex);
            for (const auto& p : doc_->schematic().parts()) {
                const auto it = liveParts_.find(p.component->reference());
                if (it == liveParts_.end()) continue;
                const auto values = p.component->liveValues();
                for (std::size_t i = 0; i < values.size(); ++i)
                    liveInputs_->values[Component::liveSourceName(it->second, i)] = values[i];
            }
        }
        if (!nonLiveInputs_) return;
        // An input that cannot change while it runs: again from the start.
        rerunPending_ = true;
        runner_.stop();
        return;
    }
    if (runner_.isRunning()) rerunPending_ = true;
    else startRun();
}

// A clock that the chosen way of running cannot show. `stop`: end of the run,
// or 0 when it runs live.
static QString clockNotice(const Circuit& circuit, double stop) {
    for (const auto& c : circuit.components()) {
        if (c->kindId() != "clock") continue;
        const double f = c->parameter("frequency").value_or(1.0);
        const QString name = QString::fromStdString(c->reference());
        if (stop <= 0.0 && f > 20.0)
            return MainWindow::tr("%1 está em %2: rápido demais para o olho · Para acompanhar, use de 1 Hz a 10 Hz")
                .arg(name, UiText::format(f, "Hz"));
        if (stop > 0.0 && 0.5 / f > stop)
            return MainWindow::tr("%1 só dá o primeiro pulso em %2, depois do fim da simulação · Aumente o Tempo total ou a frequência")
                .arg(name, UiText::format(0.5 / f, "s"));
    }
    return {};
}

void MainWindow::startRun() {
    if (runner_.isRunning()) return;
    view_->setNotice({});
    liveInputs_.reset();
    liveRun_ = false;
    QString problem;
    const auto analysis = analysisPanel_->analysis(&problem);
    if (!analysis) {
        statusLabel_->setText(problem);
        setSimulating(false);
        return;
    }
    const Schematic& s = doc_->circuit();
    auto built = s.buildCircuit();

    // AC needs a small-signal input. Use the AC sources; if there are
    // none, the first voltage source becomes the 1 V input.
    if (kindOf(*analysis) == AnalysisKind::Ac) {
        std::vector<IndependentSource*> sources;
        for (const auto& c : built.circuit->components())
            if (auto* src = dynamic_cast<IndependentSource*>(c.get())) sources.push_back(src);
        bool any = false;
        for (auto* src : sources)
            if (std::holds_alternative<SineWave>(src->waveform())) {
                src->setAc(std::get<SineWave>(src->waveform()).amplitude);
                any = true;
            }
        for (auto* src : sources)
            if (!any && src->typeId() == "voltage-source") {
                src->setAc(1.0);
                any = true;
            }
    }

    Diagnostics diag;
    Diagnostics netDiag; // assembly warnings are already shown live
    const NetMap nets = built.circuit->resolveNets(netDiag);

    // Which vector each probe reads.
    probeVector_.clear();
    dmmNet_[0].clear();
    dmmNet_[1].clear();
    dmmClampProbe_ = 0;
    std::optional<int> dmmProbe[2];
    for (const auto& pr : s.probes()) {
        if (pr.kind == ProbeKind::DmmPlus || pr.kind == ProbeKind::DmmMinus) {
            const int k = pr.kind == ProbeKind::DmmPlus ? 0 : 1;
            auto it = built.voltageProbePin.find(pr.id);
            if (it != built.voltageProbePin.end()) {
                dmmNet_[k] = nets.netOf(it->second);
                dmmProbe[k] = pr.id;
            }
        } else if (pr.kind == ProbeKind::Voltage) {
            auto it = built.voltageProbePin.find(pr.id);
            if (it != built.voltageProbePin.end()) probeVector_[pr.id] = "v:" + nets.netOf(it->second);
        } else if (const Component* c = built.circuit->findByReference(pr.partReference)) {
            probeVector_[pr.id] = "i:" + c->spiceName();
        }
    }

    for (int k = 0; k < 2; ++k) {
        dmmName_[k].clear();
        if (dmmNet_[k].empty()) continue;
        dmmName_[k] = dmmNet_[k] == "0" ? QStringLiteral("GND") : tr("nó %1").arg(QString::fromStdString(dmmNet_[k]));
        for (const auto& l : s.labels())
            if (sanitizeNodeName(l.text) == dmmNet_[k]) dmmName_[k] = QString::fromStdString(l.text);
    }
    for (const auto& pr : s.probes())
        if (pr.kind == ProbeKind::Current && probeVector_.count(pr.id)) {
            dmmClampProbe_ = pr.id;
            break;
        }
    // Ohmmeter and diode test: an extra operating point with the sources
    // off, on a fresh copy of the circuit (instruments::ohmmeterTest).
    std::function<std::optional<double>()> ohmTest;
    if (dmmProbe[0] && dmmProbe[1]) {
        auto copy = std::make_shared<Schematic>(s);
        const int red = *dmmProbe[0], black = *dmmProbe[1];
        ohmTest = [copy, red, black]() -> std::optional<double> {
            auto b = copy->buildCircuit();
            const auto r = b.voltageProbePin.find(red), k = b.voltageProbePin.find(black);
            if (r == b.voltageProbePin.end() || k == b.voltageProbePin.end()) return std::nullopt;
            return instruments::ohmmeterTest(*b.circuit, r->second, k->second);
        };
    }

    // Digital parts: LEDs to light and the signals for the logic analyzer.
    bool hasDigital = false;
    ledNet_.clear();
    hexNets_.clear();
    hexFrames_.clear();
    logicSignals_.clear();
    lights_.clear();
    motors_.clear();
    for (const auto& [partId, compId] : built.partToComponent) {
        const Component* c = built.circuit->find(compId);
        if (!c) continue;
        const std::string k = c->kindId();
        if (k == "motor-dc" || k == "motor-dcp" || k == "servo" || k == "stepper" || k == "stepper-uni") {
            std::string name = c->spiceName();
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
            motors_.push_back({partId, k, name});
        }
    }
    for (const auto& [partId, compId] : built.partToComponent) {
        const Component* c = built.circuit->find(compId);
        if (!c || (c->kindId() != "led" && c->kindId() != "lamp")) continue;
        lights_.push_back({partId, nets.netOf(c->pin(0)), nets.netOf(c->pin(1)),
                           std::shared_ptr<Component>(c->clone())});
    }
    for (const auto& [partId, compId] : built.partToComponent) {
        const Component* c = built.circuit->find(compId);
        if (!c || !c->isDigital()) continue;
        hasDigital = true;
        if (c->typeId() == "logic-led") ledNet_[partId] = nets.netOf(c->pin(0));
        if (c->typeId() == "logic-hex")
            for (int i = 0; i < c->pinCount(); ++i) hexNets_[partId].push_back(nets.netOf(c->pin(i)));
    }
    if (hasDigital) {
        // Named nets first (rótulos); without names, every digital output.
        for (const auto& l : s.labels()) {
            const std::string n = sanitizeNodeName(l.text);
            const bool seen = std::any_of(logicSignals_.begin(), logicSignals_.end(), [&](const auto& x) { return x.first == n; });
            if (n != "0" && !seen) logicSignals_.push_back({n, QString::fromStdString(l.text)});
        }
        if (logicSignals_.empty())
            for (const auto& c : built.circuit->components()) {
                if (!c->isDigital()) continue;
                for (int i = 0; i < c->pinCount(); ++i) {
                    if (c->pins()[i].role != PinRole::Output) continue;
                    const std::string n = nets.netOf(c->pin(i));
                    const bool seen = std::any_of(logicSignals_.begin(), logicSignals_.end(), [&](const auto& x) { return x.first == n; });
                    if (!n.empty() && n != "0" && !seen)
                        logicSignals_.push_back({n, QString::fromStdString(c->reference() + "." + c->pins()[i].name)});
                }
            }
    }

    const bool transient = kindOf(*analysis) == AnalysisKind::Tran;
    findLogicPins(built, nets);
    if (transient)
        if (const QString about = clockNotice(*built.circuit, spiceMode() ? std::get<TranAnalysis>(*analysis).stop : 0.0); !about.isEmpty())
            view_->setNotice(about);

    if (hasDigital)
        if (const QString loose = looseInputsNotice(*built.circuit, nets); !loose.isEmpty()) view_->setNotice(loose, true);

    // In the interactive mode a real button or LED has to work.
    bool switched = false;
    if (hasDigital && transient && !spiceMode() && analysisPanel_->digitalMode() == AnalysisPanel::DigitalMode::Fast &&
        needsAccurateMode(s)) {
        analysisPanel_->setDigitalMode(AnalysisPanel::DigitalMode::Accurate);
        switched = true;
    }
    const bool fast = hasDigital && transient &&
                      analysisPanel_->digitalMode() == AnalysisPanel::DigitalMode::Fast;
    if (fast) {
        // Fast mode: event-driven logic, no SPICE.
        const double stop = std::get<TranAnalysis>(*analysis).stop;
        std::shared_ptr<Circuit> circuit(built.circuit.release());
        auto sim = std::make_shared<digital::EventSimulator>();
        eventSim_ = sim;
        lastNetlist_ = Netlist{};
        netlistView_->setPlainText(tr("* Modo digital rápido: a lógica é simulada por eventos, sem SPICE.\n"
                                      "* Para ver a netlist, escolha Digital: Preciso."));
        statusLabel_->setText(tr("Simulando (digital rápido)…"));
        statusLabel_->setToolTip({});
        meterPart_.clear();
        if (spiceMode()) {
            runner_.startJob([sim, circuit, stop] { return sim->run(*circuit, stop); });
            return;
        }
        // Interactive: the circuit runs in real time until Parar.
        liveRun_ = true;
        statusLabel_->setText(tr("Circuito digital rodando em tempo real. Parar encerra."));
        tabs_->setCurrentWidget(logic_);
        digital::EventSimulator::LiveOptions options;
        for (const auto& [net, name] : logicSignals_) options.traceNets.push_back(net);
        QPointer<MainWindow> self(this);
        const std::weak_ptr<digital::EventSimulator> current = sim;
        options.onState = [self, current](const digital::EventSimulator::LiveState& state) {
            QMetaObject::invokeMethod(qApp, [self, current, state] {
                // Not after Parar, nor from the run before this one.
                if (!self || !self->simulating_ || !self->eventSim_ || self->eventSim_ != current.lock()) return;
                self->showLiveDigital(state.time, state.levels);
                if (!state.traces.empty() && self->logic_->isVisible())
                    self->showAnalyzer(state.traces, state.tracesStart, state.time);
            }, Qt::QueuedConnection);
        };
        runner_.startJob([sim, circuit, options] { return sim->runLive(*circuit, options); });
        return;
    }
    eventSim_.reset();

    bool currents = spiceMode(); // SPICE mode: every part current can be plotted
    for (const auto& pr : s.probes()) currents |= pr.kind == ProbeKind::Current;
    currentRef_.clear();
    netName_.clear();
    for (const auto& c : built.circuit->components())
        if (!c->isGround() && !c->isDigital()) currentRef_[c->spiceName()] = QString::fromStdString(c->reference());
    for (const auto& l : s.labels()) netName_[sanitizeNodeName(l.text)] = QString::fromStdString(l.text);
    const QString title = doc_->filePath().isEmpty() ? QStringLiteral("sem_nome") : QFileInfo(doc_->filePath()).baseName();

    // Microcontrollers: co-simulation with our AVR simulator or QEMU (docs/co-simulacao.md).
    std::vector<BoxPart*> mcus;
    for (const auto& c : built.circuit->components())
        if (auto* b = dynamic_cast<BoxPart*>(c.get()); b && b->isMicrocontroller()) mcus.push_back(b);
    Analysis runAnalysis = *analysis;
    std::shared_ptr<McuCoSim> cosim;
    // A digital circuit in the accurate mode, or an LCD worked by hand with
    // buttons, also runs live, with the same engine and no chip. Meters, the ohmmeter and Monte Carlo need whole runs.
    const bool hasMeters = std::any_of(s.parts().begin(), s.parts().end(), [](const Part& p) { return p.component->isInstrument(); });
    const bool hasSmartDisplay = std::any_of(s.parts().begin(), s.parts().end(), [](const Part& p) { return isSmartDisplayKind(p.component->kindId()); });
    const bool hasSensor = std::any_of(s.parts().begin(), s.parts().end(), [](const Part& p) { return isSensorKind(p.component->kindId()) || isBusModuleKind(p.component->kindId()) || isSdCardKind(p.component->kindId()); });
    const bool digitalLive = (hasDigital || hasSmartDisplay || hasSensor) && transient && !spiceMode() && !hasMeters && !ohmTest && mcRuns_ <= 1;
    // Before the free pins: with the internal oscillator, the pins of the
    // crystal are like the others.
    const auto clocks = prepareClocks(*built.circuit, nets, diag, [](const BoxDefinition& d) { return mcu::programLowFuse(d.program); });
    if (!mcus.empty() || digitalLive) {
        // Free pins get no driver (much faster); nets a probe reads count as wired.
        std::set<std::string> keep;
        for (const auto& [id, vec] : probeVector_)
            if (vec.rfind("v:", 0) == 0) keep.insert(vec.substr(2));
        for (const auto& n : dmmNet_) if (!n.empty()) keep.insert(n);
        markOpenPins(*built.circuit, nets, keep);
        // With no chip and nothing that oscillates, a change every 10 ms is
        // enough to follow a finger; ngspice still lands on every clock edge.
        const bool oscillates = std::any_of(s.parts().begin(), s.parts().end(), [](const Part& p) {
            const std::string kind = p.component->kindId();
            return kind == "vac" || kind == "iac" || kind == "vpulse" || kind == "ipulse";
        });
        double step = mcus.empty() && !oscillates ? 10e-3 : 1e-3;
        for (const auto* m : mcus) step = std::min(step, m->definition().syncStep);
        cosim = std::make_shared<McuCoSim>(step);
        liveRun_ = transient && !spiceMode();
        liveInputs_.reset();
        liveParts_.clear();
        nonLiveInputs_ = false;
        if (!spiceMode()) {
            auto live = std::make_shared<LiveInputs>();
            for (const auto& [partId, compId] : built.partToComponent) {
                Component* c = built.circuit->find(compId);
                const Part* part = s.part(partId);
                if (!c || !part || !SchematicView::isInput(*part)) continue;
                if (!c->supportsLiveControl()) {
                    nonLiveInputs_ = true;
                    continue;
                }
                std::string name = "vlive_";
                for (char ch : c->reference())
                    name += std::isalnum(static_cast<unsigned char>(ch)) ? char(std::tolower(static_cast<unsigned char>(ch))) : '_';
                c->setLiveSource(name);
                const auto values = c->liveValues();
                for (std::size_t i = 0; i < values.size(); ++i)
                    live->values[Component::liveSourceName(name, i)] = values[i];
                liveParts_[c->reference()] = name;
            }
            liveInputs_ = live;
            cosim->setExternalValues([live](const std::string& src) -> std::optional<double> {
                std::lock_guard<std::mutex> lock(live->mutex);
                const auto it = live->values.find(src);
                if (it == live->values.end()) return std::nullopt;
                return it->second;
            });
        }
        if (auto* tran = std::get_if<TranAnalysis>(&runAnalysis)) {
            // Interactive: it keeps running until Parar, and keeps for the
            // graphs only what is recent.
            if (!spiceMode()) {
                cosim->setWindow(mcus.empty() ? 3600.0 : 60.0);
                tran->stop = kLiveLimit;
                tran->step = 0.01;
                tran->start = 0.0;
            }
            // ngspice may take larger steps where no pin changes (McuCoSim
            // still lands on every change); the print step stays as chosen.
            tran->maxStep = tran->maxStep > 0 ? std::min(tran->maxStep, 20 * step) : 20 * step;
            // The points are kept for the graphs. With nobody measuring, a
            // finer step would only fill the memory and make the screen fall
            // behind the clock on the wall. With probes, as fine as lets the
            // last 60 s fit, with room for the points at the changes of pins.
            if (!spiceMode()) {
                const double perPoint = 2.0 * double(nets.netNames().size() + built.circuit->components().size());
                const double finest = !probeVector_.empty() || !keep.empty() ? 60.0 * perPoint / (0.8 * NgspiceEngine::kMaxValues) : step;
                tran->maxStep = std::max(tran->maxStep, finest);
            }
        }
    }
    if (cosim)
        for (const auto& c : built.circuit->components()) {
            if (c->kindId() == "resistor") cosim->addResistor(nets.netOf(c->pin(0)), nets.netOf(c->pin(1)), c->parameter("value").value_or(0.0));
            if (!isSensorKind(c->kindId()) && !isKeypadKind(c->kindId()) && !isBusModuleKind(c->kindId()) && !isSdCardKind(c->kindId())) continue;
            // In the SPICE mode a sensor keeps its values, but still answers.
            if (c->liveSource().empty() && isSensorKind(c->kindId())) {
                std::string name = "vmod_";
                for (char ch : c->reference()) name += std::isalnum(static_cast<unsigned char>(ch)) ? char(std::tolower(static_cast<unsigned char>(ch))) : '_';
                c->setLiveSource(name);
            }
            std::vector<std::string> nodes;
            for (int i = 0; i < c->pinCount(); ++i) nodes.push_back(nets.netOf(c->pin(i)));
            if (isSensorKind(c->kindId())) cosim->addSensor(*c, nodes);
            else if (isKeypadKind(c->kindId())) cosim->addKeypad(*c, nodes);
            else for (const auto& [partId, compId] : built.partToComponent)
                if (compId != c->id()) continue;
                else if (isSdCardKind(c->kindId())) cosim->addSdCard(*c, nodes, doc_->memory(partId));
                else cosim->addBusModule(*c, nodes, doc_->memory(partId));
        }
    // After the free pins are known: they change the names of the nets.
    boardLeds_.clear();
    for (const auto& [partId, compId] : built.partToComponent) {
        const auto* box = dynamic_cast<const BoxPart*>(built.circuit->find(compId));
        if (!box || !box->isMicrocontroller() || box->definition().boardLed.empty()) continue;
        std::vector<std::string> nodes;
        for (int i = 0; i < box->pinCount(); ++i) nodes.push_back(nets.netOf(box->pin(i)));
        const auto chip = box->chipNets(nodes);
        boardLeds_.push_back({partId, chip.at(box->definition().boardLed), chip.at("GND"), chip.at("VCC"),
                              box->definition().boardLedKind, McuCoSim::colourName(box->reference())});
    }
    displayParts_.clear();
    displayNotice_.clear();
    powerNotice_.clear();
    for (const auto& [partId, compId] : built.partToComponent) {
        const Component* c = built.circuit->find(compId);
        if (!c || !isDisplayKind(c->kindId())) continue;
        std::vector<std::string> nodes;
        for (int i = 0; i < c->pinCount(); ++i) nodes.push_back(nets.netOf(c->pin(i)));
        // An LCD whose RW is not on ground can be read: it drives its data pins.
        if (cosim && lcdSize(c->kindId()).first > 0 && displayAddress(*c) < 0 && nodes[4] != "0") {
            std::string name = "vlcd";
            for (char ch : c->reference()) name += std::isalnum(static_cast<unsigned char>(ch)) ? char(std::tolower(static_cast<unsigned char>(ch))) : 'x';
            built.circuit->find(compId)->setLiveSource(name);
        }
        if (cosim) cosim->addDisplay(*c, nodes);
        displayParts_.push_back({partId, std::move(nodes), std::shared_ptr<Component>(c->clone()), bool(cosim)});
    }
    Netlist nl = NetlistGenerator::generate(*built.circuit, runAnalysis, diag, title.toStdString(), currents, liveRun_);
    programs_->clear();
    if (cosim) {
        memoryRun_ = {cosim, doc_, doc_->generation(), {}};
        for (const auto& [partId, compId] : built.partToComponent)
            if (const Component* c = built.circuit->find(compId)) memoryRun_.parts[c->reference()] = partId;
        for (auto* m : mcus) {
            std::vector<std::string> nodes;
            for (int i = 0; i < m->pinCount(); ++i) nodes.push_back(nl.nets.netOf(m->pin(i)));
            std::unique_ptr<mcu::McuBackend> backend;
            const BoxDefinition& d = m->definition();
            if (d.program.empty()) {
                diag.warn(DiagCode::NoProgram, m->reference());
            } else if (const ChipClock& clock = clocks.at(m->reference()); !clock.runs) {
                // The warning says what its clock is missing.
                if (!spiceMode()) programs_->add(QString::fromStdString(d.program), QString::fromStdString(m->reference()));
            } else {
                std::string error;
                if (!spiceMode()) {
                    const QString file = QString::fromStdString(d.program), reference = QString::fromStdString(m->reference());
                    // For the ESP32, what runs is the .bin next to the .elf.
                    const QFileInfo info(file);
                    const bool elf = mcu::espChip(d.chip) && info.suffix().compare(QLatin1String("elf"), Qt::CaseInsensitive) == 0;
                    programs_->add(elf ? info.path() + '/' + info.completeBaseName() + QStringLiteral(".bin") : file, reference);
                }
                backend = mcu::createBackend(d.chip, clock.oscillator, d.program, error, doc_->memory(memoryRun_.parts[m->reference()]), clock.divideBy8);
                if (!backend) diag.warn(DiagCode::ProgramError, m->reference(), error);
            }
            cosim->addChip(*m, nodes, std::move(backend));
        }
        QStringList chips;
        for (const auto* m : mcus) chips << QString::fromStdString(m->reference());
        chips.sort();
        serial_->begin(chips, !spiceMode());
        if (!spiceMode()) talking_ = cosim;
        cosim->setSerialCallback([self = QPointer<MainWindow>(this), run = ++serialRun_](const std::vector<McuCoSim::SerialPiece>& pieces) {
            QMetaObject::invokeMethod(qApp, [self, run, pieces] {
                if (!self || self->serialRun_ != run) return;
                const bool first = !self->serial_->hasText();
                for (const auto& p : pieces) self->serial_->receive(QString::fromStdString(p.reference), p.time, p.text);
                // It does not open by itself, to leave the drawing its room.
                if (first && self->serial_->hasText() && !self->serialAction_->isChecked() && self->simulating_ && self->reloaded_.isEmpty())
                    self->statusLabel_->setText(tr("O programa de %1 está escrevendo na serial. Ctrl+6 abre o Monitor serial.")
                                                    .arg(QString::fromStdString(pieces.front().reference)));
            }, Qt::QueuedConnection);
        });
        if (!spiceMode()) {
            cosim->setRealTime(true);
            QPointer<MainWindow> self(this);
            cosim->setFramesCallback([self](const std::map<std::string, DisplayFrame>& frames) {
                QMetaObject::invokeMethod(qApp, [self, frames] {
                    if (self && self->simulating_) self->showDisplays(frames);
                }, Qt::QueuedConnection);
            });
            cosim->setLiveCallback([self](double t, const std::map<std::string, double>& volts) {
                QMetaObject::invokeMethod(qApp, [self, t, volts] {
                    if (!self) return;
                    self->showLive(t, volts);
                    if (self->simulating_ && NgspiceEngine::instance().full()) self->runner_.stop(); // the notice says that it ended
                }, Qt::QueuedConnection);
            });
        }
    }

    limitedParts_ = instruments::limitedParts(*built.circuit, nl.nets);
    view_->setBurntParts({});
    lastNetlist_ = nl;
    netlistView_->setPlainText(QString::fromStdString(nl.text()));
    statusLabel_->setText(tr("Simulando…"));
    statusLabel_->setToolTip({});
    showDiagnostics(diag); // warnings never block

    meterPart_.clear();
    if (cosim) {
        // A chip that will not run must be impossible to miss: say it on the
        // drawing, and do not cover it with "rodando".
        QStringList notRunning;
        for (const auto& item : diag.items())
            if (item.code == DiagCode::NoProgram || item.code == DiagCode::ProgramError || item.code == DiagCode::McuCrystalWiring ||
                item.code == DiagCode::McuWrongCrystal || item.code == DiagCode::McuBadFuse)
                notRunning << DiagnosticText::describe(item);
        if (!notRunning.isEmpty()) {
            view_->setNotice(notRunning.join('\n'), true);
            statusLabel_->setText(notRunning.first());
            warningLabel_->setText(tr("%n aviso(s)", "", int(notRunning.size())));
        } else statusLabel_->setText(spiceMode() ? tr("Simulando com o microcontrolador…")
                                          : switched ? tr("Passei para o modo Preciso: o Rápido não simula botão, resistor nem LED de verdade. Parar encerra.")
                                          : mcus.empty() ? tr("Circuito digital rodando em tempo real. Parar encerra.")
                                          : !reloaded_.isEmpty() ? tr("O programa de %1 foi compilado de novo: recomecei com a versão nova.").arg(reloaded_)
                                          : tr("Microcontrolador rodando em tempo real. Parar encerra."));
        runner_.startJob([nl, cosim] { return NgspiceEngine::instance().run(nl, {}, cosim.get()); });
        return;
    }
    for (const auto& p : s.parts())
        if (p.component->isInstrument()) meterPart_[p.component->reference()] = p.id;
    if (!meterPart_.empty()) {
        // Meters in the circuit: the instruments engine runs the analysis and
        // checks how each meter is wired (it may simulate more than once).
        auto copy = std::make_shared<Schematic>(s);
        instruments::CircuitBuilder build = [copy] { return copy->buildCircuit().circuit; };
        const Analysis a = *analysis;
        const std::string t = title.toStdString();
        runner_.startJob([build, a, t, currents, ohmTest] {
            auto r = instruments::InstrumentEngine::run(build, a, t, currents);
            if (ohmTest) r.ohmmeterVolts = ohmTest();
            return r;
        });
        return;
    }
    if (ohmTest) {
        runner_.startJob([nl, ohmTest] {
            auto r = NgspiceEngine::instance().run(nl);
            r.ohmmeterVolts = ohmTest();
            return r;
        });
        return;
    }
    if (mcRuns_ > 1 && kindOf(*analysis) != AnalysisKind::Op) {
        // Monte Carlo: the nominal run plus N−1 draws, all on the worker thread.
        if (monteCarloRanges(*built.circuit).empty()) {
            statusBar()->showMessage(tr("Monte Carlo: nenhum componente no nível Avançado com tolerância ou faixa mín./máx. "
                                        "Rodando só uma vez."), 8000);
        } else {
            std::vector<Netlist> runs{nl};
            std::mt19937 rng(std::random_device{}());
            for (int k = 1; k < mcRuns_; ++k) {
                auto b = s.buildCircuit();
                applyMonteCarlo(*b.circuit, rng);
                Diagnostics ignored;
                runs.push_back(NetlistGenerator::generate(*b.circuit, *analysis, ignored, title.toStdString(), currents));
            }
            statusLabel_->setText(tr("Simulando Monte Carlo (%1 rodadas)…").arg(mcRuns_));
            runner_.startJob([runs] { return runMonteCarlo(runs); });
            return;
        }
    }
    runner_.start(std::move(nl));
}

void MainWindow::stopSimulation() {
    if (eventSim_) eventSim_->requestStop();
    runner_.stop();
    setSimulating(false);
}

void MainWindow::keepMemories() {
    const MemoryRun run = std::exchange(memoryRun_, {});
    // The tab may be closed by now, or have another circuit in it.
    if (!run.sim || !run.doc || run.doc->generation() != run.generation) return;
    for (auto& [reference, memory] : run.sim->memories())
        if (const auto it = run.parts.find(reference); it != run.parts.end()) run.doc->setMemory(it->second, std::move(memory));
}

void MainWindow::restartRun() {
    if (runner_.isRunning()) {
        rerunPending_ = true;
        runner_.stop();
    } else {
        startRun();
    }
}

void MainWindow::finishRun() {
    if (!memoryRun_.sim || !runner_.isRunning()) return;
    stopSimulation();
    QElapsedTimer waiting;
    waiting.start();
    while (runner_.isRunning() && waiting.elapsed() < 3000) QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 20);
}

void MainWindow::onProgramsChanged(const QStringList& references) {
    if (!simulating_ || spiceMode()) return;
    reloaded_ = references.join(QStringLiteral(", "));
    restartRun();
}

void MainWindow::onStarted() {
    awaitingResult_ = true;
    progress_->setValue(0);
    progress_->setVisible(!liveRun_); // it has no end to reach
    timeLabel_->setText(tr("simulando…"));
}

void MainWindow::onProgress(double percent) { progress_->setValue(static_cast<int>(percent)); }

void MainWindow::onFinished(ResultPtr r) {
    progress_->hide();
    if (!simulating_) stopAction_->setEnabled(false);
    if (simulating_ && rerunPending_) {
        // An input changed during this run: show the new state instead.
        rerunPending_ = false;
        QTimer::singleShot(0, this, &MainWindow::startRun);
    }
    awaitingResult_ = false;
    keepMemories();
    talking_.reset();
    serial_->end();
    if (std::exchange(dropResult_, false)) {
        eventSim_.reset();
        timeLabel_->setText(tr("editando · simulação parada"));
        return;
    }
    logView_->setPlainText(QString::fromStdString(r->log));
    plotted_.clear();
    lastResult_ = r;
    updateMultimeter();

    eventSim_.reset();
    if (!r->ok()) {
        if (simulating_) setSimulating(false); // nothing to interact with
        timeLabel_->setText(tr("erro"));
        showDiagnostics(r->diagnostics);
        wave_->clear();
        logic_->clear();
        view_->setLitLeds({});
        view_->setDisplays({});
        view_->setMeterReadings({});
        view_->setPartReadouts({}, {});
        wave_->setPlaceholder(tr("A simulação falhou. Veja a barra de status e o log."));
        return;
    }
    if (r->diagnostics.items().empty()) statusLabel_->setText(tr("Simulação concluída."));
    else showDiagnostics(r->diagnostics);

    showDigitalResults(*r);
    showAnalogLights(*r);
    if (r->displays.empty()) showStaticDisplays(*r);
    else showDisplays(r->displays);
    showMotors(*r);
    showMeterResults(*r);
    showLimits(*r);
    fillSignalChooser(*r);
    showWaveforms(*r, true);
    // SPICE mode: clicks on the drawing now plot (until the next edit).
    const bool pick = spiceMode() && r->kind != AnalysisKind::Op;
    plotPage_ = pick ? runPage_ : -1;
    view_->setPlotPicking(pick && doc_->schematic().linked(runPage_, doc_->page()));
    // A program is over: say that the drawing stands still, and why.
    if (r->kind == AnalysisKind::Tran && (!r->serial.empty() || (liveRun_ && !eventSim_)) && !view_->noticeIsProblem()) {
        const auto* t = r->find("time");
        const QString end = UiText::format(t && !t->real.empty() ? t->real.back() : 0.0, "s", 3);
        if (spiceMode())
            view_->setNotice(tr("Terminou em %1: o desenho mostra o último instante · Para ver ao vivo, use Modo interativo").arg(end));
        else if (simulating_ && !rerunPending_)
            view_->setNotice(tr("Terminou em %1, o limite do modo interativo · Aperte Parar e Rodar para recomeçar").arg(UiText::duration(t && !t->real.empty() ? t->real.back() : 0.0)), true);
    }
}

void MainWindow::showWaveforms(const SimulationResult& result, bool fresh) {
    const SimulationResult* r = &result;
    plotted_.clear();
    // Resolve the vectors to show: the probes, or else the named nets.
    struct Signal { QString name; QString unit; const SimVector* v; int probeId; bool ground; };
    std::vector<Signal> signalList;
    int channel = 1;
    for (const auto& pr : doc_->circuit().probes()) {
        if (!isScopeChannel(pr.kind)) continue;
        const auto it = probeVector_.find(pr.id);
        const int ch = channel++;
        if (it == probeVector_.end()) continue;
        const std::string key = it->second.substr(2);
        if (it->second[0] == 'v') {
            const bool gnd = key == "0";
            signalList.push_back({tr("CH%1 V(%2)").arg(ch).arg(gnd ? QStringLiteral("GND") : QString::fromStdString(key)),
                                  QStringLiteral("V"), gnd ? nullptr : r->voltage(key), pr.id, gnd});
        } else {
            signalList.push_back({tr("CH%1 I(%2)").arg(ch).arg(QString::fromStdString(pr.partReference)),
                                  QStringLiteral("A"), r->deviceCurrent(key), pr.id, false});
        }
    }
    if (spiceMode()) {
        // The signals chosen in the list or by clicking on the drawing.
        for (const auto& key : chosen_) {
            const std::string k = key.substr(2);
            const SimVector* v = key[0] == 'v' ? r->voltage(k) : r->deviceCurrent(k);
            if (!v) continue;
            const bool dup = std::any_of(signalList.begin(), signalList.end(), [&](const Signal& x) { return x.v == v; });
            if (!dup)
                signalList.push_back({signalName(key), key[0] == 'v' ? QStringLiteral("V") : QStringLiteral("A"), v, 0, false});
        }
    }
    if (signalList.empty() && !spiceMode()) {
        std::vector<std::string> nets;
        for (const auto& l : doc_->circuit().labels()) {
            const std::string n = sanitizeNodeName(l.text);
            if (n != "0" && std::find(nets.begin(), nets.end(), n) == nets.end()) nets.push_back(n);
        }
        if (nets.empty())
            for (const auto& n : r->nets.netNames())
                if (n != "0" && nets.size() < 4) nets.push_back(n);
        for (const auto& n : nets)
            if (const SimVector* v = r->voltage(n))
                signalList.push_back({QStringLiteral("V(%1)").arg(QString::fromStdString(n)), QStringLiteral("V"), v, 0, false});
    }

    // The results panel opens by itself only when the user asked for a
    // graph or table: an oscilloscope probe (P/I) in the circuit, or an
    // analysis whose answer is a table or curve (OP, AC, DC sweep). Meters,
    // LEDs and probe readings already show on the drawing; Ctrl+3 opens the
    // panel at any time.
    bool scopeProbes = false;
    for (const auto& pr : doc_->circuit().probes()) scopeProbes |= isScopeChannel(pr.kind);
    const bool wantsResults = scopeProbes || r->kind != AnalysisKind::Tran;
    if (fresh && (wantsResults || spiceMode()) && !resultsAction_->isChecked()) resultsAction_->setChecked(true);

    // Readings next to the probes.
    QMap<int, QString> readings;
    for (const auto& sig : signalList) {
        if (!sig.probeId) continue;
        if (sig.ground) readings[sig.probeId] = UiText::format(0, sig.unit.toStdString());
        else if (sig.v && !sig.v->real.empty())
            readings[sig.probeId] = UiText::format(sig.v->real.back(), sig.unit.toStdString(), 3);
    }
    // Probes on purely digital nets read the logic level.
    for (const auto& [probeId, vec] : probeVector_) {
        if (readings.contains(probeId) || vec[0] != 'v') continue;
        const auto it = r->digital.find(vec.substr(2));
        if (it != r->digital.end() && !it->second.empty())
            readings[probeId] = tr("nível %1").arg(QChar(toChar(it->second.back().value)));
    }
    view_->setProbeReadings(readings);

    if (r->kind == AnalysisKind::Op) {
        opTable_->setRowCount(0);
        for (const auto& v : r->vectors) {
            if (v.real.empty()) continue;
            const bool isCurrent = v.name.find("#branch") != std::string::npos || v.name[0] == '@';
            const int row = opTable_->rowCount();
            opTable_->insertRow(row);
            QString name = QString::fromStdString(v.name);
            if (name.endsWith(QLatin1String("#branch"))) name = QStringLiteral("I(%1)").arg(name.section('#', 0, 0).toUpper());
            else if (name.startsWith('@')) name = QStringLiteral("I(%1)").arg(name.mid(1).section('[', 0, 0).toUpper());
            else if (!name.startsWith(QLatin1String("v("))) name = QStringLiteral("V(%1)").arg(name);
            opTable_->setItem(row, 0, new QTableWidgetItem(name));
            opTable_->setItem(row, 1, new QTableWidgetItem(UiText::format(v.real.front(), isCurrent ? "A" : "V")));
        }
        tabs_->setCurrentWidget(opTable_);
        timeLabel_->setText(tr("ponto de operação calculado"));
        return;
    }

    const SimVector* scale = r->scale();
    if (!scale) {
        if (!r->digital.empty()) {
            wave_->clear();
            wave_->setPlaceholder(tr("No modo digital rápido não há tensões analógicas. Veja o Analisador lógico."));
            tabs_->setCurrentWidget(logic_);
            timeLabel_->setText(tr("t = %1 · digital rápido").arg(UiText::format(r->stopTime, "s")));
        }
        return;
    }
    QVector<WaveformView::Trace> traces;
    int colorIndex = 0;
    const bool ac = r->kind == AnalysisKind::Ac;
    for (const auto& sig : signalList) {
        const QColor color = SchematicView::channelColor(colorIndex++);
        QVector<double> y;
        if (sig.ground) y = QVector<double>(int(scale->real.size()), 0.0);
        else if (!sig.v) continue;
        else if (ac) {
            for (const auto& c : sig.v->complex) y << 20.0 * std::log10(std::max(std::abs(c), 1e-300));
        } else y = toQVector(sig.v->real);
        traces.push_back({sig.name, ac ? QStringLiteral("dB") : sig.unit, color, y});
        plotted_.push_back({sig.name, sig.probeId, sig.v ? sig.v->name : std::string()});
    }
    if (traces.isEmpty()) {
        wave_->clear();
        wave_->setPlaceholder(tr("Nada para mostrar. Coloque uma ponta de tensão (P) num fio ou dê nome a um nó (L)."));
        measureTable_->setRowCount(0);
        measureTable_->setColumnCount(0);
        if (!logic_->rows().isEmpty()) tabs_->setCurrentWidget(logic_);
        return;
    }
    QString xUnit = QStringLiteral("s");
    if (ac) xUnit = QStringLiteral("Hz");
    else if (r->kind == AnalysisKind::DcSweep) xUnit = r->scaleName == "i-sweep" ? QStringLiteral("A") : QStringLiteral("V");
    wave_->setData(toQVector(scale->real), xUnit, traces, ac);
    {
        // Monte Carlo runs of each plotted signal, faded behind it (plot and oscilloscope).
        QVector<WaveformView::ExtraTrace> extras;
        for (int t = 0; t < int(plotted_.size()); ++t) {
            const std::string& name = plotted_[std::size_t(t)].vector;
            if (name.empty()) continue;
            for (int k = 1;; ++k) {
                const SimVector* v = r->find(name + "#mc" + std::to_string(k));
                if (!v) {
                    if (k > mcRuns_) break;
                    continue;
                }
                QVector<double> y;
                if (ac)
                    for (const auto& c : v->complex) y << 20.0 * std::log10(std::max(std::abs(c), 1e-300));
                else y = toQVector(v->real);
                extras.push_back({t, y});
            }
        }
        if (!extras.isEmpty()) wave_->setExtraTraces(extras);
    }
    if (r->kind == AnalysisKind::Tran && !spiceMode()) {
        // Oscilloscope mode (interactive). SPICE mode keeps the plain plot
        // with LTspice-style cursors. The scales stay as the user left them unless the
        // channels or the run length changed.
        QStringList names, units;
        QVector<QColor> colors;
        for (const auto& t : traces) {
            names << t.name;
            units << t.unit;
            colors << t.color;
        }
        const bool changed = names != scopePanel_->channelNames() || r->stopTime != scopeStopTime_;
        if (names != scopePanel_->channelNames()) scopePanel_->setChannels(names, units, colors);
        scopePanel_->show();
        if (changed) {
            scopeStopTime_ = r->stopTime;
            autosetScope();
        } else {
            wave_->setScope(scopePanel_->settings());
        }
    } else {
        scopePanel_->hide();
        wave_->setScope({});
    }
    {
        QStringList names, units;
        QVector<QVector<double>> ys;
        for (const auto& tr : traces) {
            names << tr.name;
            units << tr.unit;
            ys << tr.y;
        }
        if (r->kind == AnalysisKind::Tran) updateMeasurements(toQVector(scale->real), names, units, ys);
        else measureTable_->setRowCount(0), measureTable_->setColumnCount(0);
    }
    // Digital circuit without probes: the logic analyzer says more.
    const bool showLogic = !r->digital.empty() && !logic_->rows().isEmpty() && !scopeProbes;
    tabs_->setCurrentWidget(showLogic ? static_cast<QWidget*>(logic_) : wave_->parentWidget());
    if (r->kind == AnalysisKind::Tran) {
        const double first = scale->real.front(), last = scale->real.back();
        if (liveRun_ && first > 0.0) // a long run kept only its end
            timeLabel_->setText(tr("t = %1 · gráfico: últimos %2").arg(UiText::duration(last), UiText::duration(std::round(last - first))));
        else timeLabel_->setText(tr("t = %1 · %2 amostras").arg(UiText::format(last, "s")).arg(scale->real.size()));
    } else {
        timeLabel_->setText(ac ? tr("resposta em frequência calculada") : tr("varredura DC calculada"));
    }
}

void MainWindow::showMotors(const SimulationResult& r) {
    updateMotors([&](const std::string& node) -> std::optional<double> {
        const SimVector* v = r.voltage(node);
        if (!v || v->real.empty()) return std::nullopt;
        return v->real.back();
    });
}

void MainWindow::updateMotors(const std::function<std::optional<double>(const std::string&)>& volts) {
    std::map<int, QString> texts;
    std::map<int, double> angles;
    for (const auto& m : motors_) {
        auto last = [&](const std::string& node) { return volts(m.spiceName + "." + node); };
        if (m.kind == "servo") {
            if (const auto a = last("ang")) {
                texts[m.partId] = QStringLiteral("%1°").arg(QString::number(*a, 'f', 0));
                angles[m.partId] = *a;
            }
        } else if (m.kind == "stepper" || m.kind == "stepper-uni") {
            if (const auto th = last("th")) {
                const double deg = *th * 180.0 / M_PI;
                texts[m.partId] = QStringLiteral("%1°").arg(QString::number(deg, 'f', 1).replace(QLatin1Char('.'), Language::decimalPoint()));
                angles[m.partId] = deg;
            }
        } else if (const auto w = last("w")) {
            texts[m.partId] = tr("%1 rpm").arg(QString::number(*w * 60.0 / (2.0 * M_PI), 'f', 0));
        }
    }
    view_->setPartReadouts(texts, angles);
}

void MainWindow::showLimits(const SimulationResult& r) {
    std::map<int, QString> burnt;
    QStringList messages;
    for (const auto& v : instruments::checkLimits(limitedParts_, r)) {
        Diagnostic d{Severity::Warning, DiagCode::LimitExceeded, v.reference,
                     v.key + "|" + toSpiceNumber(v.value) + "|" + toSpiceNumber(v.limit)};
        const QString text = DiagnosticText::describe(d);
        messages << text;
        if (const Part* p = doc_->schematic().partByReference(v.reference)) {
            QString& m = burnt[p->id];
            m += (m.isEmpty() ? QString() : QStringLiteral("\n")) + text;
        }
    }
    view_->setBurntParts(burnt);
    if (!messages.isEmpty()) {
        statusLabel_->setText(messages.first() + (messages.size() > 1 ? tr("  (+%1)").arg(messages.size() - 1) : QString()));
        statusLabel_->setToolTip(messages.join(QLatin1Char('\n')));
        // The warnings corner counts them too (it said "sem avisos" before).
        warningLabel_->setText(tr("%n peça(s) passou(aram) do limite", nullptr, int(burnt.size())));
        warningLabel_->setToolTip(messages.join(QLatin1Char('\n')));
    }
}

void MainWindow::showAnalogLights(const SimulationResult& r) {
    // Voltage of a net at the end of the run (or at the operating point).
    updateLights([&](const std::string& net) -> std::optional<double> {
        if (net == "0") return 0.0;
        if (const auto x = r.extras.find(net); x != r.extras.end()) return x->second;
        const SimVector* v = r.voltage(net);
        if (!v || v->real.empty()) return std::nullopt;
        return v->real.back();
    });
}

void MainWindow::showDisplays(const std::map<std::string, DisplayFrame>& frames) {
    std::map<int, DisplayFrame> byPart = hexFrames_;
    for (const auto& d : displayParts_)
        if (const auto it = frames.find(d.component->reference()); it != frames.end()) byPart[d.partId] = it->second;
    view_->setDisplays(std::move(byPart));
}

void MainWindow::showStaticDisplays(const SimulationResult& r) {
    std::map<int, DisplayFrame> byPart = hexFrames_;
    for (const auto& d : displayParts_) {
        const auto display = displays::Display::create(*d.component);
        if (!display) continue;
        std::vector<double> volts;
        for (const auto& net : d.nets) {
            const SimVector* v = net == "0" ? nullptr : r.voltage(net);
            volts.push_back(v && !v->real.empty() ? v->real.back() : 0.0);
        }
        display->circuit(0.0, volts, std::vector<bool>(volts.size(), false));
        byPart[d.partId] = display->frame(0.0);
    }
    view_->setDisplays(std::move(byPart));
}

void MainWindow::showLive(double time, const std::map<std::string, double>& volts) {
    if (!simulating_) return;
    const auto now = [&](const std::string& net) -> std::optional<double> {
        if (net == "0") return 0.0;
        const auto it = volts.find(net);
        if (it == volts.end()) return std::nullopt;
        return it->second;
    };
    showLevels([&](const std::string& net) -> std::optional<Logic> {
        // A net with only logic parts has a level and no voltage.
        if (const auto l = now(Netlist::levelNode(net))) return *l < 0.25 ? Logic::Low : *l > 0.75 ? Logic::High : Logic::HighZ;
        return levelOf(net, now);
    });
    // Real displays come with their own frames, and bring these along.
    if (!hexFrames_.empty() && displayParts_.empty()) view_->setDisplays(hexFrames_);
    updateLights(now);
    if (!probeVector_.empty()) {
        QMap<int, QString> readings;
        for (const auto& [probe, vector] : probeVector_)
            if (const auto v = vector[0] == 'v' ? now(vector.substr(2)) : std::nullopt) readings[probe] = UiText::format(*v, "V", 3);
        view_->setProbeReadings(readings);
    }
    // A chip without supply never starts: say which pin is missing it...
    for (auto it = volts.lower_bound("#power "); it != volts.end() && it->first.rfind("#power ", 0) == 0; ++it) {
        if (view_->noticeIsProblem()) break;
        const std::string reference = it->first.substr(7);
        for (const auto& p : doc_->schematic().parts())
            if (const auto* box = dynamic_cast<const BoxPart*>(p.component.get()); box && box->reference() == reference)
                view_->setNotice(DiagnosticText::describe({Severity::Warning, DiagCode::McuUnpowered, reference, box->supplyNeeded()}), true);
        powerNotice_ = reference;
    }
    // ...until it arrives (a switch was closed, for example).
    if (!powerNotice_.empty() && !volts.count(McuCoSim::powerName(powerNotice_))) {
        powerNotice_.clear();
        view_->setNotice({});
    }
    // The program is stuck waiting for a radio: say so at once.
    for (auto it = volts.lower_bound("#radio "); it != volts.end() && it->first.rfind("#radio ", 0) == 0; ++it) {
        if (view_->noticeIsProblem()) break;
        const std::string reference = it->first.substr(7);
        std::string chip;
        for (const auto& p : doc_->schematic().parts())
            if (const auto* d = p.component->boxDefinition(); d && p.component->reference() == reference)
                if (const ChipInfo* i = chipInfo(d->chip)) chip = i->label;
        view_->setNotice(DiagnosticText::describe({Severity::Warning, DiagCode::McuNoRadio, reference, chip}), true);
    }
    // The same for a display that stays empty.
    for (auto it = volts.lower_bound("#display "); it != volts.end() && it->first.rfind("#display ", 0) == 0; ++it) {
        if (view_->noticeIsProblem()) break;
        const Diagnostic d = McuCoSim::describe(it->first.substr(9), it->second);
        view_->setNotice(DiagnosticText::describe(d), true);
        displayNotice_ = d.subject;
    }
    // ...until it works (the contrast was turned, for example).
    if (!displayNotice_.empty() && !volts.count(McuCoSim::displayName(displayNotice_))) {
        displayNotice_.clear();
        view_->setNotice({});
    }
    if (!motors_.empty()) updateMotors(now);
    timeLabel_->setText(tr("t = %1").arg(UiText::duration(time)));
}

void MainWindow::updateLights(const std::function<std::optional<double>(const std::string&)>& volts) {
    if (lights_.empty() && boardLeds_.empty()) return;
    std::set<int> lit = view_->litLeds();
    for (const auto& l : lights_) {
        lit.erase(l.partId);
        const auto a = volts(l.netA), b = volts(l.netB);
        if (!a || !b) continue;
        const double v = *a - *b;
        bool on = false;
        if (const auto* d = dynamic_cast<const Diode*>(l.component.get())) {
            on = d->currentAt(v) > 1e-3; // an LED is visible from about 1 mA
        } else {
            const double vn = l.component->parameter("vnom").value_or(12.0);
            on = std::abs(v) > 0.3 * vn; // a lamp glows from about a third of its voltage
        }
        if (on) lit.insert(l.partId);
    }
    std::map<int, QColor> colours;
    for (const auto& b : boardLeds_) {
        lit.erase(b.partId);
        if (b.kind == BoxDefinition::LedKind::Rgb) {
            const int rgb = int(volts(b.colour).value_or(0.0));
            if (!rgb) continue;
            lit.insert(b.partId);
            colours[b.partId] = QColor::fromRgb(QRgb(rgb));
            continue;
        }
        const auto v = volts(b.net), g = volts(b.gnd);
        // LED L lights when its pin is high (an LED + 1 kΩ needs about 2 V).
        // Wired to the supply it is the other way round.
        const bool toVcc = b.kind == BoxDefinition::LedKind::ToVcc;
        const auto top = toVcc ? volts(b.vcc) : v;
        const auto bottom = toVcc ? v : g;
        if (top && *top - bottom.value_or(toVcc ? *top : 0.0) > 2.5) lit.insert(b.partId);
    }
    view_->setLitLeds(lit, std::move(colours));
}

void MainWindow::showDigitalResults(const SimulationResult& r) {
    showLevels([&](const std::string& net) -> std::optional<Logic> {
        if (const auto it = r.digital.find(net); it != r.digital.end() && !it->second.empty()) return it->second.back().value;
        return levelOf(net, [&](const std::string& n) -> std::optional<double> {
            if (n == "0") return 0.0;
            const SimVector* v = r.voltage(n);
            if (!v || v->real.empty()) return std::nullopt;
            return v->real.back();
        });
    });

    if (r.digital.empty()) {
        logic_->clear();
        return;
    }
    double stop = r.stopTime;
    if (const SimVector* sc = r.scale(); sc && !sc->real.empty()) stop = sc->real.back();
    showAnalyzer(r.digital, r.digitalStart, stop);
}

void MainWindow::showLiveDigital(double time, const std::map<std::string, Logic>& levels) {
    const auto level = [&](const std::string& net) -> std::optional<Logic> {
        const auto it = levels.find(net);
        if (it == levels.end()) return std::nullopt;
        return it->second;
    };
    showLevels(level);
    view_->setDisplays(hexFrames_);
    if (!probeVector_.empty()) {
        QMap<int, QString> readings;
        for (const auto& [probe, vector] : probeVector_)
            if (const auto l = vector[0] == 'v' ? level(vector.substr(2)) : std::nullopt)
                readings[probe] = tr("nível %1").arg(QChar(toChar(*l)));
        view_->setProbeReadings(readings);
    }
    timeLabel_->setText(tr("t = %1").arg(UiText::duration(time)));
}

void MainWindow::showAnalyzer(const std::map<std::string, LogicTrace>& traces, double start, double stop) {
    QVector<LogicAnalyzerView::Signal> list;
    for (const auto& [net, name] : logicSignals_)
        if (const auto it = traces.find(net); it != traces.end()) list.push_back({name, it->second});
    logic_->setData(list, stop, start);
}

void MainWindow::findLogicPins(const Schematic::Built& built, const NetMap& nets) {
    logicPins_.clear();
    logicSupply_.clear();
    std::set<std::string> logic;
    for (const auto& c : built.circuit->components()) {
        const auto* box = dynamic_cast<const BoxPart*>(c.get());
        const bool chip = box && box->isMicrocontroller();
        if (!c->isDigital() && !chip) continue;
        std::vector<std::string> nodes;
        for (int i = 0; i < c->pinCount(); ++i) nodes.push_back(nets.netOf(c->pin(i)));
        logic.insert(nodes.begin(), nodes.end());
        if (chip)
            for (const auto& n : nodes) logicSupply_[n] = box->chipNets(nodes).at("VCC");
    }
    for (const auto& [partId, compId] : built.partToComponent) {
        const Component* c = built.circuit->find(compId);
        if (!c || c->isGround()) continue;
        for (int i = 0; i < c->pinCount(); ++i)
            if (const std::string n = nets.netOf(c->pin(i)); logic.count(n)) logicPins_.push_back({partId, i, n});
    }
}

std::optional<Logic> MainWindow::levelOf(const std::string& net,
                                         const std::function<std::optional<double>(const std::string&)>& volts) const {
    const auto v = volts(net);
    if (!v) return std::nullopt;
    // Logic parts work with 5 V; a microcontroller, with its own supply.
    double supply = 5.0;
    if (const auto it = logicSupply_.find(net); it != logicSupply_.end()) supply = std::max(volts(it->second).value_or(5.0), 1.0);
    return *v <= 0.3 * supply ? Logic::Low : *v >= 0.6 * supply ? Logic::High : Logic::HighZ;
}

void MainWindow::showLevels(const LevelFn& level) {
    // LEDs: lit while their input is at 1.
    std::set<int> lit;
    for (const auto& [partId, net] : ledNet_)
        if (level(net) == Logic::High) lit.insert(partId);
    view_->setLitLeds(lit);
    hexFrames_.clear();
    for (const auto& [partId, nets] : hexNets_) {
        int digit = 0;
        bool known = true;
        for (size_t i = 0; i < nets.size(); ++i) {
            const Logic v = level(nets[i]).value_or(Logic::Low);
            known &= v == Logic::Low || v == Logic::High;
            if (v == Logic::High) digit |= 1 << i;
        }
        // A dash when a bit is neither 0 nor 1.
        const unsigned on = known ? sevenSegmentPattern(digit) : 0x40u;
        DisplayFrame f;
        f.on = true;
        for (int s = 0; s < 8; ++s) f.segments.push_back((on >> s) & 1 ? 1.0 : 0.0);
        hexFrames_[partId] = f;
    }
    // The dots belong to the interactive mode; Parar takes them away.
    SchematicView::PinLevels dots;
    if (simulating_ && !spiceMode())
        for (const auto& pin : logicPins_)
            if (const auto l = level(pin.net)) dots[{pin.partId, pin.pin}] = *l;
    view_->setPinLevels(std::move(dots));
}

void MainWindow::showMeterResults(const SimulationResult& r) {
    std::map<int, MeterReading> byPart;
    const MeterReading* worst = nullptr;
    auto rank = [](MeterStatus st) {
        switch (st) {
        case MeterStatus::Error: return 3;
        case MeterStatus::Warning: return 2;
        case MeterStatus::Info: return 1;
        default: return 0;
        }
    };
    QStringList messages;
    for (const auto& m : r.meters) {
        if (auto it = meterPart_.find(m.reference); it != meterPart_.end()) byPart[it->second] = m;
        if (rank(m.status) > 0) {
            messages << QStringLiteral("%1: %2").arg(QString::fromStdString(m.reference), UiText::meterMessage(m));
            if (!worst || rank(m.status) > rank(worst->status)) worst = &m;
        }
    }
    view_->setMeterReadings(byPart);
    if (worst) {
        statusLabel_->setText(QStringLiteral("%1: %2").arg(QString::fromStdString(worst->reference), UiText::meterMessage(*worst)));
        statusLabel_->setToolTip(messages.join(QStringLiteral("\n\n")));
    }
}

void MainWindow::updateRightColumn() {
    rightColumn_->setVisible(multimeter_->isVisibleTo(rightColumn_) || properties_->isVisibleTo(rightColumn_));
}

void MainWindow::autosetScope() {
    WaveformView::ScopeSettings s = scopePanel_->settings();
    s.enabled = true;
    const auto& traces = wave_->traces();
    const std::vector<double> t(wave_->xData().begin(), wave_->xData().end());
    s.channels.resize(traces.size());
    std::optional<double> period;
    for (int i = 0; i < traces.size(); ++i) {
        const std::vector<double> y(traces[i].y.begin(), traces[i].y.end());
        const auto cs = instruments::autoScale(y, s.channels[i].ac);
        s.channels[i].perDiv = cs.perDiv;
        s.channels[i].position = cs.position;
        if (i == 0 && y.size() == t.size() && !y.empty()) {
            const auto m = instruments::measure(t, y);
            if (m.frequency && *m.frequency > 0) period = 1.0 / *m.frequency;
            // Trigger in the middle of CH1, on a rising edge.
            const double mid = 0.5 * (m.max + m.min) - (s.channels[0].ac ? m.average : 0.0);
            const double step = s.channels[0].perDiv / 10.0;
            s.triggerLevel = std::round(mid / step) * step;
        }
    }
    s.triggerSource = traces.isEmpty() ? -1 : 0;
    s.triggerRising = true;
    s.delay = 0.0;
    s.timePerDiv = instruments::autoTimePerDiv(t, period);
    scopePanel_->setSettings(s);
    wave_->setScope(scopePanel_->settings());
}

void MainWindow::updateMultimeter() {
    using instruments::DmmMode;
    using instruments::DmmState;
    const DmmMode mode = multimeter_->mode();
    multimeter_->setLeads(dmmName_[0], dmmName_[1]);
    const QString defaultNote = tr("Com as pontas o medidor não interfere no circuito. Para medir como na bancada, "
                                   "ligue o voltímetro ou o amperímetro no circuito.");
    const ResultPtr r = lastResult_;
    if (!r || !r->ok()) {
        multimeter_->setDisplay(instruments::dmmBlank(DmmState::NoData));
        multimeter_->setNote(r ? tr("A simulação falhou: o multímetro não tem o que medir.") : defaultNote, bool(r));
        return;
    }
    const bool amps = mode == DmmMode::AmpsDc || mode == DmmMode::AmpsAc;
    if (!amps && (dmmNet_[0].empty() || dmmNet_[1].empty())) {
        multimeter_->setDisplay(instruments::dmmBlank(DmmState::NoLeads));
        multimeter_->setNote(dmmNet_[0].empty()
                                 ? tr("Falta a ponta + (vermelha). Clique em \"Ponta +\" e depois no ponto que quer medir.")
                                 : tr("Falta a ponta − (preta). Clique em \"Ponta −\" e depois na referência, normalmente o terra."),
                             true);
        return;
    }
    if (mode == DmmMode::Ohms || mode == DmmMode::Diode) {
        if (!r->ohmmeterVolts) {
            multimeter_->setDisplay(instruments::dmmBlank(DmmState::NoData));
            multimeter_->setNote(tr("Rode a simulação (F5) com as duas pontas colocadas para medir."), true);
            return;
        }
        const double v = *r->ohmmeterVolts;
        multimeter_->setDisplay(instruments::dmmFormat(mode, mode == DmmMode::Ohms ? instruments::ohmsFromTest(v) : v,
                                                       multimeter_->rangeIndex()));
        multimeter_->setNote(mode == DmmMode::Ohms
                                 ? tr("Medido com as fontes desligadas, como se faz na bancada: o medidor manda "
                                      "1 mA pela ponta vermelha.")
                                 : tr("Teste de diodo: 1 mA da ponta vermelha (anodo) para a preta (catodo). Um diodo "
                                      "de silício mostra cerca de 0,6 V; OL = aberto ou invertido."));
        return;
    }
    if (r->kind != AnalysisKind::Tran && r->kind != AnalysisKind::Op) {
        multimeter_->setDisplay(instruments::dmmBlank(DmmState::NoData));
        multimeter_->setNote(tr("O multímetro lê o Transitório ou o Ponto de operação."), true);
        return;
    }
    // The samples the meter reads: the voltage between the leads, or the
    // current of the clamp.
    std::vector<double> values;
    if (amps) {
        const auto it = probeVector_.find(dmmClampProbe_);
        const SimVector* v = it == probeVector_.end() ? nullptr : r->deviceCurrent(it->second.substr(2));
        if (!v || v->real.empty()) {
            multimeter_->setDisplay(instruments::dmmBlank(DmmState::NoClamp));
            multimeter_->setNote(tr("Para medir corrente sem abrir o circuito, coloque uma pinça de corrente (Ponta I, "
                                    "tecla I) no componente. Para medir como na bancada, use o amperímetro no circuito."),
                                 true);
            return;
        }
        values = v->real;
    } else {
        const SimVector* a = dmmNet_[0] == "0" ? nullptr : r->voltage(dmmNet_[0]);
        const SimVector* b = dmmNet_[1] == "0" ? nullptr : r->voltage(dmmNet_[1]);
        const std::size_t n = std::max(a ? a->real.size() : 0, b ? b->real.size() : 0);
        if ((dmmNet_[0] != "0" && !a) || (dmmNet_[1] != "0" && !b) || n == 0) {
            multimeter_->setDisplay(instruments::dmmBlank(DmmState::NoData));
            multimeter_->setNote(tr("No modo digital rápido não há tensões analógicas. Use Digital: Preciso."), true);
            return;
        }
        values.resize(n);
        for (std::size_t i = 0; i < n; ++i)
            values[i] = (a && i < a->real.size() ? a->real[i] : 0.0) - (b && i < b->real.size() ? b->real[i] : 0.0);
    }
    std::vector<double> time;
    if (const SimVector* sc = r->scale(); sc && r->kind == AnalysisKind::Tran) time = sc->real;
    double value = 0.0;
    QString note;
    const bool ac = mode == DmmMode::VoltsAc || mode == DmmMode::AmpsAc;
    if (ac) {
        value = instruments::acRms(time, values);
        note = time.empty() ? tr("No ponto de operação não há variação: a leitura AC é zero. Use o Transitório.")
                            : tr("True RMS da parte AC (sem o valor médio), em toda a simulação.");
    } else {
        const double at = wave_->cursorA().value_or(time.empty() ? 0.0 : time.back());
        value = instruments::valueAtTime(time, values, at).value_or(0.0);
        note = time.empty() ? tr("Leitura no ponto de operação.")
                            : tr("Leitura em t = %1 (%2). Clique no gráfico do osciloscópio para ler outro instante.")
                                  .arg(UiText::format(at, "s", 4),
                                       wave_->cursorA() ? tr("cursor do osciloscópio") : tr("fim da simulação"));
    }
    if (amps) {
        for (const auto& pr : doc_->schematic().probes())
            if (pr.id == dmmClampProbe_)
                note = tr("Pinça em %1. ").arg(QString::fromStdString(pr.partReference)) + note;
    }
    multimeter_->setDisplay(instruments::dmmFormat(mode, value, multimeter_->rangeIndex()));
    multimeter_->setNote(note);
}

void MainWindow::updateMeasurements(const QVector<double>& x, const QStringList& names, const QStringList& units,
                                    const QVector<QVector<double>>& ys) {
    const QStringList rows = {tr("Máx"), tr("Mín"), tr("Média"), tr("RMS"), tr("Pico a pico"), tr("Freq.")};
    measureTable_->clear();
    measureTable_->setRowCount(int(rows.size()));
    measureTable_->setColumnCount(int(names.size()));
    measureTable_->setVerticalHeaderLabels(rows);
    QStringList headers;
    for (const auto& n : names) headers << n.section(' ', 0, 0); // "CH1"
    measureTable_->setHorizontalHeaderLabels(headers);
    const std::vector<double> t(x.begin(), x.end());
    for (int c = 0; c < names.size(); ++c) {
        const std::vector<double> y(ys[c].begin(), ys[c].end());
        const auto m = instruments::measure(t, y);
        const std::string u = units[c].toStdString();
        const QString cells[] = {UiText::format(m.max, u, 3), UiText::format(m.min, u, 3), UiText::format(m.average, u, 3),
                                 UiText::format(m.rms, u, 3), UiText::format(m.max - m.min, u, 3),
                                 m.frequency ? UiText::format(*m.frequency, "Hz", 3) : QStringLiteral("—")};
        for (int row = 0; row < rows.size(); ++row) {
            auto* item = new QTableWidgetItem(cells[row]);
            item->setForeground(SchematicView::channelColor(c));
            item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            measureTable_->setItem(row, c, item);
        }
    }
    measureTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
}

} // namespace simc::ui

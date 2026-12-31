// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#pragma once

#include "simc/core/Netlist.h"
#include "simc/sim/SimulationRunner.h"

#include <memory>

#include "simc/instruments/Limits.h"

#include <QMainWindow>
#include <QPointer>

#include <mutex>

#include "AnalysisPanel.h"
#include "EditorDocument.h"
#include "SchematicView.h"

#include "simc/core/Schematic.h"
#include "simc/library/Library.h"
#include "simc/pcb/Board.h"

#include <memory>

class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QTableWidget;
class QTabBar;
class QTabWidget;
class QAction;
class QComboBox;
class QListWidget;
class QStackedWidget;
class QMenu;
class QToolButton;

namespace simc { class McuCoSim; }
namespace simc::digital { class EventSimulator; }

namespace simc::ui {

class ProgramWatch;
class BoardPage;
class EditorDocument;
class LibraryPanel;
class PropertiesPanel;
class WaveformView;
class LogicAnalyzerView;
class MultimeterPanel;
class ScopePanel;
class SerialPanel;
class ToolBox;
class PageBar;
class QuickParts;
class StartPage;

// Main window: schematic editor (telas/Imagem 9) with the results below it.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // The circuit in front. Each open circuit has a tab.
    EditorDocument* document() const { return doc_; }
    int circuitCount() const { return int(circuits_.size()); }
    int currentCircuit() const { return current_; } // -1: none is open
    // The first tab is the start screen; circuit i is tab i + 1.
    QTabBar* circuitTabs() const { return tabBar_; }
    void activateCircuit(int index);
    // Asks to save first; false when the user gives up closing.
    bool closeCircuit(int index);
    SchematicView* schematicView() const { return view_; }
    // Opens a .simc file in a tab of its own, or goes to the tab where it
    // already is (also used for "simcircuito arquivo.simc").
    bool openFile(const QString& path);
    // Start screen: projects, recent files and examples. The window begins
    // in the editor; main() calls this.
    void showStartPage();
    // Saves the choice and shows it at once.
    void chooseTheme(const QString& id);
    void chooseLanguage(const QString& code);
    bool onStartPage() const;
    // The printed circuit board of the circuit in front (F6 goes and comes).
    void showBoard();
    void showSchematic();
    bool onBoardPage() const;
    BoardPage* boardPage() const { return board_; }
    // Button for a newer version; an empty text hides it.
    void showUpdate(const QString& version);
    StartPage* startPage() const { return start_; }
    // Opens an example of exampleCatalog() as a new, unsaved circuit.
    void openExample(const QString& id);
    AnalysisPanel* analysisPanel() const { return analysisPanel_; }
    LogicAnalyzerView* logicAnalyzer() const { return logic_; }
    QTableWidget* measurements() const { return measureTable_; }
    MultimeterPanel* multimeter() const { return multimeter_; }
    ScopePanel* scopePanel() const { return scopePanel_; }
    SerialPanel* serialMonitor() const { return serial_; }
    QAction* serialAction() const { return serialAction_; }
    WaveformView* waveform() const { return wave_; }
    QWidget* resultsWindow() const { return resultsWindow_; }
    // Last simulation result (tests and diagnostics).
    ResultPtr lastResult() const { return lastResult_; }
    ToolBox* toolBox() const { return toolBox_; }
    QuickParts* quickParts() const { return quickParts_; }
    QListWidget* signalChooser() const { return signalList_; }
    // SPICE mode (like LTspice): run once, click on the drawing to plot.
    // Otherwise interactive (like Proteus): instruments and live inputs.
    bool spiceMode() const;
    void setSpiceMode(bool on);
    QAction* runAction() const { return runAction_; }
    const SimulationRunner& runner() const { return runner_; }
    QAction* stopAction() const { return stopAction_; }
    bool isSimulating() const { return simulating_; }
    library::LibraryManager* libraries() const { return libs_.get(); }
    // Opens "Bibliotecas de componentes" (telas/Imagem 7).
    void showLibraries();
    // telas/Imagem 8: "Criar componente"; with a box part, edits it.
    void createComponent(int partId = -1);
    // "Salvar na minha biblioteca…": keeps a copy of the part, with its
    // current values, in Minha biblioteca. `name` empty asks the user.
    bool saveToLibrary(int partId, const QString& name = QString());
    // telas/Imagem 3: the semiconductor model editor, for a part or for the
    // library alone (partId < 0).
    void editModel(int partId = -1);
    // Switches a library part to another datasheet variant (undoable).
    bool setVariant(int partId, const std::string& variantId);
    // Monte Carlo (SPICE mode, advanced level): how many runs (1 = off).
    void setMonteCarloRuns(int runs);
    int monteCarloRuns() const { return mcRuns_; }

    // What the last simulation plotted (for tests and the status bar).
    struct Plotted {
        QString name;
        int probeId = 0; // 0 when not from a probe
        std::string vector;
    };

protected:
    void closeEvent(QCloseEvent*) override;
    void resizeEvent(QResizeEvent*) override;

private:
    void fitTopBar();

private slots:
    void runSimulation();
    void stopSimulation();
    void onStarted();
    void onProgress(double percent);
    void onFinished(simc::ResultPtr result);
    void onDocumentChanged();
    void onPageChanged();
    void checkCircuit(); // warnings and what the analysis can use
    void onInputChanged();

private:
    void buildUi();
    void buildMenus();
    void buildCorner();
    void reportBug();
    bool maybeSave();
    bool save(bool askPath);
    // The page of the schematic; false when it was left without one.
    // `properties`: asked on its tab, with the name and the links.
    bool editSheet(bool properties = false);
    // To a PDF, with the page; without `path` it asks where.
    bool exportSchematic(QString path = {});
    void open();
    void newProject();
    // Puts a circuit in a new tab and shows it. `title` names one without a
    // file. A blank tab that nobody touched is used instead of a new one.
    void openInEditor(Schematic s, const QString& path = {}, const QString& title = {}, pcb::Board board = {},
                      EditorDocument::Memories memories = {});
    void showEditor();
    // Replaces this window with a new one, in the current theme and
    // language, with the same circuit, undo history and place on screen.
    void rebuild();
    // Ends the current run and forgets its results: the circuit is closing.
    void dropRun();
    struct OpenCircuit {
        EditorDocument* doc = nullptr;
        QString title; // while it has no file
        SchematicView::Viewport viewport;
        AnalysisPanel::State analysis;
        bool untouched = false; // the one the window begins with
        bool onBoard = false;   // the board was in front, not the drawing
    };
    // Before another circuit (or the start screen) comes to the front: ends
    // the simulation and keeps what belongs to this one.
    void leaveCircuit();
    // Points the editor and its panels to a circuit.
    void useDocument(EditorDocument* doc);
    void restoreCircuit(int index);
    // Results on screen belong to one circuit: none of them for the next.
    void clearResults();
    // Takes a circuit out of the tabs, without asking.
    void removeCircuit(int index);
    // Index of the tab with this file, or -1.
    int circuitWithFile(const QString& path) const;
    QString circuitName(const OpenCircuit& c) const;
    QString freeTitle() const;
    void syncTabs();
    // Takes the open circuits of the window that this one replaces.
    void adopt(MainWindow& other);
    void updateTitle();
    void showDiagnostics(const Diagnostics& d);
    void showDigitalResults(const SimulationResult& r);
    // Logic LEDs, logic digits and the dots on the terminals, from the level
    // of each net now (or at the end of a run).
    using LevelFn = std::function<std::optional<Logic>(const std::string& net)>;
    void showLevels(const LevelFn& level);
    // Level of a net from its voltage: 0 up to 30 % of the supply, 1 from 60 %.
    std::optional<Logic> levelOf(const std::string& net,
                                 const std::function<std::optional<double>(const std::string&)>& volts) const;
    // Fast digital mode, running live.
    void showLiveDigital(double time, const std::map<std::string, Logic>& levels);
    void showAnalyzer(const std::map<std::string, LogicTrace>& traces, double start, double stop);
    // Which terminals get a dot: those on a net that a logic part or a
    // microcontroller touches.
    void findLogicPins(const Schematic::Built& built, const NetMap& nets);
    void setSimulating(bool on);
    void showMeterResults(const SimulationResult& r);
    // Lights LEDs and lamps of the analog circuit from the node voltages.
    void showAnalogLights(const SimulationResult& r);
    // Co-simulation in interactive mode: LEDs and dots follow the circuit live.
    void showLive(double time, const std::map<std::string, double>& volts);
    void updateLights(const std::function<std::optional<double>(const std::string&)>& volts);
    // Speed (rpm) of DC motors and angle of servos and steppers.
    void showMotors(const SimulationResult& r);
    void updateMotors(const std::function<std::optional<double>(const std::string&)>& volts);
    // Datasheet limits: parts that went past them turn red (Imagem 3).
    void showLimits(const SimulationResult& r);
    void updateMeasurements(const QVector<double>& x, const QStringList& names, const QStringList& units,
                            const QVector<QVector<double>>& ys);
    void startRun();
    // Multimeter panel reading from the last result and the panel settings.
    void updateMultimeter();
    // Scope "Ajustar": scales, time base and trigger from the signals.
    void autosetScope();
    void updateRightColumn();
    // Waveforms, probe readings and tables from a result. `fresh` is false
    // when only the chosen signals changed (SPICE mode).
    void showWaveforms(const SimulationResult& r, bool fresh);
    void fillSignalChooser(const SimulationResult& r);
    void toggleSignal(const std::string& key);
    QString signalName(const std::string& key) const;
    void onInstrumentActivated(ItemRef item);

    std::unique_ptr<library::LibraryManager> libs_;
    // The circuit in front. With no tab open it is a blank one, kept for the
    // next circuit.
    EditorDocument* doc_ = nullptr;
    std::vector<OpenCircuit> circuits_;
    int current_ = -1; // index of doc_ in circuits_
    AnalysisPanel::State defaultAnalysis_;
    QTabBar* tabBar_ = nullptr;
    QToolBar* tabRow_ = nullptr;
    QToolButton* newTab_ = nullptr;
    PageBar* pageBar_ = nullptr;
    int runPage_ = 0;
    int plotPage_ = -1; // SPICE mode: the sheet whose curves can be picked
    SchematicView* view_ = nullptr;
    LibraryPanel* library_ = nullptr;
    PropertiesPanel* properties_ = nullptr;
    SimulationRunner runner_;

    // State of the netlist being simulated, to map results back to probes.
    Netlist lastNetlist_;
    std::map<int, std::string> probeVector_; // probe id -> vector name
    std::vector<Plotted> plotted_;
    bool simulating_ = false;   // Rodar was pressed and Parar not yet
    std::unique_ptr<Schematic> simStart_; // drawing before Rodar, restored by Parar
    bool dropResult_ = false;   // the run still ending belongs to a closed circuit
    bool awaitingResult_ = false;                        // a run started and its result did not arrive yet
    bool rerunPending_ = false; // an input changed while a run was going
    std::shared_ptr<digital::EventSimulator> eventSim_; // fast mode, while running
    std::map<int, std::vector<std::string>> hexNets_;    // logic digit part id -> nets of Q0 to Q3
    std::map<int, DisplayFrame> hexFrames_;              // what they show
    std::map<int, std::string> ledNet_;                  // LED part id -> its net
    struct LogicPin {
        int partId;
        int pin;
        std::string net;
    };
    std::vector<LogicPin> logicPins_;
    std::map<std::string, std::string> logicSupply_; // net of a microcontroller -> net of its VCC
    bool liveRun_ = false; // the current run follows the wall clock
    struct AnalogLight {
        int partId;
        std::string netA, netB;
        std::shared_ptr<Component> component; // copy, to compute the current
    };
    std::vector<AnalogLight> lights_; // analog LEDs and lamps
    struct BoardLed {
        int partId;
        std::string net, gnd, vcc; // pin with the LED, ground and supply of the board
        BoxDefinition::LedKind kind;
        std::string colour; // name of its colour (RGB LED)
    };
    std::vector<BoardLed> boardLeds_; // LED L of microcontroller boards
    struct DisplayPart {
        int partId;
        std::vector<std::string> nets;
        std::shared_ptr<Component> component; // copy
        bool cosim; // its frames come from the co-simulation
    };
    std::vector<DisplayPart> displayParts_;
    std::string powerNotice_;   // chip without supply that the notice on the canvas is about
    std::string displayNotice_; // display that the notice on the canvas is about
    // From the co-simulation, by reference...
    void showDisplays(const std::map<std::string, DisplayFrame>& frames);
    // ...or from the last voltages, without a chip in the circuit.
    void showStaticDisplays(const SimulationResult& r);
    // Microcontroller running in interactive mode: switches and pots change
    // through external sources, without restarting the run.
    struct LiveInputs {
        std::mutex mutex;
        std::map<std::string, double> values; // external source -> value
    };
    std::shared_ptr<LiveInputs> liveInputs_;
    // Serial monitor: the run to which what is typed goes, and its number, so
    // that text still on the way from an earlier run is not shown.
    std::shared_ptr<McuCoSim> talking_;
    // What the programs write in the EEPROM or in the flash goes from the run
    // to the circuit that it belongs to, once the run is over.
    struct MemoryRun {
        std::shared_ptr<McuCoSim> sim;
        QPointer<EditorDocument> doc;
        int generation = 0;
        std::map<std::string, int> parts; // reference -> part
    };
    MemoryRun memoryRun_;
    void keepMemories();
    void restartRun(); // with what changed since it started
    void finishRun(); // stops a run with chips and waits for what they leave
    // Programs compiled again while they run: the run starts over with them.
    ProgramWatch* programs_ = nullptr;
    void onProgramsChanged(const QStringList& references);
    QString reloaded_; // chips whose program is new in this run
    int serialRun_ = 0;
    std::map<std::string, std::string> liveParts_; // reference -> external source
    bool nonLiveInputs_ = false; // other inputs: a change restarts the run
    struct MotorPart {
        int partId;
        std::string kind;
        std::string spiceName; // lower case, prefix of its internal nodes
    };
    std::vector<MotorPart> motors_;
    std::vector<std::pair<std::string, QString>> logicSignals_; // net -> name shown
    std::map<std::string, int> meterPart_; // meter reference -> part id
    QTableWidget* measureTable_ = nullptr;  // oscilloscope measurements
    MultimeterPanel* multimeter_ = nullptr;
    ScopePanel* scopePanel_ = nullptr;
    SerialPanel* serial_ = nullptr;
    QAction* serialAction_ = nullptr;
    QWidget* rightColumn_ = nullptr;
    QAction* multimeterAction_ = nullptr;
    std::string probeSignature_;
    ResultPtr lastResult_;                  // for the multimeter
    std::string dmmNet_[2];                 // nets of the red and black leads ("" = not placed)
    QString dmmName_[2];                    // names shown in the panel
    int dmmClampProbe_ = 0;                 // current probe read in the A modes
    double scopeStopTime_ = -1;             // run length the scope was set for
    QComboBox* modeBox_ = nullptr;
    ToolBox* toolBox_ = nullptr;
    QuickParts* quickParts_ = nullptr;
    QStackedWidget* pages_ = nullptr;  // start screen and editor
    StartPage* start_ = nullptr;       // created the first time it is shown
    QWidget* editorPage_ = nullptr;
    BoardPage* board_ = nullptr;       // created the first time it is shown
    QAction* boardAction_ = nullptr;
    QAction* sheetAction_ = nullptr;
    QVector<QAction*> drawingActions_; // of editorActions_, disabled on the board
    QToolBar* topBar_ = nullptr;
    QToolBar* analysisRow_ = nullptr;  // second row, only on narrow windows
    QAction* analysisAction_ = nullptr;
    QAction* spacerAction_ = nullptr;
    QAction* timeAction_ = nullptr;
    QVector<QMenu*> editorMenus_;      // hidden on the start screen
    QVector<QAction*> editorActions_;  // disabled on the start screen
    QWidget* resultsWindow_ = nullptr;
    QListWidget* signalList_ = nullptr;     // SPICE mode: signals to plot
    std::vector<std::string> chosen_;       // "v:<net>" or "i:<spice name>"
    std::map<std::string, QString> currentRef_; // spice name -> reference, for "I(R1)"
    std::vector<instruments::LimitedPart> limitedParts_;
    int mcRuns_ = 1;
    QAction* mcAction_ = nullptr;
    std::map<std::string, QString> netName_;    // net -> label text

    AnalysisPanel* analysisPanel_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    WaveformView* wave_ = nullptr;
    LogicAnalyzerView* logic_ = nullptr;
    QTableWidget* opTable_ = nullptr;
    QPlainTextEdit* netlistView_ = nullptr;
    QPlainTextEdit* logView_ = nullptr;
    QToolButton* updateButton_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QLabel* coordLabel_ = nullptr;
    QLabel* warningLabel_ = nullptr;
    QLabel* timeLabel_ = nullptr;
    QProgressBar* progress_ = nullptr;
    QAction* runAction_ = nullptr;
    QAction* stopAction_ = nullptr;
    QAction* libraryAction_ = nullptr;
    QAction* quickPartsAction_ = nullptr;
    QAction* propertiesAction_ = nullptr;
    QAction* resultsAction_ = nullptr;
};

} // namespace simc::ui

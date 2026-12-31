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

#include "simc/core/Analysis.h"
#include "simc/pcb/AutoRouter.h"
#include "simc/pcb/Board.h"
#include "simc/pcb/BoardSync.h"

#include <QWidget>

#include "OwnFootprints.h"

#include <atomic>
#include <functional>
#include <map>
#include <set>

class QAction;
class QCheckBox;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QTableWidget;
class QTabWidget;
class QThread;
class QToolBar;
class QToolButton;
class QVBoxLayout;

namespace simc::ui {

class Board3DWindow;
class BoardView;
class EditorDocument;
class OutlineCommands;

// Screen of the printed circuit board: the board in the middle, what can be
// done with it above, and the selected part, the rules and the check at the
// right.
class BoardPage : public QWidget {
    Q_OBJECT
public:
    explicit BoardPage(EditorDocument* doc, QWidget* parent = nullptr);
    ~BoardPage() override;

    void setDocument(EditorDocument* doc);
    // Selects the part and shows its packages in 3D, to choose one.
    void chooseIn3D(const std::string& reference);
    void setPartInfo(pcb::PartInfo info) { info_ = std::move(info); }
    // Where the footprints of the user are kept.
    void setFootprintFolder(const QString& folder) { own_.setFolder(folder); }
    // How long the user simulates the circuit, asked before each measurement.
    void setAnalysis(std::function<Analysis()> fn) { analysis_ = std::move(fn); }
    // Name used in the exported files.
    void setCircuitName(const QString& name) { name_ = name; }
    // Brings the changes of the drawing to the board and says what changed.
    void enter();

    BoardView* view() const { return view_; }
    // Automatic work, in another thread; the page shows the progress and
    // the user can stop it.
    // Only some parts, or all of them.
    void arrange(std::set<int> only = {});
    void route(std::set<std::string> nets = {}, bool restart = false);
    void chooseSides(int choice);
    void makeBoard();
    // Simulates the drawing and notes the current of each net.
    void measureCurrents();
    bool isWorking() const { return thread_ != nullptr; }
    void stopWork(); // and waits for it

    // Makes, changes or imports a footprint for a part.
    void drawFootprint(int partId);
    // Gives the part a footprint; its pins keep their pads when they exist.
    void useFootprint(int partId, const std::string& footprint);
    bool saveTestSheet(int partId, QString path = {});
    // The board with its parts, in a window that follows the changes.
    Board3DWindow* show3D();
    void addConnector();
    void addText(pcb::Pt at);
    enum class Export { Factory, Home, Parts };
    // The window with the tools, the preview and the G-code files.
    void millBoard();
    // An empty path asks for it.
    bool exportAs(Export what, QString path = {});

protected:
    bool eventFilter(QObject* o, QEvent* e) override; // the command line
    void resizeEvent(QResizeEvent*) override;

signals:
    void backRequested();
    void workFinished();
    // The part, with the footprint and pins it has on the board.
    void saveToLibraryRequested(const QString& reference);

private:
    using Work = std::function<QString(pcb::Board&, const std::function<bool(double, const QString&)>&)>;
    // Runs `work` on a copy of the board; the result is one step of the
    // history. It returns what to tell the user.
    void start(const QString& step, const QString& doing, Work work);
    void buildToolBar(QVBoxLayout* page);
    void fitToolBar();
    QWidget* buildRules();
    QWidget* buildCurrents();
    void refreshAll();
    void refreshSelection();
    void refreshRules();
    void refreshCurrents();
    void refreshIssues();
    void changeForm(int form);
    void editCorner(int corner);
    void drawFromNothing();
    void editSide(int after);
    QWidget* buildCommandLine();
    void runCommand();
    QWidget* buildOutlineBar();
    void markCommand();
    void editPart(QVBoxLayout* l, const pcb::BoardPart& p);
    void editCopper(QVBoxLayout* l);
    void editText(QVBoxLayout* l, const pcb::BoardText& t);
    void contextMenu(pcb::Pt at, const QPoint& global);
    void say(const QString& text, bool important = false);
    void chooseFootprint(int partId);
    std::vector<pcb::FootprintChoice> choicesFor(const pcb::BoardPart& p) const; // of the app
    void changeRules(const QString& step, const std::function<void(pcb::Board&)>& fn);
    QString netLabel(const std::string& net) const;
    QComboBox* netBox(const std::string& current, const QString& none) const;

    EditorDocument* doc_;
    pcb::PartInfo info_;
    std::function<Analysis()> analysis_;
    OwnFootprints own_;
    QString name_;
    BoardView* view_;
    OutlineCommands* commands_ = nullptr;
    QWidget* commandLine_ = nullptr; // seen while the outline is drawn
    QLineEdit* command_ = nullptr;
    QWidget* outlineBar_ = nullptr;
    std::map<QString, QToolButton*> outlineButtons_; // by the letters of the command
    QToolButton* outlineEnd_ = nullptr;
    QAction* outlineTool_ = nullptr;
    Board3DWindow* solid_ = nullptr;
    QTabWidget* side_ = nullptr;
    QToolBar* toolBar_ = nullptr;
    QWidget* selected_ = nullptr;
    QListWidget* issues_ = nullptr;
    QLabel* notice_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* links_ = nullptr;
    QLabel* cursor_ = nullptr;
    QProgressBar* progress_ = nullptr;
    QPushButton* stop_ = nullptr;
    QAction *undo_ = nullptr, *redo_ = nullptr, *selectTool_ = nullptr, *trackTool_ = nullptr;
    QAction *top_ = nullptr, *bottom_ = nullptr, *showTop_ = nullptr, *showBottom_ = nullptr;
    QAction* sideChoices_[3] = {}; // both, bottom, top
    QAction* widthAction_ = nullptr;
    std::vector<QAction*> onSelection_;
    bool filling_ = false;    // widgets being filled: their signals are not the user
    bool selectionDue_ = false;

    struct {
        QComboBox *preset, *sides, *form, *fillTop, *fillBottom;
        QDoubleSpinBox *track, *power, *clearance, *edge, *viaSize, *viaDrill, *radius, *width, *height;
        QFormLayout* formRows;
        QCheckBox *jumpers, *practice;
        QDoubleSpinBox *mostWidth, *mostHeight;
        QListWidget* powerNets;
        QLabel *fillTopLabel, *fillBottomLabel;
    } rules_{};
    struct {
        QDoubleSpinBox *factor, *heating;
        QComboBox* copper;
        QTableWidget* nets;
    } currents_{};

    QThread* thread_ = nullptr;
    std::shared_ptr<std::atomic<bool>> cancel_;
};

} // namespace simc::ui

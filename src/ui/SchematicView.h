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

#include "simc/core/Logic.h"
#include "simc/core/Meters.h"
#include "simc/core/Displays.h"
#include "simc/core/Schematic.h"

#include <QAction>
#include <QColor>
#include <QMap>
#include <QPointF>
#include <QString>
#include <QWidget>

#include <functional>
#include <map>

#include <memory>
#include <optional>
#include <set>

namespace simc::ui {

class EditorDocument;

// Canvas of the schematic editor (telas/Imagem 9). It paints the document
// and turns mouse and keyboard input into edits on the EditorDocument.
class SchematicView : public QWidget {
    Q_OBJECT
public:
    enum class Tool { Select, Wire, Place, Move, Label, VoltageProbe, CurrentProbe, DmmPlus, DmmMinus };
    // Editor commands with the shortcuts of telas/Imagem 9.
    enum class Command {
        Select, Wire, Move, Rotate, Mirror, Delete, Undo, Redo, Copy, Paste,
        SelectAll, Fit, VoltageProbe, CurrentProbe, Label, AddComponent, GridSnap, DmmPlus, DmmMinus
    };
    QAction* action(Command c) const { return actions_.value(c); }

    explicit SchematicView(EditorDocument* doc, QWidget* parent = nullptr);

    // Shows another open circuit. What was being drawn is given up.
    void setDocument(EditorDocument* doc);
    // The part of the drawing on screen: each open circuit keeps its own.
    struct Viewport {
        QPointF offset{200, 200};
        double zoom = 1.0;
        bool fitted = true;
    };
    Viewport viewport() const { return {offset_, zoom_, fitted_}; }
    void setViewport(const Viewport& v);

    Tool tool() const { return tool_; }
    const std::set<ItemRef>& selection() const { return selection_; }
    void setSelection(std::set<ItemRef> items);

    bool gridSnap() const { return snap_; }
    void setGridSnap(bool on);

    // Pixels per grid step at 100 % zoom.
    static constexpr double kGrid = 12.0;

    // Converts between widget pixels and grid coordinates (for tests too).
    QPointF toScreen(GridPoint g) const;
    QPointF toGrid(QPointF screen) const;

    // Text shown next to probes after a simulation (probe id -> text).
    void setProbeReadings(QMap<int, QString> readings);
    // Short results drawn above parts after a run ("2950 rpm", "90°"), and
    // the shaft angle (degrees) for servos and steppers.
    void setPartReadouts(std::map<int, QString> texts, std::map<int, double> angles);
    // SPICE mode with results: clicks plot instead of selecting (Esc ends it).
    void setPlotPicking(bool on);
    bool plotPicking() const { return plotPicking_; }
    const std::map<int, QString>& partReadouts() const { return partTexts_; }
    // Parts that went past a datasheet limit: drawn red, the message as tooltip.
    void setBurntParts(std::map<int, QString> parts);
    const std::map<int, QString>& burntParts() const { return burnt_; }
    // Logic LEDs to draw lit (part ids), after a simulation.
    // Banner on the canvas instead of "Simulando" (empty: none).
    // `problem` paints it orange: something needs the user.
    void setNotice(const QString& text, bool problem = false);
    bool noticeIsProblem() const { return noticeProblem_ && !notice_.isEmpty(); }
    const QString& notice() const { return notice_; }
    // `colours`: the light of the lit ones that are not the usual yellow.
    void setLitLeds(std::set<int> parts, std::map<int, QColor> colours = {});
    const std::set<int>& litLeds() const { return litLeds_; }
    const std::map<int, QColor>& ledColours() const { return ledColours_; }

    // Logic level at the terminals (part id, pin), drawn as a dot while the
    // interactive simulation runs: red = 0, green = 1, grey = neither.
    using PinLevels = std::map<std::pair<int, int>, Logic>;
    void setPinLevels(PinLevels levels);
    const PinLevels& pinLevels() const { return pinLevels_; }
    static QColor levelColor(Logic level);

    // What the displays show (part ids).
    void setDisplays(std::map<int, DisplayFrame> frames);
    const std::map<int, DisplayFrame>& displays() const { return displays_; }

    // Simulation mode: the drawing is locked and only inputs (logic
    // switches, potentiometers) react to the mouse. Stop unlocks it.
    void setSimulating(bool on);
    // Voltmeter / ammeter readings by part id, drawn as a display under each
    // meter with the colour of its status.
    void setMeterReadings(std::map<int, MeterReading> readings);
    const std::map<int, MeterReading>& meterReadings() const { return meters_; }
    static QColor statusColor(MeterStatus s);
    bool simulating() const { return simulating_; }
    // Parts the user operates during the simulation.
    static bool isInput(const Part& p);
    // Tools and commands that still work while the simulation runs.
    static bool probeTool(Tool t);
    static bool probeCommand(Command c);
    // Gives a net label another name, as one undo step. False when nothing
    // changed (empty or same name, or a simulation is running).
    bool renameLabel(int id, const QString& name);
    void askLabelName(int id); // the same, asking the user
    // Operates an input: a switch flips; a potentiometer moves `step` percent.
    // A joystick presses or releases its button.
    void operateInput(int partId, double step);
    // Moves a joystick to x, y (0..100 %; right and up are 100 %).
    void moveJoystick(int partId, double x, double y);
    // Places copies of `prototype` (a library component with its variant
    // parameters); `name` is shown in the status bar.
    void startPlacingComponent(std::unique_ptr<simc::Component> prototype, const QString& name);
    // Channel colours used by probes (CH1, CH2...).
    static QColor channelColor(int index);
    // A picture of a whole circuit, for the project cards.
    static QPixmap picture(const Schematic& s, QSize size, double pixelRatio);

public slots:
    void setTool(simc::ui::SchematicView::Tool t);
    void startPlacing(const QString& kindId);
    void rotateSelection();
    void mirrorSelection();
    void deleteSelection();
    void selectAll();
    void copySelection();
    void paste();
    void fitToView();
    // Nobody zoomed or moved the drawing since fitToView().
    bool isFitted() const { return fitted_; }
    void cancel();

signals:
    void selectionChanged();
    void addComponentRequested();
    void toolChanged(simc::ui::SchematicView::Tool t);
    void cursorMoved(simc::GridPoint p);
    void hintChanged(const QString& hint);
    // An input (switch, potentiometer) was operated.
    void inputChanged();
    // A probe was placed while simulating (a live change, no undo step).
    void probesChanged();
    // Double click on a probe or an instrument: open its window.
    void instrumentActivated(simc::ItemRef item);
    // SPICE mode, after a run: a click on a wire or pin asks for its voltage,
    // a click on a part for its current (like LTspice).
    void plotPointRequested(simc::GridPoint p);
    void plotPartRequested(int partId);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    bool event(QEvent*) override; // tooltips with the meter messages

private:
    struct PinHit {
        int partId;
        int pin;
        GridPoint pos;
    };

    GridPoint snapped(QPointF screen, std::optional<PinHit>* pin = nullptr) const;
    std::optional<PinHit> pinNear(QPointF gridPos, double radius) const;
    std::optional<ItemRef> itemAt(QPointF gridPos) const;
    std::set<ItemRef> itemsIn(QRectF gridRect) const;
    bool isConnectionPoint(GridPoint p) const;
    std::vector<GridPoint> wireRoute() const; // committed points + preview
    void finishWire();
    void commitMove();
    bool editOrLive(const QString& text, const std::function<bool(Schematic&)>& fn);
    QString describePin(const PinHit& h) const;
    QString hintText() const;
    void refreshHint();

    // Where the name of a label is drawn, on the screen.
    QRectF labelBox(const NetLabel& l) const;
    const NetLabel* labelAt(QPointF screen) const;
    // Side of a free pin at `pos` (see pinSide); none when a wire is there.
    std::optional<int> freePinSide(GridPoint pos) const;
    // The label the label tool acts on; null when the click is for a new one.
    const NetLabel* labelForTool() const;
    // How a new label at `pos` runs: away from the part on a free pin, so the
    // names of neighbour pins do not cover each other.
    int labelDirection(GridPoint pos) const;
    void paintLabel(QPainter& p, const NetLabel& l, const QColor& color);
    void paintGrid(QPainter& p);
    void paintPart(QPainter& p, const Part& part, const QColor& color, bool ghost = false);
    void paintOverlay(QPainter& p);

    EditorDocument* doc_;
    Tool tool_ = Tool::Select;
    std::set<ItemRef> selection_;
    bool snap_ = true;

    // View transform.
    QPointF offset_{200, 200};
    double zoom_ = 1.0;
    bool fitted_ = false;

    // Mouse state.
    QPointF mouse_;
    GridPoint cursor_;
    std::optional<PinHit> hoverPin_;
    std::optional<int> labelTurn_; // chosen with R while placing labels
    bool panning_ = false;
    QPointF panStart_;
    bool rubberBand_ = false;
    QPointF bandStart_;
    bool dragging_ = false;
    bool simulating_ = false;
    int heldStick_ = 0;     // joystick whose stick follows the mouse during the simulation
    void pressJoystick(const Part& part);
    void dragStick();
    int heldButton_ = 0;    // push button held down during the simulation
    int pressedSwitch_ = 0; // logic switch under the press, flips on release without drag
    // Wire editing (Proteus style): drag one segment or one end of a wire.
    struct WireDrag {
        int wire = 0;     // 0 = not dragging a wire
        int segment = -1; // segment being moved sideways, or
        int point = -1;   // end/corner point being moved
    } wireDrag_;
    bool applyWireDrag(Schematic& s) const;
    void commitWireDrag();
    GridPoint dragStart_;
    GridPoint dragDelta_;

    // Wire tool.
    std::vector<GridPoint> wirePoints_;
    bool horizontalFirst_ = true;
    int pinSide(const PinHit& hit) const; // 0 right, 1 down, 2 left, 3 up
    QString wireStartText_;

    // Place tool.
    void nextGhost();
    std::unique_ptr<Part> ghost_;
    QString placingKind_; // display name of what is being placed
    std::unique_ptr<Component> placingProto_;

    // Copied circuits go through the clipboard of the system, so they can be
    // pasted in another open circuit or another window.
    void watchDocument();
    void onDocumentChanged();
    QString lastPasted_; // the copy being pasted again and again...
    int pasteCount_ = 0; // ...and how many times

    QMap<int, QString> readings_;
    std::set<int> litLeds_;
    std::map<int, QColor> ledColours_;
    std::map<int, DisplayFrame> displays_;
    PinLevels pinLevels_;
    QString notice_;
    bool noticeProblem_ = false;
    bool plotPicking_ = false;
    std::map<int, QString> partTexts_;
    std::map<int, QString> burnt_;
    std::map<int, double> partAngles_;
    std::map<int, MeterReading> meters_;
    QMap<Command, QAction*> actions_;
    Connectivity cache_; // connectivity of the current document
};

} // namespace simc::ui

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

#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>

#include <optional>

namespace simc::ui {

// Oscilloscope-style plot: 10 x 8 divisions, several traces sharing the
// same horizontal axis, and a vertical cursor that follows the mouse.
class WaveformView : public QWidget {
    Q_OBJECT
public:
    struct Trace {
        QString name;
        QString unit;
        QColor color;
        QVector<double> y;
    };
    // Monte Carlo runs of a trace: drawn thin and faded in the colour of
    // trace `parent`, on its axis; not listed and not used by the cursors.
    struct ExtraTrace {
        int parent = 0;
        QVector<double> y;
    };
    // Call after setData (which clears them). Plain plot only.
    void setExtraTraces(QVector<ExtraTrace> extras);
    const QVector<ExtraTrace>& extraTraces() const { return extras_; }

    // Oscilloscope mode (transient results, telas/Imagem 1): every channel
    // has its own scale and position, the time base and the trigger choose
    // which part of the run is on the screen.
    struct ScopeChannel {
        double perDiv = 1.0;   // units per division
        double position = 0.0; // divisions from the centre where 0 sits
        bool ac = false;       // AC coupling: the average is removed
    };
    struct ScopeSettings {
        bool enabled = false;
        double timePerDiv = 1e-3;
        QVector<ScopeChannel> channels;
        int triggerSource = 0; // channel index, -1 = free running
        double triggerLevel = 0.0;
        bool triggerRising = true;
        bool single = false;   // Único: first trigger only
        double delay = 0.0;    // horizontal position: screen shift from the trigger, s
    };

    explicit WaveformView(QWidget* parent = nullptr);

    void setData(QVector<double> x, QString xUnit, QVector<Trace> traces, bool logX = false);
    void clear();
    void setPlaceholder(const QString& text);

    void setScope(const ScopeSettings& s);
    const ScopeSettings& scope() const { return scope_; }
    // Start of the screen in scope mode (after the trigger).
    std::optional<double> screenStart() const { return screenStart_; }
    // Cursors: a click fixes A, Shift+click (or right click) fixes B,
    // double click clears them.
    std::optional<double> cursorA() const { return cursorA_; }
    std::optional<double> cursorB() const { return cursorB_; }
    void setCursors(std::optional<double> a, std::optional<double> b);
    // Shows the two time cursors at 30 % and 70 % of the screen, or hides them.
    void setTimeCursors(bool on);
    // Plain plot (SPICE mode, like LTspice). Each cursor is a crosshair whose
    // vertical line (x) and horizontal line (y) move on their own. Attached
    // to a trace (index >= 0), y follows the trace as x moves; dragging the
    // horizontal line sets it free (trace -1) at any level.
    int cursorTraceA() const { return traceA_; }
    int cursorTraceB() const { return traceB_; }
    void setCursorTraces(int a, int b);
    // Frees cursor 0 or 1 and puts its horizontal line at y (unit of axis).
    void setCursorLevel(int which, double y, int axis = 0);
    // y of cursor A (0) or B (1): the trace value or the free level.
    std::optional<double> cursorValue(int which) const;

    // Vertical axes of the plain plot: one per unit (V on the left, A on the
    // right, like LTspice), each with its own range.
    struct Axis {
        QString unit;
        double min = 0.0, max = 1.0;
        bool manual = false; // set by zoom or by the user; else autoscaled
    };
    const QVector<Axis>& axes() const { return axes_; }
    int axisOf(int trace) const;
    void setAxisRange(int axis, double min, double max);
    // Horizontal view (zoom). zoomFull shows everything again; zoomBack
    // goes back one zoom step.
    double viewXMin() const { return xMin_; }
    double viewXMax() const { return xMax_; }
    void zoomTo(double x0, double x1, std::optional<QVector<std::pair<double, double>>> y = std::nullopt);
    void zoomFull();
    bool zoomBack();
    bool gridVisible() const { return grid_; }
    void setGridVisible(bool on);

    // Level cursors: two horizontal lines (Y1, Y2) on one trace, in its unit.
    struct LevelCursors {
        bool on = false;
        int trace = 0;
        double y1 = 0.0, y2 = 0.0;
    };
    void setLevelCursors(bool on, int trace);
    void setLevelValues(double y1, double y2);
    const LevelCursors& levelCursors() const { return levels_; }
    const QVector<double>& xData() const { return x_; }
    const QVector<Trace>& traces() const { return traces_; }

    QSize minimumSizeHint() const override { return {320, 200}; }

signals:
    void cursorsChanged();
    // The user dragged or zoomed the oscilloscope screen (scope() changed).
    void scopeEdited();

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    QRectF plotRect() const;
    double xToPixel(double x, const QRectF& r) const;
    double pixelToX(double px, const QRectF& r) const;
    void updateWindow();
    void paintScope(QPainter& p, const QRectF& r);
    double coupledOffset(int trace) const;
    double traceToPixelY(int trace, double v, const QRectF& r) const;
    double pixelToTraceY(int trace, double py, const QRectF& r) const;
    int nearestTrace(double x, double py, const QRectF& r) const;
    // Plain plot (WaveformPlot.cpp).
    void paintPlot(QPainter& p, const QRectF& r);
    void paintPlotCursors(QPainter& p, const QRectF& r);
    void computeAxes(bool keepManual);
    void autoscaleAxes();
    void pushView();
    void plotPress(QMouseEvent* e);
    void plotMove(QMouseEvent* e);
    void plotRelease(QMouseEvent* e);
    void showPlotMenu(const QPoint& global);
    void editAxis(int axis); // -1 = x
    std::optional<double> cursorX(int which) const { return which == 0 ? cursorA_ : cursorB_; }
    double cursorY(int which) const;
    int cursorAxis(int which) const;
    enum class PlotDrag { None, X, Y, XY };
    PlotDrag plotGrab(QPointF pos, const QRectF& r, int* which) const;
    PlotDrag plotDrag_ = PlotDrag::None;
    // Oscilloscope screen: drag to move (time and channel position), wheel
    // to change time/div (Shift: V/div of the channel under the mouse).
    bool scopePressing_ = false, scopePanning_ = false;
    int scopePanChannel_ = 0;
    QPointF scopeLast_;
    void scopePan(QPointF delta, bool allChannels);
    int plotDragWhich_ = 0;
    QVector<Axis> axes_;
    struct View {
        double x0, x1;
        QVector<Axis> axes;
    };
    QVector<View> zoomStack_;
    bool zoomed_ = false;
    bool grid_ = true;
    bool pressing_ = false, boxing_ = false, panning_ = false;
    QPointF pressPos_, boxEnd_, panLast_;
    std::optional<double> freeY_[2];
    int freeAxis_[2] = {0, 0};
    mutable QVector<QRectF> labelRects_;
    QPointF mousePos_{-1, -1};
    void paintLevelLines(QPainter& p, const QRectF& r);
    void drawReadout(QPainter& p, const QRectF& r, double anchorPx, const QStringList& lines,
                     const QVector<QColor>& colors);
    enum class Drag { None, A, B, Y1, Y2 };
    Drag grab(QPointF pos, const QRectF& r) const;
    Drag drag_ = Drag::None;
    int traceA_ = 0, traceB_ = 0;
    LevelCursors levels_;

    ScopeSettings scope_;
    std::optional<double> screenStart_;
    std::optional<double> cursorA_, cursorB_;
    QVector<double> means_;

    QVector<double> x_;
    QString xUnit_;
    QVector<Trace> traces_;
    QVector<ExtraTrace> extras_;
    bool logX_ = false;
    double xMin_ = 0, xMax_ = 1, yMin_ = 0, yMax_ = 1;
    int cursorPx_ = -1;
    QString placeholder_;
};

} // namespace simc::ui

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

#include "simc/pcb/Board.h"
#include "simc/pcb/BoardCheck.h"
#include "simc/pcb/Sketch.h"

#include <QWidget>

#include <functional>
#include <optional>
#include <set>

namespace simc::ui {

class EditorDocument;

// The board seen from the top: placing parts and drawing tracks with the
// mouse. Every change is one step of the history of the board.
class BoardView : public QWidget {
    Q_OBJECT
public:
    enum class Tool { Select, Track, Text, Hole, Outline, Pen, Ask };

    explicit BoardView(EditorDocument* doc, QWidget* parent = nullptr);
    void setDocument(EditorDocument* doc);

    Tool tool() const { return tool_; }
    void setTool(Tool t);
    // Side where tracks are drawn. The other one is shown behind.
    pcb::Side side() const { return side_; }
    void setSide(pcb::Side s);
    pcb::Coord grid() const { return grid_; }
    void setGrid(pcb::Coord g);
    // Width of the next track; 0 = the one of the rules for its net.
    void setTrackWidth(pcb::Coord w) { width_ = w; }
    void setSideVisible(pcb::Side s, bool on);
    bool sideVisible(pcb::Side s) const { return visible_[int(s)]; }

    const std::set<pcb::BoardRef>& selection() const { return selection_; }
    void select(std::set<pcb::BoardRef> items);
    // Net shown brighter than the others ("" = none).
    void highlight(const std::string& net);
    const std::string& highlighted() const { return net_; }
    void fitToView();
    bool isFitted() const { return fitted_; }
    void showSpot(pcb::Pt at); // brings a warning to the middle

    void rotateSelection();
    void flipSelection();
    void deleteSelection();
    // Takes a corner out of the edge of the board.
    void deleteCorner(int corner);
    // And everything that was drawn, to begin from an empty board.
    void removeOutline();
    // The figure being drawn, for who types it instead of using the mouse.
    const std::vector<pcb::BoardCorner>& pen() const { return pen_; }
    void penTo(pcb::Pt to);
    void penUndo();
    void closePen();
    void endPen(); // leaves it open, as a line
    void setPenArc(bool on); // the next sides go on as arcs
    bool penArc() const { return penArc_; }
    // Asks for a point, or for something that is drawn. What the click would
    // give follows the mouse, and `from` is where a line comes from.
    using AskPreview = std::function<std::vector<pcb::Figure>(pcb::Pt)>;
    enum class Asks { Point, Figure, Removal };
    void ask(AskPreview preview, std::optional<pcb::Pt> from = {}, Asks what = Asks::Point);
    double touch() const { return 12 / scale_; } // how far a click still reaches a line
    // Where typed coordinates start, marked while the outline is drawn.
    void setTypedOrigin(pcb::Pt at) { typedOrigin_ = at; }
    bool drawsOutline() const { return tool_ == Tool::Outline || tool_ == Tool::Pen || tool_ == Tool::Ask; }
    pcb::Pt aim() const { return asks_ == Asks::Point ? penPoint() : cursor_; } // where a click would be
    void setOrtho(bool on);
    bool ortho() const { return ortho_; }
    // Makes a curved side straight again.
    void straightenSide(int after);
    void cancel();

    // What the board has now, computed after each change.
    const pcb::BoardLinks& links() const { return links_; }
    const std::vector<pcb::BoardIssue>& issues() const { return issues_; }

    QPointF toScreen(pcb::Pt p) const;
    pcb::Pt toBoard(QPointF p) const;

signals:
    void selectionChanged();
    void toolChanged();
    void sideChanged();
    void cursorMoved(pcb::Pt at);
    void checked();               // links() and issues() are new
    void hint(const QString& text);
    void textRequested(pcb::Pt at);
    void editRequested(pcb::BoardRef item); // double click
    void contextRequested(pcb::Pt at, const QPoint& global);
    void cornerRequested(int corner); // double click on a corner of the edge
    void sideRequested(int after);    // or on the middle of a side
    void typed(const QString& text);  // while the outline is drawn: letters are commands
    void pointPicked(pcb::Pt at);     // the answer to ask()
    void penChanged();
    void figureDrawn();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void leaveEvent(QEvent*) override;
    bool event(QEvent*) override;

private:
    struct Drawing { // a track being drawn
        std::string net;
        std::vector<pcb::Track> tracks;
        std::vector<pcb::Via> vias;
        pcb::Pt from;
        bool diagonalFirst = false;
    };
    enum class Drag { None, Pan, Items, Box, Edge, Corner, Side, Pen };

    void refresh();
    void recheck();
    const pcb::Board& shown() const; // the board, or the one being dragged
    pcb::Pt snap(pcb::Pt p) const;
    pcb::Pt snapToCopper(pcb::Pt p, std::string* net, bool* joined) const;
    std::optional<pcb::BoardRef> itemAt(pcb::Pt p) const;
    std::string netAt(pcb::Pt p) const;
    unsigned edgeAt(QPointF screen) const; // 1 left, 2 top, 4 right, 8 bottom
    // The edge as straight pieces between corners.
    struct OnEdge {
        int corner = -1; // under the mouse
        int after = -1;  // or the piece that starts at this corner
        bool middle = false; // by its middle, which curves it
        pcb::Pt at;      // where the new corner would be
    };
    OnEdge edgeSpot(QPointF screen) const;
    void moveCorner();
    void bendSide();
    // A new edge drawn from nothing.
    pcb::Pt penPoint(bool* held = nullptr) const; // held: on something drawn before
    void addFigure(std::vector<pcb::BoardCorner> corners, bool closed);
    void paintFigures(QPainter& p, const pcb::Board& b) const;
    void paintAsk(QPainter& p) const;
    bool penCloses(QPointF screen) const;
    void penDown(Qt::KeyboardModifiers m);
    void penUp();
    void paintPen(QPainter& p) const;
    pcb::Coord reach(double pixels) const { return pcb::Coord(pixels / scale_); }
    pcb::Coord widthOf(const std::string& net) const;
    std::vector<pcb::Track> preview() const;
    bool collides(const pcb::Shape& s, unsigned sides, const std::string& net, bool drill = false) const;
    void fixTracks();
    void addViaHere();
    void finishTrack();
    void moveItems(pcb::Board& b, pcb::Pt delta) const;
    void paintPart(QPainter& p, const pcb::Board& b, const pcb::BoardPart& part) const;
    void updateCursor();

    EditorDocument* doc_;
    Tool tool_ = Tool::Select;
    pcb::Side side_ = pcb::Side::Bottom;
    bool visible_[2] = {true, true};
    pcb::Coord grid_ = 1270;
    pcb::Coord width_ = 0;
    double scale_ = 0.01; // pixels per micrometre
    QPointF origin_;      // screen position of (0, 0)
    bool fitted_ = true;

    std::set<pcb::BoardRef> selection_;
    std::string net_;
    std::optional<Drawing> draw_;
    Drag drag_ = Drag::None;
    unsigned edge_ = 0;
    int corner_ = -1; // last corner touched
    std::vector<pcb::BoardCorner> pen_; // corners of the edge being drawn
    std::vector<pcb::Pt> stroke_;       // and the line of the hand after them
    bool penStraight_ = false;          // Shift: only at 45 degrees
    bool ortho_ = false, penArc_ = false;
    AskPreview ask_;
    std::optional<pcb::Pt> askFrom_;
    Asks asks_ = Asks::Point;
    pcb::Pt typedOrigin_;
    pcb::Pt pressed_, cursor_;
    QPointF pressedScreen_, lastScreen_;
    bool moved_ = false;
    std::optional<pcb::Board> moving_;
    std::optional<pcb::Pt> spot_;

    std::vector<pcb::Copper> copper_;
    std::vector<pcb::FillArea> fill_;
    pcb::BoardLinks links_;
    std::vector<pcb::BoardIssue> issues_;
};

} // namespace simc::ui

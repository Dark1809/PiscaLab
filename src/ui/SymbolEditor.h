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

#include "simc/core/BoxPart.h"

#include <QDialog>
#include <QWidget>

#include <functional>
#include <optional>
#include <vector>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace simc::ui {

// The sheet where the user draws a symbol: pieces on a half-square grid and
// pins on the grid of the wires. It changes `definition()` and keeps its own
// undo history.
class SymbolCanvas : public QWidget {
    Q_OBJECT
public:
    enum class Tool { Select, Line, Rect, Ellipse, Arc, Text, Pin };

    explicit SymbolCanvas(QWidget* parent = nullptr);

    void setDefinition(BoxDefinition d); // forgets the history
    const BoxDefinition& definition() const { return def_; }
    void setTool(Tool t);
    Tool tool() const { return tool_; }

    // The selected piece: index in drawing or in pins, or -1.
    int stroke() const { return stroke_; }
    int pin() const { return pin_; }
    void selectPin(int i);
    // One step of the history. Steps with the same `merge` name, one after
    // the other, count as one (letters being typed).
    void change(const std::function<void(BoxDefinition&)>& fn, const QString& merge = {});
    void undo();
    void redo();
    bool canUndo() const { return !past_.empty(); }
    bool canRedo() const { return !future_.empty(); }
    void removeSelected();
    void fit();

    QPointF toScreen(QPointF grid) const { return origin_ + grid * unit_; }

signals:
    void changed();
    void selectionChanged();
    void toolChanged();
    void textAdded();
    void hint(const QString& text);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    using Point = SymbolStroke::Point;
    Point snapped(QPointF screen) const;
    GridPoint pinPoint(QPointF screen) const;
    void select(int stroke, int pin);
    bool hits(const SymbolStroke& s, QPointF screen) const;
    void finishLine();
    void cancel();
    void restore(BoxDefinition d);
    char sideFor(GridPoint at) const;

    BoxDefinition def_, before_;
    std::vector<BoxDefinition> past_, future_;
    QString merge_;
    Tool tool_ = Tool::Select;
    double unit_ = 18;
    QPointF origin_;
    bool placed_ = false; // the user moved the view: do not fit again
    int stroke_ = -1, pin_ = -1;
    int handle_ = -1; // point of the selected piece being dragged
    bool dragging_ = false, moved_ = false, panning_ = false;
    QPointF pressed_, panFrom_;
    std::optional<SymbolStroke> drawn_; // being drawn
};

// "Desenhar o símbolo": the sheet, the tools and what can be changed in the
// selected piece.
class SymbolEditor : public QDialog {
    Q_OBJECT
public:
    explicit SymbolEditor(BoxDefinition d, QWidget* parent = nullptr);

    SymbolCanvas* canvas() const { return canvas_; }
    BoxDefinition definition() const { return canvas_->definition(); }

private:
    void refresh();
    void startFrom(int model);

    SymbolCanvas* canvas_;
    QButtonGroup* tools_;
    QPushButton *undo_, *redo_;
    QLabel *hint_, *what_, *nameLabel_, *sizeLabel_, *numberLabel_, *sideLabel_;
    QLineEdit* name_;
    QDoubleSpinBox* size_;
    QSpinBox* number_;
    QComboBox* side_;
    QCheckBox *filled_, *names_, *numbers_;
    QPushButton* remove_;
    bool filling_ = false;
};

} // namespace simc::ui

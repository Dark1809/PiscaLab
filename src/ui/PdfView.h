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

#include "simc/modelgen/DatasheetText.h"

#include <QAbstractScrollArea>
#include <QColor>
#include <QImage>
#include <QPolygonF>
#include <QString>

#include <memory>
#include <optional>
#include <vector>

namespace Poppler {
class Document;
}

namespace simc::ui {

// A PDF file read with Poppler: page images and the words with positions.
// The file is only read, never changed or copied.
class PdfFile {
public:
    PdfFile();
    ~PdfFile();
    PdfFile(PdfFile&&) noexcept;
    PdfFile& operator=(PdfFile&&) noexcept;
    // false + a message in Portuguese when it cannot be used.
    bool open(const QString& path, QString* error);
    int pageCount() const;
    QSizeF pageSize(int page) const; // points; pages start at 1
    QImage render(int page, double scale) const; // scale 1 = 72 dpi
    std::vector<modelgen::TextWord> words(int page) const;
    QString text(int page) const;

private:
    std::unique_ptr<Poppler::Document> doc_;
};

// Shows one page, with zoom, a highlighted row, marks that can be dragged
// and a curve drawn over the graph. Positions are in points of the page,
// so they stay in place when the zoom changes.
class PdfView : public QAbstractScrollArea {
    Q_OBJECT
public:
    struct Mark {
        int id = 0;
        QPointF pos;
        QColor color;
        QString label;
        Qt::Orientations lines; // guide lines across the page (axis marks)
    };

    explicit PdfView(QWidget* parent = nullptr);
    void setFile(const PdfFile* file);
    void showPage(int page);
    int page() const { return page_; }
    double zoom() const { return zoom_; }
    void zoomBy(double factor); // leaves the "fit width" mode
    void fitWidth();
    void setHighlight(const QRectF& rect); // empty = none
    void setMarks(std::vector<Mark> marks);
    void setCurve(const QPolygonF& curve);
    // While picking, the cursor is a cross with a magnifier, and a click
    // emits picked(). Otherwise dragging moves the page.
    void setPicking(bool on);
    QPoint toViewport(const QPointF& pagePoint) const;
    QPointF toPage(const QPointF& viewportPoint) const;

signals:
    void picked(const QPointF& pagePoint);
    void markMoved(int id, const QPointF& pagePoint);
    void markRemoved(int id); // right click
    void pageChanged(int page);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    bool viewportEvent(QEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void scrollContentsBy(int, int) override { viewport()->update(); }

private:
    void setZoom(double zoom);
    void updateBars();
    QPointF origin() const; // of the page in the viewport
    int markAt(const QPoint& pos) const;
    void refreshCursor();
    void paintMagnifier(QPainter& p);

    const PdfFile* file_ = nullptr;
    int page_ = 1;
    double zoom_ = 1.0;
    bool fit_ = true;
    QImage image_;            // the page at the current zoom
    mutable QImage detail_;   // the page at a high resolution, for the magnifier
    QRectF highlight_;
    std::vector<Mark> marks_;
    QPolygonF curve_;
    bool picking_ = false;
    int dragMark_ = -1;
    bool panning_ = false;
    QPoint last_;
    std::optional<QPoint> hover_;
};

} // namespace simc::ui

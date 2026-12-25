// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "PdfView.h"
#include "Theme.h"

#include <poppler-qt6.h>

#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>

#include <algorithm>
#include <cmath>

namespace simc::ui {

PdfFile::PdfFile() = default;
PdfFile::~PdfFile() = default;
PdfFile::PdfFile(PdfFile&&) noexcept = default;
PdfFile& PdfFile::operator=(PdfFile&&) noexcept = default;

bool PdfFile::open(const QString& path, QString* error) {
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return false;
    };
    if (!QFileInfo(path).isReadable()) return fail(QObject::tr("Não consegui abrir \"%1\". Confira se o arquivo existe e se você pode ler.").arg(path));
    auto doc = Poppler::Document::load(path);
    if (!doc) return fail(QObject::tr("\"%1\" não é um PDF que eu consiga ler. Se você baixou da internet, talvez o site tenha salvo "
                                      "uma página em vez do PDF: baixe de novo.").arg(QFileInfo(path).fileName()));
    if (doc->isLocked()) return fail(QObject::tr("Este PDF pede senha para abrir. Use uma cópia sem senha."));
    if (doc->numPages() < 1) return fail(QObject::tr("Este PDF não tem páginas."));
    doc->setRenderHint(Poppler::Document::Antialiasing);
    doc->setRenderHint(Poppler::Document::TextAntialiasing);
    doc_ = std::move(doc);
    return true;
}

int PdfFile::pageCount() const { return doc_ ? doc_->numPages() : 0; }

QSizeF PdfFile::pageSize(int page) const {
    if (!doc_) return {};
    const auto p = doc_->page(page - 1);
    return p ? p->pageSizeF() : QSizeF();
}

QImage PdfFile::render(int page, double scale) const {
    if (!doc_) return {};
    const auto p = doc_->page(page - 1);
    return p ? p->renderToImage(72.0 * scale, 72.0 * scale) : QImage();
}

std::vector<modelgen::TextWord> PdfFile::words(int page) const {
    std::vector<modelgen::TextWord> out;
    if (!doc_) return out;
    const auto p = doc_->page(page - 1);
    if (!p) return out;
    for (const auto& w : p->textList()) {
        const QRectF b = w->boundingBox();
        out.push_back({w->text().toStdString(), b.left(), b.top(), b.right(), b.bottom()});
    }
    return out;
}

QString PdfFile::text(int page) const {
    if (!doc_) return {};
    const auto p = doc_->page(page - 1);
    return p ? p->text(QRectF()) : QString();
}

// ---------------------------------------------------------------------------

namespace {
constexpr int kMargin = 10;
constexpr double kMinZoom = 0.3, kMaxZoom = 6.0;
constexpr double kDetail = 5.0; // magnifier: pixels per point
} // namespace

PdfView::PdfView(QWidget* parent) : QAbstractScrollArea(parent) {
    viewport()->setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(320, 240);
}

void PdfView::setFile(const PdfFile* file) {
    file_ = file;
    page_ = 0;
    showPage(1);
}

void PdfView::showPage(int page) {
    if (!file_ || !file_->pageCount()) return;
    page = std::clamp(page, 1, file_->pageCount());
    if (page == page_) return;
    page_ = page;
    detail_ = {};
    highlight_ = {};
    if (fit_) fitWidth();
    else setZoom(zoom_);
    verticalScrollBar()->setValue(0);
    emit pageChanged(page_);
}

void PdfView::setZoom(double zoom) {
    zoom_ = std::clamp(zoom, kMinZoom, kMaxZoom);
    if (file_) {
        const double dpr = devicePixelRatioF();
        image_ = file_->render(page_, zoom_ * dpr);
        image_.setDevicePixelRatio(dpr);
    }
    updateBars();
    viewport()->update();
}

void PdfView::zoomBy(double factor) {
    fit_ = false;
    setZoom(zoom_ * factor);
}

void PdfView::fitWidth() {
    fit_ = true;
    if (!file_) return;
    const QSizeF s = file_->pageSize(page_);
    if (s.width() > 0) setZoom((viewport()->width() - 2 * kMargin) / s.width());
}

void PdfView::setHighlight(const QRectF& rect) {
    highlight_ = rect;
    if (!rect.isEmpty()) {
        const int y = int(rect.center().y() * zoom_) - viewport()->height() / 2;
        verticalScrollBar()->setValue(y);
    }
    viewport()->update();
}

void PdfView::setMarks(std::vector<Mark> marks) {
    marks_ = std::move(marks);
    viewport()->update();
}

void PdfView::setCurve(const QPolygonF& curve) {
    curve_ = curve;
    viewport()->update();
}

void PdfView::setPicking(bool on) {
    picking_ = on;
    refreshCursor();
    viewport()->update();
}

void PdfView::refreshCursor() {
    viewport()->setCursor(picking_ ? Qt::CrossCursor : panning_ ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
}

QPointF PdfView::origin() const {
    const double w = image_.isNull() ? 0 : image_.width() / image_.devicePixelRatio();
    const double x = std::max<double>(kMargin, (viewport()->width() - w) / 2);
    return {x - horizontalScrollBar()->value(), double(kMargin - verticalScrollBar()->value())};
}

QPoint PdfView::toViewport(const QPointF& p) const { return (origin() + p * zoom_).toPoint(); }
QPointF PdfView::toPage(const QPointF& p) const { return (p - origin()) / zoom_; }

void PdfView::updateBars() {
    if (image_.isNull()) return;
    const QSize page = (QSizeF(image_.size()) / image_.devicePixelRatio()).toSize() + QSize(2 * kMargin, 2 * kMargin);
    const QSize v = viewport()->size();
    horizontalScrollBar()->setRange(0, std::max(0, page.width() - v.width()));
    verticalScrollBar()->setRange(0, std::max(0, page.height() - v.height()));
    horizontalScrollBar()->setPageStep(v.width());
    verticalScrollBar()->setPageStep(v.height());
    verticalScrollBar()->setSingleStep(40);
}

int PdfView::markAt(const QPoint& pos) const {
    int best = -1;
    int bestD = 9;
    for (std::size_t i = 0; i < marks_.size(); ++i) {
        const QPoint d = toViewport(marks_[i].pos) - pos;
        const int dist = std::max(std::abs(d.x()), std::abs(d.y()));
        if (dist < bestD) best = int(i), bestD = dist;
    }
    return best;
}

void PdfView::paintEvent(QPaintEvent*) {
    QPainter p(viewport());
    p.fillRect(viewport()->rect(), themed(0x1b202b));
    if (image_.isNull()) {
        p.setPen(themed(0x9aa4b5));
        p.drawText(viewport()->rect(), Qt::AlignCenter, tr("Abra o PDF do datasheet para começar."));
        return;
    }
    const QPointF o = origin();
    p.drawImage(o, image_);
    p.setRenderHint(QPainter::Antialiasing);
    if (!highlight_.isEmpty()) {
        const QRectF r(o + highlight_.topLeft() * zoom_, highlight_.size() * zoom_);
        p.setPen(QPen(QColor(0xf5, 0xa6, 0x23), 2));
        p.setBrush(QColor(0xf5, 0xa6, 0x23, 50));
        p.drawRoundedRect(r.adjusted(-4, -3, 4, 3), 4, 4);
    }
    const QRectF pageRect(o, QSizeF(image_.size()) / image_.devicePixelRatio());
    if (curve_.size() > 1) {
        QPainterPath path;
        path.moveTo(o + curve_.first() * zoom_);
        for (const QPointF& q : curve_) path.lineTo(o + q * zoom_);
        p.save();
        p.setClipRect(pageRect);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0x12, 0xa1, 0x50, 190), 3));
        p.drawPath(path);
        p.restore();
    }
    QFont f = font();
    f.setPixelSize(11);
    f.setBold(true);
    p.setFont(f);
    for (const Mark& m : marks_) {
        const QPointF c = o + m.pos * zoom_;
        QColor soft = m.color;
        soft.setAlpha(130);
        p.setPen(QPen(soft, 1, Qt::DashLine));
        if (m.lines & Qt::Vertical) p.drawLine(QPointF(c.x(), pageRect.top()), QPointF(c.x(), pageRect.bottom()));
        if (m.lines & Qt::Horizontal) p.drawLine(QPointF(pageRect.left(), c.y()), QPointF(pageRect.right(), c.y()));
        p.setPen(QPen(m.color, 2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(c, 5, 5);
        p.drawLine(c - QPointF(8, 0), c + QPointF(8, 0));
        p.drawLine(c - QPointF(0, 8), c + QPointF(0, 8));
        const QRectF tag(c + QPointF(8, -20), QSizeF(p.fontMetrics().horizontalAdvance(m.label) + 8, 15));
        p.setPen(Qt::NoPen);
        p.setBrush(m.color);
        p.drawRoundedRect(tag, 3, 3);
        p.setPen(Qt::white);
        p.drawText(tag, Qt::AlignCenter, m.label);
    }
    if ((picking_ || dragMark_ >= 0) && hover_) paintMagnifier(p);
}

void PdfView::paintMagnifier(QPainter& p) {
    if (!file_) return;
    const QPointF at = toPage(*hover_);
    const QSizeF page = file_->pageSize(page_);
    if (!QRectF(QPointF(), page).contains(at)) return;
    if (detail_.isNull()) detail_ = file_->render(page_, kDetail);
    constexpr double side = 130;
    const double grow = std::max(2.5, 2.5 * zoom_ / kDetail); // detail pixels -> screen
    // Away from the cursor, inside the viewport.
    QPointF corner = QPointF(*hover_) + QPointF(24, 24);
    if (corner.x() + side > viewport()->width()) corner.setX(hover_->x() - 24 - side);
    if (corner.y() + side > viewport()->height()) corner.setY(hover_->y() - 24 - side);
    const QRectF box(corner, QSizeF(side, side));
    const double span = side / grow;
    const QPointF centre = at * kDetail;
    p.fillRect(box, Qt::white);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(box, detail_, QRectF(centre - QPointF(span / 2, span / 2), QSizeF(span, span)));
    p.setPen(QPen(QColor(0xd6, 0x2d, 0x2d), 1));
    p.drawLine(QPointF(box.center().x(), box.top()), QPointF(box.center().x(), box.bottom()));
    p.drawLine(QPointF(box.left(), box.center().y()), QPointF(box.right(), box.center().y()));
    p.setPen(QPen(QColor(0x4c, 0x8d, 0xff), 2));
    p.setBrush(Qt::NoBrush);
    p.drawRect(box);
}

void PdfView::resizeEvent(QResizeEvent*) {
    if (fit_) fitWidth();
    else updateBars();
}

void PdfView::mousePressEvent(QMouseEvent* e) {
    if (image_.isNull()) return;
    const QPoint pos = e->position().toPoint();
    const int m = markAt(pos);
    if (e->button() == Qt::RightButton) {
        if (m >= 0) emit markRemoved(marks_[std::size_t(m)].id);
        return;
    }
    last_ = pos;
    if (e->button() == Qt::LeftButton && m >= 0) {
        dragMark_ = marks_[std::size_t(m)].id;
        return;
    }
    if (e->button() == Qt::LeftButton && picking_) {
        const QPointF at = toPage(e->position());
        if (file_ && QRectF(QPointF(), file_->pageSize(page_)).contains(at)) emit picked(at);
        return;
    }
    panning_ = true;
    refreshCursor();
}

void PdfView::mouseMoveEvent(QMouseEvent* e) {
    const QPoint pos = e->position().toPoint();
    hover_ = pos;
    if (dragMark_ >= 0) {
        // The first pixels are still a click, not a drag.
        if ((pos - last_).manhattanLength() > 2 || last_.isNull()) {
            last_ = {};
            emit markMoved(dragMark_, toPage(e->position()));
        }
    } else if (panning_) {
        const QPoint d = pos - last_;
        last_ = pos;
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - d.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - d.y());
    }
    viewport()->update();
}

void PdfView::mouseReleaseEvent(QMouseEvent*) {
    dragMark_ = -1;
    panning_ = false;
    refreshCursor();
    viewport()->update();
}

bool PdfView::viewportEvent(QEvent* e) {
    // The scroll area does not pass Leave on: without this the magnifier
    // would stay on the page after the mouse is gone.
    if (e->type() == QEvent::Leave) {
        hover_.reset();
        viewport()->update();
    }
    return QAbstractScrollArea::viewportEvent(e);
}

void PdfView::wheelEvent(QWheelEvent* e) {
    if (!(e->modifiers() & Qt::ControlModifier)) {
        QAbstractScrollArea::wheelEvent(e);
        return;
    }
    // Zoom around the cursor.
    const QPointF at = toPage(e->position());
    fit_ = false;
    setZoom(zoom_ * std::pow(1.0015, e->angleDelta().y()));
    const QPointF now = origin() + at * zoom_;
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() + int(std::lround(now.x() - e->position().x())));
    verticalScrollBar()->setValue(verticalScrollBar()->value() + int(std::lround(now.y() - e->position().y())));
    e->accept();
}

} // namespace simc::ui

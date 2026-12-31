// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "WaveformView.h"
#include "AnalysisPanel.h"
#include "Language.h"
#include "Theme.h"

#include "simc/core/Units.h"
#include "simc/instruments/Scope.h"

#include <QKeyEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <climits>
#include <cmath>

namespace simc::ui {

namespace {
constexpr int kDivX = 10;
constexpr int kDivY = 8;

QString fmt(double v, const QString& unit) {
    return QString::fromStdString(formatValue(v, unit.toStdString(), 4, Language::decimalPoint().toLatin1()));
}

// Linear interpolation of y at x (x sorted).
double interpolate(const QVector<double>& x, const QVector<double>& y, double at) {
    const int n = std::min<int>(x.size(), y.size());
    if (n == 0) return 0.0;
    if (at <= x.front()) return y.front();
    if (at >= x[n - 1]) return y[n - 1];
    const int k = int(std::lower_bound(x.begin(), x.begin() + n, at) - x.begin());
    const double x0 = x[k - 1], x1 = x[k];
    return x1 > x0 ? y[k - 1] + (y[k] - y[k - 1]) * (at - x0) / (x1 - x0) : y[k];
}

// A 1-2-5 step close to span / divisions.
double niceTick(double span, double divisions) {
    const double raw = span / std::max(1.0, divisions);
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    for (double m : {1.0, 2.0, 5.0, 10.0})
        if (raw <= m * mag * 1.0000001) return m * mag;
    return 10 * mag;
}
} // namespace

WaveformView::WaveformView(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setAutoFillBackground(false);
    setFocusPolicy(Qt::ClickFocus);
    placeholder_ = tr("Rode a simulação (F5) para ver as formas de onda.");
}

void WaveformView::setPlaceholder(const QString& text) {
    placeholder_ = text;
    update();
}

void WaveformView::clear() {
    x_.clear();
    traces_.clear();
    extras_.clear();
    update();
}

void WaveformView::setData(QVector<double> x, QString xUnit, QVector<Trace> traces, bool logX) {
    const QString xUnitBefore = xUnit_;
    const std::pair<double, double> spanBefore =
        x_.size() >= 2 ? std::pair<double, double>{x_.front(), x_.back()} : std::pair<double, double>{NAN, NAN};
    x_ = std::move(x);
    xUnit_ = std::move(xUnit);
    traces_ = std::move(traces);
    extras_.clear();
    logX_ = logX;
    if (x_.size() < 2) { update(); return; }

    // The plain plot keeps its zoom while the run covers the same span (the
    // user ticks another signal, or runs again after a change).
    const bool sameSpan = xUnit_ == xUnitBefore && std::fabs(x_.front() - spanBefore.first) < 1e-15 &&
                          std::fabs(x_.back() - spanBefore.second) <= 1e-9 * std::max(1.0, std::fabs(x_.back()));
    if (!zoomed_ || !sameSpan) {
        zoomed_ = false;
        zoomStack_.clear();
        xMin_ = x_.front();
        xMax_ = x_.back();
    }
    computeAxes(sameSpan);
    // Time-weighted average of each trace, for AC coupling.
    means_.clear();
    for (const auto& t : traces_) {
        double sum = 0.0;
        const int n = std::min<int>(x_.size(), t.y.size());
        for (int i = 1; i < n; ++i) sum += 0.5 * (t.y[i] + t.y[i - 1]) * (x_[i] - x_[i - 1]);
        means_ << (n > 1 && x_[n - 1] > x_[0] ? sum / (x_[n - 1] - x_[0]) : 0.0);
    }
    if (levels_.trace >= traces_.size()) levels_.on = false;
    if (traceA_ >= traces_.size()) traceA_ = traces_.isEmpty() ? -1 : 0;
    if (traceB_ >= traces_.size()) traceB_ = traces_.isEmpty() ? -1 : 0;
    if (cursorA_ && (*cursorA_ < x_.front() || *cursorA_ > x_.back())) cursorA_.reset();
    if (cursorB_ && (*cursorB_ < x_.front() || *cursorB_ > x_.back())) cursorB_.reset();
    updateWindow();
    update();
}

void WaveformView::setScope(const ScopeSettings& s) {
    scope_ = s;
    updateWindow();
    update();
}

void WaveformView::setCursors(std::optional<double> a, std::optional<double> b) {
    cursorA_ = a;
    cursorB_ = b;
    update();
    emit cursorsChanged();
}

double WaveformView::coupledOffset(int trace) const {
    if (trace < 0 || trace >= scope_.channels.size() || !scope_.channels[trace].ac || trace >= means_.size()) return 0.0;
    return means_[trace];
}

void WaveformView::updateWindow() {
    screenStart_.reset();
    if (x_.size() < 2) return;
    if (!scope_.enabled) {
        // Plain plot: the whole run, or the zoomed part.
        if (!zoomed_) {
            xMin_ = x_.front();
            xMax_ = x_.back();
        }
        return;
    }
    const double span = scope_.timePerDiv * instruments::kScopeDivsX;
    std::optional<double> start = x_.front();
    const int src = scope_.triggerSource;
    if (src >= 0 && src < traces_.size()) {
        const double off = coupledOffset(src);
        std::vector<double> t(x_.begin(), x_.end()), y;
        y.reserve(traces_[src].y.size());
        for (double v : traces_[src].y) y.push_back(v - off);
        if (y.size() == t.size())
            start = instruments::triggerStart(t, y, scope_.triggerLevel, scope_.triggerRising,
                                              scope_.single ? instruments::TriggerMode::Single
                                                            : instruments::TriggerMode::Auto,
                                              span);
    }
    screenStart_ = start;
    if (start) {
        xMin_ = *start + scope_.delay;
        xMax_ = xMin_ + span;
    }
}

QRectF WaveformView::plotRect() const {
    if (scope_.enabled) return QRectF(rect()).adjusted(40, 10, -26, -28);
    // Like LTspice: trace names above, left axis (and a right one for a
    // second unit), time axis below.
    return QRectF(rect()).adjusted(64, 24, axes_.size() > 1 ? -64 : -16, -26);
}

double WaveformView::pixelToX(double px, const QRectF& r) const {
    const double t = (px - r.left()) / r.width();
    return (logX_ && xMin_ > 0) ? xMin_ * std::pow(xMax_ / xMin_, t) : xMin_ + t * (xMax_ - xMin_);
}

double WaveformView::xToPixel(double x, const QRectF& r) const {
    double t;
    if (logX_ && xMin_ > 0) t = std::log(x / xMin_) / std::log(xMax_ / xMin_);
    else t = (x - xMin_) / (xMax_ - xMin_);
    return r.left() + t * r.width();
}

void WaveformView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), themed(0x0b0f17));
    const QRectF r = plotRect();

    if (x_.size() < 2 || traces_.isEmpty()) {
        p.setPen(themed(0x9aa4b5));
        p.drawText(r, Qt::AlignCenter, placeholder_);
        return;
    }
    if (!scope_.enabled) {
        paintPlot(p, r);
        return;
    }
    // Graticule.
    p.setPen(QPen(themed(0x262d3a), 1));
    for (int i = 0; i <= kDivX; ++i) {
        const double x = r.left() + r.width() * i / kDivX;
        p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    }
    for (int i = 0; i <= kDivY; ++i) {
        const double y = r.top() + r.height() * i / kDivY;
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    }
    p.setPen(themed(0x9aa4b5));
    paintScope(p, r);
}

void WaveformView::paintScope(QPainter& p, const QRectF& r) {
    const double divW = r.width() / instruments::kScopeDivsX;
    const double divH = r.height() / instruments::kScopeDivsY;
    const QPointF centre = r.center();
    // Centre axes, bold and thick: the reference everybody reads from. Small
    // ticks every 1/5 division, longer ones on each division.
    p.setPen(QPen(themed(0x9aa6ba), 2.5));
    p.drawLine(QPointF(r.left(), centre.y()), QPointF(r.right(), centre.y()));
    p.drawLine(QPointF(centre.x(), r.top()), QPointF(centre.x(), r.bottom()));
    p.setPen(QPen(themed(0x9aa6ba), 1.5));
    for (int i = 0; i <= instruments::kScopeDivsX * 5; ++i) {
        const double x = r.left() + i * divW / 5;
        const double h = i % 5 == 0 ? 7 : 4;
        p.drawLine(QPointF(x, centre.y() - h), QPointF(x, centre.y() + h));
    }
    for (int i = 0; i <= instruments::kScopeDivsY * 5; ++i) {
        const double y = r.top() + i * divH / 5;
        const double w = i % 5 == 0 ? 7 : 4;
        p.drawLine(QPointF(centre.x() - w, y), QPointF(centre.x() + w, y));
    }
    // Frame of the screen, also thick.
    p.setPen(QPen(themed(0x5a667a), 2));
    p.drawRect(r);

    auto channel = [&](int i) {
        return i < scope_.channels.size() ? scope_.channels[i] : ScopeChannel{};
    };
    auto yPixel = [&](int i, double v) {
        const ScopeChannel c = channel(i);
        return centre.y() - ((v - coupledOffset(i)) / c.perDiv + c.position) * divH;
    };
    const QFontMetrics fm = p.fontMetrics();

    // Bottom line: scales and trigger.
    QStringList parts;
    for (int i = 0; i < traces_.size(); ++i)
        parts << QStringLiteral("%1 %2/div%3")
                     .arg(traces_[i].name.section(' ', 0, 0), fmt(channel(i).perDiv, traces_[i].unit),
                          channel(i).ac ? QStringLiteral(" AC") : QString());
    parts << QStringLiteral("%1/div").arg(fmt(scope_.timePerDiv, QStringLiteral("s")));
    const int src = scope_.triggerSource;
    if (src >= 0 && src < traces_.size())
        parts << tr("T: %1 %2 %3")
                     .arg(traces_[src].name.section(' ', 0, 0),
                          scope_.triggerRising ? QStringLiteral("\u2191") : QStringLiteral("\u2193"),
                          fmt(scope_.triggerLevel, traces_[src].unit));
    else parts << tr("T: livre");
    double bx = r.left();
    for (int i = 0; i < parts.size(); ++i) {
        p.setPen(i < traces_.size() ? traces_[i].color : themed(0xcfd6e4));
        p.drawText(QPointF(bx, height() - 8), parts[i]);
        bx += fm.horizontalAdvance(parts[i]) + 18;
    }

    if (!screenStart_) {
        p.setPen(themed(0xe0b050));
        p.drawText(r, Qt::AlignCenter,
                   tr("Único: esperando o disparo.\nO sinal nunca passou pelo nível do disparo; mude o nível ou use Auto."));
        return;
    }

    // Ground markers ("1▸") at the left and the trigger level ("◂T") at the right.
    // Channels with the same zero share one marker ("1·2▸").
    QVector<bool> drawn(traces_.size(), false);
    for (int i = 0; i < traces_.size(); ++i) {
        if (drawn[i]) continue;
        QStringList ids;
        for (int j = i; j < traces_.size(); ++j)
            if (!drawn[j] && std::fabs(channel(j).position - channel(i).position) < 1e-9) {
                ids << QString::number(j + 1);
                drawn[j] = true;
            }
        const double y = std::clamp(centre.y() - channel(i).position * divH, r.top(), r.bottom());
        p.setPen(traces_[i].color);
        p.drawText(QRectF(0, y - 8, r.left() - 1, 16), Qt::AlignRight | Qt::AlignVCenter,
                   ids.join(QStringLiteral("\u00B7")) + QStringLiteral("\u25B8"));
    }
    if (src >= 0 && src < traces_.size()) {
        const double y = std::clamp(yPixel(src, scope_.triggerLevel + coupledOffset(src)), r.top(), r.bottom());
        p.setPen(traces_[src].color);
        p.drawText(QRectF(r.right() + 2, y - 8, 24, 16), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("\u25C2T"));
        const double tx = r.left() + instruments::kScopePretriggerDivs * divW;
        QPolygonF mark{QPointF(tx - 5, r.top()), QPointF(tx + 5, r.top()), QPointF(tx, r.top() + 7)};
        p.setBrush(traces_[src].color);
        p.drawPolygon(mark);
        p.setBrush(Qt::NoBrush);
    }

    // Traces: only the samples on the screen (plus one each side).
    p.setClipRect(r);
    const int n = int(x_.size());
    int first = int(std::lower_bound(x_.begin(), x_.end(), xMin_) - x_.begin());
    int last = int(std::upper_bound(x_.begin(), x_.end(), xMax_) - x_.begin());
    first = std::max(0, first - 1);
    last = std::min(n - 1, last);
    // Monte Carlo runs first (faded, behind), then the channels.
    for (int k = -int(extras_.size()); k < int(traces_.size()); ++k) {
        const bool extra = k < 0;
        const ExtraTrace* ex = extra ? &extras_[k + extras_.size()] : nullptr;
        if (extra && (ex->parent < 0 || ex->parent >= traces_.size())) continue;
        const int ti = extra ? ex->parent : k;
        const Trace t = extra ? Trace{QString(), traces_[ti].unit, traces_[ti].color, ex->y} : traces_[ti];
        // AC coupling: the run is shifted by its own average, like the channel.
        double shift = 0;
        if (extra && !t.y.isEmpty() && ti < scope_.channels.size() && scope_.channels[ti].ac) {
            double sumT = 0, sumR = 0;
            for (double v : t.y) sumR += v;
            for (double v : traces_[ti].y) sumT += v;
            shift = sumR / t.y.size() - (traces_[ti].y.isEmpty() ? 0 : sumT / traces_[ti].y.size());
        }
        QPainterPath path;
        bool started = false;
        int column = INT_MIN;
        double lo = 0, hi = 0;
        const bool dense = (last - first) > 4 * r.width();
        auto flush = [&] {
            if (column == INT_MIN) return;
            const QPointF a(column, yPixel(ti, lo - shift)), b(column, yPixel(ti, hi - shift));
            started ? path.lineTo(a) : path.moveTo(a);
            path.lineTo(b);
            started = true;
        };
        for (int i = first; i <= last && i < t.y.size(); ++i) {
            if (dense) {
                const int c = int(xToPixel(x_[i], r));
                if (c != column) { flush(); column = c; lo = hi = t.y[i]; }
                else { lo = std::min(lo, t.y[i]); hi = std::max(hi, t.y[i]); }
            } else {
                const QPointF pt(xToPixel(x_[i], r), yPixel(ti, t.y[i] - shift));
                started ? path.lineTo(pt) : path.moveTo(pt);
                started = true;
            }
        }
        if (dense) flush();
        QColor color = t.color;
        if (extra) color.setAlpha(80);
        p.setPen(QPen(color, extra ? 1.0 : 1.8));
        p.drawPath(path);
    }
    p.setClipping(false);

    // Cursors: fixed A and B, or the mouse when none is fixed.
    auto cursorLine = [&](double x, const QColor& c) {
        const double px = xToPixel(x, r);
        if (px < r.left() || px > r.right()) return;
        p.setPen(QPen(c, 1, Qt::DashLine));
        p.drawLine(QPointF(px, r.top()), QPointF(px, r.bottom()));
        for (int i = 0; i < traces_.size(); ++i) {
            const double y = yPixel(i, interpolate(x_, traces_[i].y, x));
            if (y < r.top() || y > r.bottom()) continue;
            p.setBrush(traces_[i].color);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(px, y), 3.5, 3.5);
            p.setBrush(Qt::NoBrush);
        }
    };
    paintLevelLines(p, r);
    std::optional<double> a = cursorA_;
    if (!a && cursorPx_ >= r.left() && cursorPx_ <= r.right() && drag_ == Drag::None) a = pixelToX(cursorPx_, r);
    QStringList lines;
    QVector<QColor> colors;
    if (a) {
        cursorLine(*a, themed(0xcfd6e4));
        if (cursorB_) cursorLine(*cursorB_, themed(0xf5a524));
        lines << QStringLiteral("%1t = %2").arg(cursorA_ ? QStringLiteral("A: ") : QString(), fmt(*a, QStringLiteral("s")));
        colors << themed(0xe6eaf2);
        for (const auto& t : traces_) {
            lines << QStringLiteral("%1 = %2").arg(t.name.section(' ', 0, 0), fmt(interpolate(x_, t.y, *a), t.unit));
            colors << t.color;
        }
        if (cursorB_ && cursorA_) {
            const double dt = *cursorB_ - *cursorA_;
            lines << QStringLiteral("B: t = %1").arg(fmt(*cursorB_, QStringLiteral("s")));
            colors << themed(0xf5a524);
            lines << QStringLiteral("\u0394t = %1").arg(fmt(dt, QStringLiteral("s")));
            colors << themed(0xf5a524);
            if (std::fabs(dt) > 0) {
                lines << QStringLiteral("1/\u0394t = %1").arg(fmt(1.0 / std::fabs(dt), QStringLiteral("Hz")));
                colors << themed(0xf5a524);
            }
            for (const auto& t : traces_) {
                lines << QStringLiteral("\u0394%1 = %2").arg(t.name.section(' ', 0, 0),
                                                           fmt(interpolate(x_, t.y, *cursorB_) - interpolate(x_, t.y, *a), t.unit));
                colors << t.color;
            }
        }
    }
    if (levels_.on && levels_.trace < traces_.size()) {
        const auto& t = traces_[levels_.trace];
        const QString ch = t.name.section(' ', 0, 0);
        lines << QStringLiteral("Y1 (%1) = %2").arg(ch, fmt(levels_.y1, t.unit))
              << QStringLiteral("Y2 (%1) = %2").arg(ch, fmt(levels_.y2, t.unit))
              << QStringLiteral("\u0394Y = %1").arg(fmt(levels_.y2 - levels_.y1, t.unit));
        colors << t.color << t.color << t.color;
    }
    if (!lines.isEmpty()) drawReadout(p, r, a ? xToPixel(*a, r) : r.left(), lines, colors);
}

void WaveformView::drawReadout(QPainter& p, const QRectF& r, double anchorPx, const QStringList& lines,
                               const QVector<QColor>& colors) {
    const QFontMetrics fm = p.fontMetrics();
    int w = 0;
    for (const auto& l : lines) w = std::max(w, fm.horizontalAdvance(l));
    QRectF box(anchorPx + 8, r.top() + 8, w + 16, fm.height() * lines.size() + 10);
    if (box.right() > r.right()) box.moveRight(anchorPx - 8);
    if (box.left() < r.left()) box.moveLeft(r.left() + 4);
    p.fillRect(box, themed(0x111621, 235));
    p.setPen(themed(0x3a4455));
    p.drawRect(box);
    for (int i = 0; i < lines.size(); ++i) {
        p.setPen(colors.value(i, themed(0xe6eaf2)));
        p.drawText(QPointF(box.left() + 8, box.top() + 5 + fm.ascent() + i * fm.height()), lines[i]);
    }
}

double WaveformView::traceToPixelY(int trace, double v, const QRectF& r) const {
    if (scope_.enabled) {
        const ScopeChannel c = trace < scope_.channels.size() ? scope_.channels[trace] : ScopeChannel{};
        const double divH = r.height() / instruments::kScopeDivsY;
        return r.center().y() - ((v - coupledOffset(trace)) / c.perDiv + c.position) * divH;
    }
    const int ax = axisOf(trace);
    if (ax < 0) return r.center().y();
    const Axis& a = axes_[ax];
    return r.bottom() - (v - a.min) / (a.max - a.min) * r.height();
}

double WaveformView::pixelToTraceY(int trace, double py, const QRectF& r) const {
    if (scope_.enabled) {
        const ScopeChannel c = trace < scope_.channels.size() ? scope_.channels[trace] : ScopeChannel{};
        const double divH = r.height() / instruments::kScopeDivsY;
        return ((r.center().y() - py) / divH - c.position) * c.perDiv + coupledOffset(trace);
    }
    const int ax = axisOf(trace);
    if (ax < 0) return 0.0;
    const Axis& a = axes_[ax];
    return a.min + (r.bottom() - py) / r.height() * (a.max - a.min);
}

int WaveformView::nearestTrace(double x, double py, const QRectF& r) const {
    int best = 0;
    double bestDist = INFINITY;
    for (int i = 0; i < traces_.size(); ++i) {
        const double d = std::fabs(traceToPixelY(i, interpolate(x_, traces_[i].y, x), r) - py);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

void WaveformView::setTimeCursors(bool on) {
    if (on && x_.size() >= 2) {
        const QRectF r = plotRect();
        cursorA_ = std::clamp(pixelToX(r.left() + 0.3 * r.width(), r), x_.front(), x_.back());
        cursorB_ = std::clamp(pixelToX(r.left() + 0.7 * r.width(), r), x_.front(), x_.back());
    } else {
        cursorA_.reset();
        cursorB_.reset();
    }
    update();
    emit cursorsChanged();
}

void WaveformView::setCursorTraces(int a, int b) {
    traceA_ = std::max(-1, a);
    traceB_ = std::max(-1, b);
    update();
    emit cursorsChanged();
}

std::optional<double> WaveformView::cursorValue(int which) const {
    if (!cursorX(which)) return std::nullopt;
    return cursorY(which);
}

double WaveformView::cursorY(int which) const {
    const int t = which == 0 ? traceA_ : traceB_;
    const auto x = cursorX(which);
    if (t >= 0 && t < traces_.size() && x) return interpolate(x_, traces_[t].y, *x);
    return freeY_[which].value_or(0.0);
}

int WaveformView::cursorAxis(int which) const {
    const int t = which == 0 ? traceA_ : traceB_;
    if (t >= 0 && t < traces_.size()) return axisOf(t);
    return freeAxis_[which];
}

void WaveformView::setCursorLevel(int which, double y, int axis) {
    (which == 0 ? traceA_ : traceB_) = -1;
    freeY_[which] = y;
    freeAxis_[which] = std::clamp(axis, 0, std::max(0, int(axes_.size()) - 1));
    update();
    emit cursorsChanged();
}

void WaveformView::setLevelCursors(bool on, int trace) {
    levels_.on = on;
    levels_.trace = std::clamp(trace, 0, std::max(0, int(traces_.size()) - 1));
    if (on) {
        const QRectF r = plotRect();
        levels_.y1 = pixelToTraceY(levels_.trace, r.top() + 0.3 * r.height(), r);
        levels_.y2 = pixelToTraceY(levels_.trace, r.top() + 0.7 * r.height(), r);
    }
    update();
    emit cursorsChanged();
}

void WaveformView::setLevelValues(double y1, double y2) {
    levels_.y1 = y1;
    levels_.y2 = y2;
    update();
    emit cursorsChanged();
}

void WaveformView::paintLevelLines(QPainter& p, const QRectF& r) {
    if (!levels_.on || levels_.trace >= traces_.size()) return;
    const QColor c = traces_[levels_.trace].color;
    const double ys[] = {levels_.y1, levels_.y2};
    for (int k = 0; k < 2; ++k) {
        const double y = traceToPixelY(levels_.trace, ys[k], r);
        if (y < r.top() || y > r.bottom()) continue;
        p.setPen(QPen(c, 1, k == 0 ? Qt::DashLine : Qt::DashDotLine));
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.drawText(QRectF(r.right() - 26, y - 15, 24, 14), Qt::AlignRight | Qt::AlignVCenter,
                   k == 0 ? QStringLiteral("Y1") : QStringLiteral("Y2"));
    }
}

WaveformView::Drag WaveformView::grab(QPointF pos, const QRectF& r) const {
    constexpr double kNear = 6.0;
    if (cursorB_ && std::fabs(xToPixel(*cursorB_, r) - pos.x()) < kNear) return Drag::B;
    if (cursorA_ && std::fabs(xToPixel(*cursorA_, r) - pos.x()) < kNear) return Drag::A;
    if (levels_.on && levels_.trace < traces_.size()) {
        if (std::fabs(traceToPixelY(levels_.trace, levels_.y1, r) - pos.y()) < kNear) return Drag::Y1;
        if (std::fabs(traceToPixelY(levels_.trace, levels_.y2, r) - pos.y()) < kNear) return Drag::Y2;
    }
    return Drag::None;
}

void WaveformView::mousePressEvent(QMouseEvent* e) {
    if (!scope_.enabled) {
        plotPress(e);
        return;
    }
    if (x_.size() < 2 || traces_.isEmpty() || (scope_.enabled && !screenStart_)) return;
    const QRectF r = plotRect();
    const QPointF pos = e->position();
    if (pos.x() < r.left() - 6 || pos.x() > r.right() + 6) return;
    // Grab a line that is already there and drag it.
    if (e->button() == Qt::LeftButton && !(e->modifiers() & Qt::ShiftModifier)) {
        drag_ = grab(pos, r);
        if (drag_ != Drag::None) return;
    }
    const double x = std::clamp(pixelToX(std::clamp(pos.x(), r.left(), r.right()), r), x_.front(), x_.back());
    const int trace = nearestTrace(x, pos.y(), r);
    // Left button on the screen: a click puts cursor A there, a drag moves
    // the picture (like turning the position knobs). Middle button: drag.
    if ((e->button() == Qt::LeftButton && !(e->modifiers() & Qt::ShiftModifier)) || e->button() == Qt::MiddleButton) {
        scopePressing_ = true;
        scopePanning_ = e->button() == Qt::MiddleButton;
        scopePanChannel_ = trace;
        scopeLast_ = pos;
        if (scopePanning_) setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (e->button() == Qt::RightButton || (e->modifiers() & Qt::ShiftModifier)) {
        if (!cursorA_) {
            cursorA_ = x;
            traceA_ = trace;
        } else {
            cursorB_ = x;
            traceB_ = trace;
            drag_ = Drag::B;
        }
    } else if (e->button() == Qt::LeftButton) {
        cursorA_ = x;
        traceA_ = trace;
        drag_ = Drag::A; // keep the button down to slide it
    }
    update();
    emit cursorsChanged();
}

void WaveformView::mouseReleaseEvent(QMouseEvent* e) {
    drag_ = Drag::None;
    if (!scope_.enabled) {
        plotRelease(e);
        return;
    }
    if (!scopePressing_) return;
    const bool panned = scopePanning_;
    scopePressing_ = scopePanning_ = false;
    setCursor(Qt::CrossCursor);
    if (panned || x_.size() < 2) return;
    // A plain click: cursor A at that instant.
    const QRectF r = plotRect();
    cursorA_ = std::clamp(pixelToX(std::clamp(e->position().x(), r.left(), r.right()), r), x_.front(), x_.back());
    traceA_ = scopePanChannel_;
    update();
    emit cursorsChanged();
}

void WaveformView::scopePan(QPointF d, bool allChannels) {
    const QRectF r = plotRect();
    const double divW = r.width() / instruments::kScopeDivsX, divH = r.height() / instruments::kScopeDivsY;
    // Dragging right shows earlier times, like turning the horizontal
    // position knob; dragging up lifts the channel.
    scope_.delay -= d.x() / divW * scope_.timePerDiv;
    for (int i = 0; i < scope_.channels.size(); ++i)
        if (allChannels || i == scopePanChannel_)
            scope_.channels[i].position = std::clamp(scope_.channels[i].position - d.y() / divH, -4.0, 4.0);
    updateWindow();
    update();
    emit scopeEdited();
}

void WaveformView::mouseDoubleClickEvent(QMouseEvent*) {
    drag_ = Drag::None;
    if (!cursorA_ && !cursorB_) return;
    cursorA_.reset();
    cursorB_.reset();
    update();
    emit cursorsChanged();
}

void WaveformView::mouseMoveEvent(QMouseEvent* e) {
    cursorPx_ = static_cast<int>(e->position().x());
    mousePos_ = e->position();
    if (!scope_.enabled) {
        plotMove(e);
        return;
    }
    const QRectF r = plotRect();
    if (scopePressing_) {
        const QPointF d = e->position() - scopeLast_;
        if (!scopePanning_ && d.manhattanLength() > 5) {
            scopePanning_ = true;
            setCursor(Qt::ClosedHandCursor);
        }
        if (scopePanning_) {
            scopeLast_ = e->position();
            scopePan(d, e->modifiers() & Qt::ControlModifier);
        }
        return;
    }
    if (drag_ != Drag::None && x_.size() >= 2) {
        const QPointF pos = e->position();
        const double x = std::clamp(pixelToX(std::clamp(pos.x(), r.left(), r.right()), r), x_.front(), x_.back());
        const double py = std::clamp(pos.y(), r.top(), r.bottom());
        switch (drag_) {
        case Drag::A: cursorA_ = x; break;
        case Drag::B: cursorB_ = x; break;
        case Drag::Y1: levels_.y1 = pixelToTraceY(levels_.trace, py, r); break;
        case Drag::Y2: levels_.y2 = pixelToTraceY(levels_.trace, py, r); break;
        case Drag::None: break;
        }
        update();
        emit cursorsChanged();
        return;
    }
    // Over a line, the mouse shows that it can be dragged.
    const Drag over = x_.size() >= 2 ? grab(e->position(), r) : Drag::None;
    setCursor(over == Drag::A || over == Drag::B ? Qt::SizeHorCursor
              : over == Drag::None               ? Qt::CrossCursor
                                                 : Qt::SizeVerCursor);
    update();
}

void WaveformView::leaveEvent(QEvent*) {
    cursorPx_ = -1;
    mousePos_ = {-1, -1};
    update();
}

// --- plain plot (SPICE mode, AC and DC sweep), in the manner of LTspice ----

int WaveformView::axisOf(int trace) const {
    if (trace < 0 || trace >= traces_.size()) return axes_.isEmpty() ? -1 : 0;
    for (int i = 0; i < axes_.size(); ++i)
        if (axes_[i].unit == traces_[trace].unit) return i;
    return axes_.isEmpty() ? -1 : int(axes_.size()) - 1;
}

void WaveformView::setExtraTraces(QVector<ExtraTrace> extras) {
    extras_ = std::move(extras);
    autoscaleAxes();
    update();
}

void WaveformView::computeAxes(bool keepManual) {
    QVector<Axis> old = axes_;
    axes_.clear();
    for (const auto& t : traces_) {
        bool known = false;
        for (const auto& a : axes_) known |= a.unit == t.unit;
        if (!known && axes_.size() < 2) axes_.push_back(Axis{t.unit});
    }
    if (keepManual)
        for (auto& a : axes_)
            for (const auto& o : old)
                if (o.unit == a.unit && o.manual) a = o;
    autoscaleAxes();
}

void WaveformView::autoscaleAxes() {
    // Each automatic axis fits the traces in the visible x range, on 1-2-5
    // ticks, like LTspice.
    for (int ax = 0; ax < axes_.size(); ++ax) {
        Axis& a = axes_[ax];
        if (a.manual) continue;
        double lo = INFINITY, hi = -INFINITY;
        for (int t = 0; t < traces_.size() + extras_.size(); ++t) {
            const bool extra = t >= traces_.size();
            const int owner = extra ? extras_[t - traces_.size()].parent : t;
            if (axisOf(owner) != ax) continue;
            const auto& y = extra ? extras_[t - traces_.size()].y : traces_[t].y;
            const int n = std::min<int>(x_.size(), y.size());
            for (int i = 0; i < n; ++i) {
                const bool inside = x_[i] >= xMin_ && x_[i] <= xMax_;
                const bool edge = (i + 1 < n && x_[i] < xMin_ && x_[i + 1] > xMin_) ||
                                  (i > 0 && x_[i] > xMax_ && x_[i - 1] < xMax_);
                if ((inside || edge) && std::isfinite(y[i])) {
                    lo = std::min(lo, y[i]);
                    hi = std::max(hi, y[i]);
                }
            }
        }
        if (!std::isfinite(lo)) lo = 0, hi = 1;
        if (hi - lo < 1e-12 * std::max(1.0, std::fabs(hi))) {
            const double pad = std::max(std::fabs(hi) * 0.1, 1e-12);
            lo -= pad;
            hi += pad;
        }
        const double step = niceTick((hi - lo) * 1.05, 8);
        a.min = std::floor(lo / step) * step;
        a.max = std::ceil(hi / step) * step;
        if (a.max - a.min < step) a.max = a.min + step;
    }
}

void WaveformView::pushView() {
    zoomStack_.push_back(View{xMin_, xMax_, axes_});
    if (zoomStack_.size() > 50) zoomStack_.removeFirst();
}

void WaveformView::zoomTo(double x0, double x1, std::optional<QVector<std::pair<double, double>>> y) {
    if (x_.size() < 2) return;
    if (x0 > x1) std::swap(x0, x1);
    x0 = std::max(x0, x_.front());
    x1 = std::min(x1, x_.back());
    if (!(x1 > x0)) return;
    pushView();
    xMin_ = x0;
    xMax_ = x1;
    zoomed_ = true;
    if (y)
        for (int i = 0; i < y->size() && i < axes_.size(); ++i) {
            auto [lo, hi] = (*y)[i];
            if (lo > hi) std::swap(lo, hi);
            if (hi > lo) {
                axes_[i].min = lo;
                axes_[i].max = hi;
                axes_[i].manual = true;
            }
        }
    autoscaleAxes();
    update();
}

void WaveformView::zoomFull() {
    if (x_.size() < 2) return;
    if (zoomed_) pushView();
    zoomed_ = false;
    xMin_ = x_.front();
    xMax_ = x_.back();
    for (auto& a : axes_) a.manual = false;
    autoscaleAxes();
    update();
}

bool WaveformView::zoomBack() {
    if (zoomStack_.isEmpty()) return false;
    const View v = zoomStack_.takeLast();
    xMin_ = v.x0;
    xMax_ = v.x1;
    for (auto& a : axes_)
        for (const auto& o : v.axes)
            if (o.unit == a.unit) a = o;
    zoomed_ = x_.size() >= 2 && (xMin_ > x_.front() || xMax_ < x_.back());
    autoscaleAxes();
    update();
    return true;
}

void WaveformView::setAxisRange(int axis, double min, double max) {
    if (min > max) std::swap(min, max);
    if (!(max > min)) return;
    pushView();
    if (axis < 0) {
        xMin_ = std::max(min, x_.isEmpty() ? min : x_.front());
        xMax_ = std::min(max, x_.isEmpty() ? max : x_.back());
        zoomed_ = true;
        autoscaleAxes();
    } else if (axis < axes_.size()) {
        axes_[axis].min = min;
        axes_[axis].max = max;
        axes_[axis].manual = true;
    }
    update();
}

void WaveformView::setGridVisible(bool on) {
    grid_ = on;
    update();
}

void WaveformView::paintPlot(QPainter& p, const QRectF& r) {
    const QFontMetrics fm = p.fontMetrics();
    const QColor gridColor = themed(0x262d3a), text = themed(0x9aa4b5);
    p.setPen(QPen(themed(0x3a4455), 1));
    p.drawRect(r);

    // x ticks.
    QVector<std::pair<double, bool>> xt; // value, labelled
    if (logX_ && xMin_ > 0) {
        for (double d = std::pow(10.0, std::floor(std::log10(xMin_))); d <= xMax_ * 1.0001; d *= 10)
            for (int m = 1; m <= 9; ++m) {
                const double v = d * m;
                if (v >= xMin_ * 0.9999 && v <= xMax_ * 1.0001) xt.push_back({v, m == 1});
            }
    } else {
        const double step = niceTick(xMax_ - xMin_, std::max(2.0, r.width() / 90));
        for (double v = std::ceil(xMin_ / step - 1e-9) * step; v <= xMax_ + step * 1e-9; v += step)
            xt.push_back({std::fabs(v) < step * 1e-9 ? 0.0 : v, true});
    }
    for (const auto& [v, major] : xt) {
        const double x = xToPixel(v, r);
        if (grid_) {
            p.setPen(QPen(major ? gridColor : themed(0x1c222c), 1));
            p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
        }
        if (!major) continue;
        p.setPen(text);
        QRectF box(x - 45, r.bottom() + 4, 90, 16);
        int align = Qt::AlignCenter;
        if (box.right() > width()) {
            box.moveRight(width() - 2);
            align = Qt::AlignRight | Qt::AlignVCenter;
        }
        p.drawText(box, align, fmt(v, xUnit_));
    }
    // y ticks for each axis: the left one draws the grid.
    for (int ax = 0; ax < axes_.size(); ++ax) {
        const Axis& a = axes_[ax];
        const double step = niceTick(a.max - a.min, std::max(2.0, r.height() / 45));
        for (double v = std::ceil(a.min / step - 1e-9) * step; v <= a.max + step * 1e-9; v += step) {
            const double vv = std::fabs(v) < step * 1e-9 ? 0.0 : v;
            const double y = r.bottom() - (vv - a.min) / (a.max - a.min) * r.height();
            if (ax == 0 && grid_) {
                p.setPen(QPen(gridColor, 1));
                p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            }
            p.setPen(text);
            if (ax == 0)
                p.drawText(QRectF(0, y - 8, r.left() - 6, 16), Qt::AlignRight | Qt::AlignVCenter, fmt(vv, a.unit));
            else
                p.drawText(QRectF(r.right() + 6, y - 8, width() - r.right() - 6, 16), Qt::AlignLeft | Qt::AlignVCenter,
                           fmt(vv, a.unit));
        }
    }

    // Traces.
    p.setClipRect(r.adjusted(-1, -1, 1, 1));
    // Monte Carlo runs first (behind), then the traces themselves.
    for (int k = -int(extras_.size()); k < int(traces_.size()); ++k) {
        const bool extra = k < 0;
        const ExtraTrace* ex = extra ? &extras_[k + extras_.size()] : nullptr;
        if (extra && (ex->parent < 0 || ex->parent >= traces_.size())) continue;
        const int ti = extra ? ex->parent : k;
        const Trace t = extra ? Trace{QString(), traces_[ti].unit, traces_[ti].color, ex->y} : traces_[ti];
        QPainterPath path;
        const int n = std::min<int>(x_.size(), t.y.size());
        int first = int(std::lower_bound(x_.begin(), x_.begin() + n, xMin_) - x_.begin());
        int last = int(std::upper_bound(x_.begin(), x_.begin() + n, xMax_) - x_.begin());
        first = std::max(0, first - 1);
        last = std::min(n - 1, last);
        const bool dense = (last - first) > 4 * r.width();
        bool started = false;
        int column = INT_MIN;
        double lo = 0, hi = 0;
        auto flush = [&] {
            if (column == INT_MIN) return;
            const QPointF a(column, traceToPixelY(ti, lo, r)), b(column, traceToPixelY(ti, hi, r));
            started ? path.lineTo(a) : path.moveTo(a);
            path.lineTo(b);
            started = true;
        };
        for (int i = first; i <= last; ++i) {
            if (dense) {
                const int c = int(xToPixel(x_[i], r));
                if (c != column) {
                    flush();
                    column = c;
                    lo = hi = t.y[i];
                } else {
                    lo = std::min(lo, t.y[i]);
                    hi = std::max(hi, t.y[i]);
                }
            } else {
                const QPointF pt(xToPixel(x_[i], r), traceToPixelY(ti, t.y[i], r));
                started ? path.lineTo(pt) : path.moveTo(pt);
                started = true;
            }
        }
        if (dense) flush();
        QColor color = t.color;
        if (extra) color.setAlpha(80);
        p.setPen(QPen(color, extra ? 1.0 : 1.6));
        p.drawPath(path);
    }
    p.setClipping(false);

    // Trace names above the plot, like LTspice: click one to put cursor 1 on
    // it, right click for cursor 2.
    labelRects_.clear();
    double lx = r.left();
    for (int ti = 0; ti < traces_.size(); ++ti) {
        const QString name = traces_[ti].name;
        const int w = fm.horizontalAdvance(name);
        const QRectF box(lx, 3, w + 6, 18);
        labelRects_ << box;
        const bool c1 = cursorA_ && traceA_ == ti, c2 = cursorB_ && traceB_ == ti;
        if (c1 || c2) {
            p.setPen(QPen(c1 ? themed(0xe6eaf2) : themed(0xf5a524), 1));
            p.drawRect(box.adjusted(-2, 0, 2, 0));
        }
        p.setPen(traces_[ti].color);
        p.drawText(box, Qt::AlignCenter, name);
        lx += w + 22;
    }

    // Box being drawn for a zoom.
    if (boxing_) {
        p.setPen(QPen(themed(0xcfd6e4), 1, Qt::DashLine));
        p.setBrush(themed(0x5b8def, 30));
        p.drawRect(QRectF(pressPos_, boxEnd_).normalized());
        p.setBrush(Qt::NoBrush);
    }

    paintPlotCursors(p, r);

    // Mouse position, like the LTspice status line.
    if (r.contains(mousePos_) && !axes_.isEmpty()) {
        QString pos = QStringLiteral("x = %1").arg(fmt(pixelToX(mousePos_.x(), r), xUnit_));
        for (int ax = 0; ax < axes_.size(); ++ax) {
            const Axis& a = axes_[ax];
            pos += QStringLiteral("   y = %1").arg(fmt(a.min + (r.bottom() - mousePos_.y()) / r.height() * (a.max - a.min), a.unit));
        }
        p.setPen(themed(0x6a7485));
        const int w = fm.horizontalAdvance(pos) + 10;
        const QRectF box(r.right() - w - 2, r.bottom() - fm.height() - 4, w, fm.height() + 2);
        p.fillRect(box, themed(0x0b0f17, 200));
        p.drawText(box, Qt::AlignCenter, pos);
    } else if (!cursorA_ && !cursorB_) {
        p.setPen(themed(0x6a7485));
        const QString help = tr("Clique no nome da curva: cursor 1 (direito: cursor 2) · arraste: zoom · roda: zoom · "
                                "botão do meio: mover · direito: menu");
        if (fm.horizontalAdvance(help) < r.width() - 12) // half of it would explain nothing
            p.drawText(r.adjusted(6, 4, -6, -4), Qt::AlignRight | Qt::AlignTop, help);
    }
}

void WaveformView::paintPlotCursors(QPainter& p, const QRectF& r) {
    const QColor col[2] = {themed(0xe6eaf2), themed(0xf5a524)};
    for (int k = 0; k < 2; ++k) {
        const auto x = cursorX(k);
        if (!x) continue;
        const int ax = cursorAxis(k);
        const double y = cursorY(k);
        const double px = xToPixel(*x, r);
        double py = r.center().y();
        if (ax >= 0 && ax < axes_.size()) {
            const Axis& a = axes_[ax];
            py = r.bottom() - (y - a.min) / (a.max - a.min) * r.height();
        }
        // Crosshair: the vertical and horizontal lines are separate handles.
        p.setPen(QPen(col[k], 1, Qt::DashLine));
        if (px >= r.left() && px <= r.right()) p.drawLine(QPointF(px, r.top()), QPointF(px, r.bottom()));
        if (py >= r.top() && py <= r.bottom()) p.drawLine(QPointF(r.left(), py), QPointF(r.right(), py));
        const int t = k == 0 ? traceA_ : traceB_;
        p.setPen(QPen(t >= 0 && t < traces_.size() ? traces_[t].color : col[k], 2));
        p.setBrush(Qt::NoBrush);
        if (r.contains(QPointF(px, py))) p.drawEllipse(QPointF(px, py), 5, 5);
        p.setPen(col[k]);
        if (px >= r.left() && px <= r.right()) p.drawText(QPointF(px + 4, r.top() + 13), QString::number(k + 1));
        if (py >= r.top() && py <= r.bottom()) p.drawText(QPointF(r.left() + 4, py - 3), QString::number(k + 1));
    }

    // Read-out box, as the LTspice cursor window.
    QStringList lines;
    QVector<QColor> colors;
    auto unitOf = [&](int k) { const int ax = cursorAxis(k); return ax >= 0 && ax < axes_.size() ? axes_[ax].unit : QString(); };
    for (int k = 0; k < 2; ++k) {
        if (!cursorX(k)) continue;
        const int t = k == 0 ? traceA_ : traceB_;
        lines << tr("Cursor %1 · %2").arg(k + 1).arg(t >= 0 && t < traces_.size() ? traces_[t].name : tr("livre"))
              << tr("   Horz: %1    Vert: %2").arg(fmt(*cursorX(k), xUnit_), fmt(cursorY(k), unitOf(k)));
        colors << col[k] << col[k];
    }
    if (cursorA_ && cursorB_) {
        const double dx = *cursorB_ - *cursorA_;
        const bool sameUnit = unitOf(0) == unitOf(1);
        const double dy = cursorY(1) - cursorY(0);
        const QColor c = themed(0x8fd08f);
        lines << tr("Diferença (cursor 2 − cursor 1)")
              << tr("   Horz: %1    Vert: %2").arg(fmt(dx, xUnit_), sameUnit ? fmt(dy, unitOf(1)) : QStringLiteral("—"));
        colors << c << c;
        if (std::fabs(dx) > 0) {
            QString l;
            if (xUnit_ == QLatin1String("s")) l = tr("   Freq: %1").arg(fmt(1.0 / std::fabs(dx), QStringLiteral("Hz")));
            if (sameUnit)
                l += tr("    Inclinação: %1").arg(fmt(dy / dx, unitOf(1) + QLatin1Char('/') + xUnit_));
            if (!l.isEmpty()) {
                lines << l;
                colors << c;
            }
        }
    }
    if (!lines.isEmpty()) drawReadout(p, r, r.right(), lines, colors);
}

WaveformView::PlotDrag WaveformView::plotGrab(QPointF pos, const QRectF& r, int* which) const {
    constexpr double kNear = 6.0;
    for (int k : {1, 0}) {
        const auto x = cursorX(k);
        if (!x) continue;
        const double px = xToPixel(*x, r);
        double py = -1e9;
        const int ax = cursorAxis(k);
        if (ax >= 0 && ax < axes_.size()) {
            const Axis& a = axes_[ax];
            py = r.bottom() - (cursorY(k) - a.min) / (a.max - a.min) * r.height();
        }
        const bool v = std::fabs(pos.x() - px) < kNear, h = std::fabs(pos.y() - py) < kNear;
        if (v || h) {
            *which = k;
            return v && h ? PlotDrag::XY : v ? PlotDrag::X : PlotDrag::Y;
        }
    }
    return PlotDrag::None;
}

void WaveformView::plotPress(QMouseEvent* e) {
    if (x_.size() < 2 || traces_.isEmpty()) return;
    const QRectF r = plotRect();
    const QPointF pos = e->position();
    // Trace name: left = cursor 1 on it, right = cursor 2.
    for (int ti = 0; ti < labelRects_.size(); ++ti)
        if (labelRects_[ti].contains(pos) && (e->button() == Qt::LeftButton || e->button() == Qt::RightButton)) {
            const int k = e->button() == Qt::LeftButton ? 0 : 1;
            auto& cx = k == 0 ? cursorA_ : cursorB_;
            if (!cx || *cx < xMin_ || *cx > xMax_) cx = pixelToX(r.left() + (k == 0 ? 0.3 : 0.7) * r.width(), r);
            (k == 0 ? traceA_ : traceB_) = ti;
            update();
            emit cursorsChanged();
            return;
        }
    if (e->button() == Qt::MiddleButton) {
        panning_ = true;
        panLast_ = pos;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (e->button() == Qt::RightButton) {
        if (!(e->modifiers() & Qt::ShiftModifier)) {
            showPlotMenu(e->globalPosition().toPoint());
            return;
        }
    }
    if (!r.adjusted(-6, -6, 6, 6).contains(pos)) return;
    if (e->button() == Qt::LeftButton && !(e->modifiers() & Qt::ShiftModifier)) {
        plotDrag_ = plotGrab(pos, r, &plotDragWhich_);
        if (plotDrag_ != PlotDrag::None) return;
    }
    pressing_ = true;
    boxing_ = false;
    pressPos_ = boxEnd_ = pos;
}

void WaveformView::plotMove(QMouseEvent* e) {
    const QRectF r = plotRect();
    const QPointF pos = e->position();
    if (panning_ && x_.size() >= 2) {
        const QPointF d = pos - panLast_;
        panLast_ = pos;
        const double dx = -d.x() / r.width() * (xMax_ - xMin_);
        if (!logX_) {
            xMin_ += dx;
            xMax_ += dx;
        }
        zoomed_ = true;
        for (auto& a : axes_) {
            const double dy = d.y() / r.height() * (a.max - a.min);
            a.min += dy;
            a.max += dy;
            a.manual = true;
        }
        update();
        return;
    }
    if (plotDrag_ != PlotDrag::None) {
        const int k = plotDragWhich_;
        const double x = std::clamp(pixelToX(std::clamp(pos.x(), r.left(), r.right()), r), x_.front(), x_.back());
        const double py = std::clamp(pos.y(), r.top(), r.bottom());
        if (plotDrag_ == PlotDrag::X || plotDrag_ == PlotDrag::XY) (k == 0 ? cursorA_ : cursorB_) = x;
        if (plotDrag_ == PlotDrag::Y || plotDrag_ == PlotDrag::XY) {
            // The horizontal line goes free at the level of the mouse.
            const int ax = std::max(0, cursorAxis(k));
            (k == 0 ? traceA_ : traceB_) = -1;
            freeAxis_[k] = ax;
            if (ax < axes_.size()) {
                const Axis& a = axes_[ax];
                freeY_[k] = a.min + (r.bottom() - py) / r.height() * (a.max - a.min);
            }
        }
        update();
        emit cursorsChanged();
        return;
    }
    if (pressing_) {
        boxEnd_ = pos;
        boxing_ = (pos - pressPos_).manhattanLength() > 5;
        update();
        return;
    }
    int k = 0;
    const PlotDrag over = x_.size() >= 2 ? plotGrab(pos, r, &k) : PlotDrag::None;
    bool onLabel = false;
    for (const auto& b : labelRects_) onLabel |= b.contains(pos);
    setCursor(onLabel                    ? Qt::PointingHandCursor
              : over == PlotDrag::X      ? Qt::SizeHorCursor
              : over == PlotDrag::Y      ? Qt::SizeVerCursor
              : over == PlotDrag::XY     ? Qt::SizeAllCursor
                                         : Qt::CrossCursor);
    update();
}

void WaveformView::plotRelease(QMouseEvent* e) {
    const QRectF r = plotRect();
    if (panning_) {
        panning_ = false;
        setCursor(Qt::CrossCursor);
        return;
    }
    if (plotDrag_ != PlotDrag::None) {
        plotDrag_ = PlotDrag::None;
        return;
    }
    if (!pressing_) return;
    pressing_ = false;
    if (boxing_) {
        // Zoom into the box, in x and in every y axis.
        boxing_ = false;
        const QRectF b = QRectF(pressPos_, boxEnd_).normalized().intersected(r);
        if (b.width() < 4) {
            update();
            return;
        }
        QVector<std::pair<double, double>> ys;
        if (b.height() >= 4)
            for (const auto& a : axes_)
                ys.push_back({a.min + (r.bottom() - b.bottom()) / r.height() * (a.max - a.min),
                              a.min + (r.bottom() - b.top()) / r.height() * (a.max - a.min)});
        zoomTo(pixelToX(b.left(), r), pixelToX(b.right(), r),
               ys.isEmpty() ? std::nullopt : std::optional<QVector<std::pair<double, double>>>(ys));
        return;
    }
    // A plain click puts a cursor there: on the trace if one passes close
    // by, free otherwise. Shift (or right button with Shift) = cursor 2.
    const int k = (e->modifiers() & Qt::ShiftModifier) || e->button() == Qt::RightButton ? 1 : 0;
    const QPointF pos = pressPos_;
    const double x = std::clamp(pixelToX(std::clamp(pos.x(), r.left(), r.right()), r), x_.front(), x_.back());
    const int t = nearestTrace(x, pos.y(), r);
    const bool close = t < traces_.size() &&
                       std::fabs(traceToPixelY(t, interpolate(x_, traces_[t].y, x), r) - pos.y()) < 10;
    (k == 0 ? cursorA_ : cursorB_) = x;
    if (close) {
        (k == 0 ? traceA_ : traceB_) = t;
    } else {
        (k == 0 ? traceA_ : traceB_) = -1;
        freeAxis_[k] = 0;
        if (!axes_.isEmpty()) {
            const Axis& a = axes_[0];
            freeY_[k] = a.min + (r.bottom() - pos.y()) / r.height() * (a.max - a.min);
        }
    }
    update();
    emit cursorsChanged();
}

void WaveformView::wheelEvent(QWheelEvent* e) {
    if (x_.size() < 2) {
        QWidget::wheelEvent(e);
        return;
    }
    if (scope_.enabled) {
        // Like the knobs: the wheel changes time/div keeping the instant
        // under the mouse in place; Shift+wheel changes the V/div (or A/div)
        // of the channel nearest to the mouse.
        const QRectF r = plotRect();
        const bool in = e->angleDelta().y() > 0;
        auto next = [](double v, bool smaller) {
            const double mag = std::pow(10.0, std::floor(std::log10(v) + 1e-9));
            const double m = std::round(v / mag);
            if (smaller) return m <= 1 ? 0.5 * mag : m <= 2 ? mag : 2 * mag;
            return m >= 5 ? 10 * mag : m >= 2 ? 5 * mag : 2 * mag;
        };
        if (e->modifiers() & Qt::ShiftModifier) {
            const double x = pixelToX(std::clamp(e->position().x(), r.left(), r.right()), r);
            const int ch = nearestTrace(x, e->position().y(), r);
            if (ch < scope_.channels.size())
                scope_.channels[ch].perDiv = std::clamp(next(scope_.channels[ch].perDiv, in), 1e-6, 100.0);
        } else {
            const double frac = std::clamp((e->position().x() - r.left()) / r.width(), 0.0, 1.0);
            const double span = scope_.timePerDiv * instruments::kScopeDivsX;
            const double tpd = std::clamp(next(scope_.timePerDiv, in), 1e-7, 10.0);
            scope_.delay += frac * (span - tpd * instruments::kScopeDivsX);
            scope_.timePerDiv = tpd;
        }
        updateWindow();
        update();
        emit scopeEdited();
        e->accept();
        return;
    }
    // Zoom around the mouse; Ctrl = only time (x), Shift = only y.
    const QRectF r = plotRect();
    const double f = e->angleDelta().y() > 0 ? 0.8 : 1.25;
    const QPointF pos = e->position();
    const bool onlyX = e->modifiers() & Qt::ControlModifier, onlyY = e->modifiers() & Qt::ShiftModifier;
    if (!onlyY && !logX_) {
        const double cx = pixelToX(pos.x(), r);
        xMin_ = std::max(x_.front(), cx - (cx - xMin_) * f);
        xMax_ = std::min(x_.back(), cx + (xMax_ - cx) * f);
        zoomed_ = xMin_ > x_.front() || xMax_ < x_.back();
    }
    if (!onlyX)
        for (auto& a : axes_) {
            const double cy = a.min + (r.bottom() - pos.y()) / r.height() * (a.max - a.min);
            a.min = cy - (cy - a.min) * f;
            a.max = cy + (a.max - cy) * f;
            a.manual = true;
        }
    autoscaleAxes();
    update();
    e->accept();
}

void WaveformView::keyPressEvent(QKeyEvent* e) {
    if (scope_.enabled) {
        if (e->key() == Qt::Key_Home) {
            // Back to the trigger point.
            scope_.delay = 0.0;
            updateWindow();
            update();
            emit scopeEdited();
            return;
        }
        QWidget::keyPressEvent(e);
        return;
    }
    switch (e->key()) {
    case Qt::Key_Home:
    case Qt::Key_F: zoomFull(); return;
    case Qt::Key_Backspace: zoomBack(); return;
    case Qt::Key_G: setGridVisible(!grid_); return;
    case Qt::Key_Escape:
    case Qt::Key_Delete: setCursors(std::nullopt, std::nullopt); return;
    default: QWidget::keyPressEvent(e);
    }
}

void WaveformView::showPlotMenu(const QPoint& global) {
    QMenu menu(this);
    menu.addAction(tr("Ver tudo (Home)"), this, &WaveformView::zoomFull);
    auto* back = menu.addAction(tr("Voltar o zoom (Backspace)"), this, [this] { zoomBack(); });
    back->setEnabled(!zoomStack_.isEmpty());
    menu.addSeparator();
    for (int k = 0; k < 2; ++k) {
        QMenu* sub = menu.addMenu(tr("Cursor %1 na curva").arg(k + 1));
        for (int ti = 0; ti < traces_.size(); ++ti)
            sub->addAction(traces_[ti].name, this, [this, k, ti] {
                const QRectF r = plotRect();
                auto& cx = k == 0 ? cursorA_ : cursorB_;
                if (!cx) cx = pixelToX(r.left() + (k == 0 ? 0.3 : 0.7) * r.width(), r);
                (k == 0 ? traceA_ : traceB_) = ti;
                update();
                emit cursorsChanged();
            });
    }
    menu.addAction(tr("Apagar cursores (Del)"), this, [this] { setCursors(std::nullopt, std::nullopt); });
    menu.addSeparator();
    menu.addAction(tr("Eixo X (%1)…").arg(xUnit_), this, [this] { editAxis(-1); });
    for (int ax = 0; ax < axes_.size(); ++ax)
        menu.addAction(tr("Eixo Y (%1)…").arg(axes_[ax].unit), this, [this, ax] { editAxis(ax); });
    auto* grid = menu.addAction(tr("Grade (G)"), this, [this](bool on) { setGridVisible(on); });
    grid->setCheckable(true);
    grid->setChecked(grid_);
    menu.exec(global);
}

void WaveformView::editAxis(int axis) {
    const bool isX = axis < 0;
    if (!isX && axis >= axes_.size()) return;
    const QString unit = isX ? xUnit_ : axes_[axis].unit;
    QDialog dlg(this);
    dlg.setWindowTitle(isX ? tr("Eixo X") : tr("Eixo Y (%1)").arg(unit));
    auto* form = new QFormLayout(&dlg);
    auto* lo = new ValueEdit(isX ? xMin_ : axes_[axis].min, unit);
    auto* hi = new ValueEdit(isX ? xMax_ : axes_[axis].max, unit);
    form->addRow(tr("Início (embaixo / à esquerda):"), lo);
    form->addRow(tr("Fim (em cima / à direita):"), hi);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    const auto a = lo->value(), b = hi->value();
    if (a && b) setAxisRange(axis, *a, *b);
}

} // namespace simc::ui

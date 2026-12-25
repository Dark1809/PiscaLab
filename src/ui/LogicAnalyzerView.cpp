// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "LogicAnalyzerView.h"
#include "Theme.h"

#include "simc/core/Units.h"

#include <QMap>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>

#include <algorithm>
#include <set>

namespace simc::ui {

namespace {
constexpr int kNameWidth = 150;
constexpr int kRowHeight = 30;
constexpr int kTop = 22; // time axis labels
QColor kBackground() { return themed(0x0b0f17); }
QColor kGrid() { return themed(0x262d3a); }
QColor kText() { return themed(0x9aa4b5); }
QColor kHigh() { return themed(0x5ed38a); }
QColor kBus() { return themed(0x6cb6ff); }
QColor kConflict() { return themed(0xff5c5c); }
QColor kHighZ() { return themed(0xf2c94c); }
} // namespace

LogicAnalyzerView::LogicAnalyzerView(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setPlaceholder(tr("Coloque portas, flip-flops ou o contador e rode a simulação (F5) para ver os sinais lógicos."));
}

void LogicAnalyzerView::setPlaceholder(const QString& text) {
    placeholder_ = text;
    update();
}

void LogicAnalyzerView::clear() {
    signals_.clear();
    rows_.clear();
    start_ = stop_ = 0.0;
    updateMinimumHeight();
    update();
}

void LogicAnalyzerView::setData(QVector<Signal> signalList, double stopTime, double startTime) {
    signals_ = std::move(signalList);
    start_ = startTime;
    stop_ = stopTime;
    rows_.clear();

    // Buses: names ending in a number that share the same prefix.
    static const QRegularExpression re(QStringLiteral("^(.*?)(\\d+)$"));
    QMap<QString, QMap<int, int>> groups; // prefix -> bit number -> signal index
    for (int i = 0; i < signals_.size(); ++i) {
        const auto m = re.match(signals_[i].name);
        if (m.hasMatch() && !m.captured(1).isEmpty()) groups[m.captured(1)][m.captured(2).toInt()] = i;
    }
    std::set<QString> busDone;
    for (int i = 0; i < signals_.size(); ++i) {
        const auto m = re.match(signals_[i].name);
        if (m.hasMatch() && !m.captured(1).isEmpty()) {
            const QString prefix = m.captured(1);
            const auto& g = groups[prefix];
            if (g.size() >= 2 && !busDone.count(prefix)) {
                busDone.insert(prefix);
                Row bus;
                bus.name = QStringLiteral("%1[%2:%3]").arg(prefix).arg(g.lastKey()).arg(g.firstKey());
                for (auto it = g.end(); it != g.begin();) bus.bits << *(--it);
                rows_ << bus;
                for (int b : bus.bits) rows_ << Row{QStringLiteral("  ") + signals_[b].name, {b}};
            }
            if (g.size() >= 2) continue;
        }
        rows_ << Row{signals_[i].name, {i}};
    }
    updateMinimumHeight();
    update();
}

void LogicAnalyzerView::updateMinimumHeight() { setMinimumHeight(rows_.isEmpty() ? 0 : kTop + kRowHeight * int(rows_.size()) + 8); }

QString LogicAnalyzerView::valueText(const Row& row, double t) const {
    if (row.bits.size() == 1) return QString(QChar(toChar(valueAt(signals_[row.bits[0]].trace, t))));
    unsigned value = 0;
    for (int b : row.bits) {
        const Logic l = valueAt(signals_[b].trace, t);
        if (l == Logic::Unknown || l == Logic::HighZ) return QStringLiteral("X");
        value = (value << 1) | (l == Logic::High ? 1u : 0u);
    }
    return QString::number(value, 16).toUpper();
}

QRectF LogicAnalyzerView::plotRect() const {
    return QRectF(kNameWidth, kTop, std::max(10, width() - kNameWidth - 12), kRowHeight * rows_.size());
}

double LogicAnalyzerView::xOf(double t) const {
    const QRectF r = plotRect();
    return r.left() + (stop_ > start_ ? (t - start_) / (stop_ - start_) : 0.0) * r.width();
}

void LogicAnalyzerView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), kBackground());
    if (rows_.isEmpty() || stop_ <= start_) {
        p.setPen(kText());
        p.drawText(rect().adjusted(20, 0, -20, 0), Qt::AlignCenter | Qt::TextWordWrap, placeholder_);
        return;
    }
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF plot = plotRect();
    const double cursorT = cursorX_ >= plot.left() && cursorX_ <= plot.right()
        ? start_ + (cursorX_ - plot.left()) / plot.width() * (stop_ - start_) : -1.0;

    // Time axis.
    p.setPen(QPen(kGrid(), 1));
    for (int i = 0; i <= 10; ++i) {
        const double x = plot.left() + plot.width() * i / 10.0;
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }
    p.setPen(kText());
    QFont small = font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    p.setFont(small);
    for (int i = 0; i <= 10; i += 2) {
        const double x = plot.left() + plot.width() * i / 10.0;
        const QString label = QString::fromStdString(formatValue(start_ + (stop_ - start_) * i / 10.0, "s", 3));
        const int w = p.fontMetrics().horizontalAdvance(label);
        p.drawText(QPointF(std::min(x - w / 2.0, width() - w - 2.0), kTop - 6), label);
    }
    p.setFont(font());

    for (int r = 0; r < rows_.size(); ++r) {
        const Row& row = rows_[r];
        const double top = plot.top() + r * kRowHeight;
        const double hi = top + 6, lo = top + kRowHeight - 6, mid = (hi + lo) / 2;
        p.setPen(QPen(kGrid(), 1));
        p.drawLine(QPointF(0, top + kRowHeight), QPointF(width(), top + kRowHeight));

        QString name = row.name;
        if (cursorT >= 0) name += QStringLiteral(" = ") + valueText(row, cursorT);
        p.setPen(row.bits.size() > 1 ? kBus() : themed(0xe6eaf2));
        p.drawText(QRectF(8, top, kNameWidth - 12, kRowHeight), Qt::AlignVCenter | Qt::AlignLeft, name);

        if (row.bits.size() == 1) {
            const LogicTrace& tr = signals_[row.bits[0]].trace;
            for (std::size_t e = 0; e < tr.size(); ++e) {
                const double t0 = std::max(start_, tr[e].time);
                const double t1 = e + 1 < tr.size() ? tr[e + 1].time : stop_;
                if (t1 < t0 || t0 > stop_) continue;
                const double x0 = xOf(t0), x1 = xOf(std::min(t1, stop_));
                switch (tr[e].value) {
                case Logic::High:
                    p.fillRect(QRectF(x0, hi, x1 - x0, lo - hi), QColor(kHigh().red(), kHigh().green(), kHigh().blue(), 40));
                    p.setPen(QPen(kHigh(), 1.6));
                    p.drawLine(QPointF(x0, hi), QPointF(x1, hi));
                    break;
                case Logic::Low:
                    p.setPen(QPen(kHigh(), 1.6));
                    p.drawLine(QPointF(x0, lo), QPointF(x1, lo));
                    break;
                case Logic::HighZ:
                    p.setPen(QPen(kHighZ(), 1.6));
                    p.drawLine(QPointF(x0, mid), QPointF(x1, mid));
                    break;
                case Logic::Unknown:
                    p.fillRect(QRectF(x0, hi, x1 - x0, lo - hi), QColor(kConflict().red(), kConflict().green(), kConflict().blue(), 90));
                    break;
                }
                if (e > 0 && tr[e].time > start_ && tr[e].value != tr[e - 1].value) {
                    p.setPen(QPen(kHigh(), 1.6));
                    p.drawLine(QPointF(x0, hi), QPointF(x0, lo));
                }
            }
        } else {
            // Bus: merge the change times of all bits, draw a box per value.
            std::vector<double> times{start_};
            for (int b : row.bits)
                for (const auto& ev : signals_[b].trace)
                    if (ev.time > start_ && ev.time < stop_) times.push_back(ev.time);
            std::sort(times.begin(), times.end());
            times.erase(std::unique(times.begin(), times.end()), times.end());
            // Merge segments with the same value.
            std::vector<std::pair<double, QString>> segs;
            for (double t : times) {
                const QString v = valueText(row, t);
                if (segs.empty() || segs.back().second != v) segs.push_back({t, v});
            }
            for (std::size_t sI = 0; sI < segs.size(); ++sI) {
                const double x0 = xOf(segs[sI].first);
                const double x1 = xOf(sI + 1 < segs.size() ? segs[sI + 1].first : stop_);
                const double k = std::min(3.0, (x1 - x0) / 2);
                QPolygonF hex;
                hex << QPointF(x0, mid) << QPointF(x0 + k, hi) << QPointF(x1 - k, hi) << QPointF(x1, mid)
                    << QPointF(x1 - k, lo) << QPointF(x0 + k, lo);
                const bool bad = segs[sI].second == QLatin1String("X");
                p.setPen(QPen(bad ? kConflict() : kBus(), 1.2));
                p.setBrush(bad ? QColor(kConflict().red(), kConflict().green(), kConflict().blue(), 70)
                               : QColor(kBus().red(), kBus().green(), kBus().blue(), 30));
                p.drawPolygon(hex);
                p.setBrush(Qt::NoBrush);
                const QString text = segs[sI].second;
                if (x1 - x0 > p.fontMetrics().horizontalAdvance(text) + 6) {
                    p.setPen(themed(0xe6eaf2));
                    p.drawText(QRectF(x0, hi, x1 - x0, lo - hi), Qt::AlignCenter, text);
                }
            }
        }
    }

    if (cursorT >= 0) {
        p.setPen(QPen(themed(0xcfd6e4), 1, Qt::DashLine));
        p.drawLine(QPointF(cursorX_, plot.top()), QPointF(cursorX_, plot.bottom()));
        const QString label = QStringLiteral("t = ") + QString::fromStdString(formatValue(cursorT, "s", 4));
        const int w = p.fontMetrics().horizontalAdvance(label) + 10;
        const QRectF box(std::min<double>(cursorX_ + 6, width() - w - 2), 2, w, 18);
        p.fillRect(box, themed(0x111621, 230));
        p.setPen(themed(0xe6eaf2));
        p.drawText(box, Qt::AlignCenter, label);
    }
}

void LogicAnalyzerView::mouseMoveEvent(QMouseEvent* e) {
    cursorX_ = int(e->position().x());
    update();
}

void LogicAnalyzerView::leaveEvent(QEvent*) {
    cursorX_ = -1;
    update();
}

} // namespace simc::ui

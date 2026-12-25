// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "WavePreview.h"

#include "Theme.h"
#include "UiText.h"

#include "simc/core/Component.h"

#include <QPainter>

#include <algorithm>
#include <vector>

namespace simc::ui {

namespace {

// Many samples: the steep edges of a square wave must look upright.
constexpr int kSamples = 1200;

struct Trace {
    std::vector<double> y;
    double low = 0, high = 0;
};

Trace sample(const std::string& wave, const SignalWave::Get& get, double time) {
    Trace t;
    for (int i = 0; i <= kSamples; ++i) t.y.push_back(SignalWave::valueAt(wave, get, time * i / kSamples));
    const auto [low, high] = std::minmax_element(t.y.begin(), t.y.end());
    t.low = *low;
    t.high = *high;
    return t;
}

QPainterPath path(const Trace& t, const QRectF& box) {
    QPainterPath p;
    const double span = t.high - t.low;
    for (int i = 0; i <= kSamples; ++i) {
        const double share = span > 0 ? (t.y[size_t(i)] - t.low) / span : 0.5;
        const QPointF at(box.left() + box.width() * i / kSamples, box.bottom() - box.height() * share);
        if (i) p.lineTo(at);
        else p.moveTo(at);
    }
    return p;
}

} // namespace

WavePreview::WavePreview(const Component& generator, QWidget* parent) : QWidget(parent) {
    const auto waves = generator.choices("wave");
    const auto i = size_t(generator.parameter("wave").value_or(0.0));
    wave_ = i < waves.size() ? waves[i] : std::string("dc");
    for (const auto& info : generator.parameters()) values_[info.key] = generator.parameter(info.key).value_or(0.0);
    setFixedHeight(sizeHint().height());
    setToolTip(tr("Como fica o sinal com os valores de agora."));
}

QPainterPath WavePreview::glyph(const std::string& wave, const QRectF& box) {
    // One shape each, whatever the values of the part.
    std::map<std::string, double> v{{"voltage", 1}, {"amplitude", 1}, {"low", -1}, {"high", 1}, {"frequency", 1}, {"duty", 50},
                                    {"delay", 0.3}, {"width", 0.3}, {"rise", 0.12}, {"fall", 0.12}, {"tau1", 0.1},
                                    {"tau2", 0.1}, {"fmod", 1}, {"depth", 80}, {"modindex", 2}};
    double time = 1;
    if (wave == "pwm") {
        v["duty"] = 30;
        time = 2;
    } else if (wave == "square" || wave == "sawtooth" || wave == "sawdown") {
        time = 2;
    } else if (wave == "am") {
        v["frequency"] = 4;
        v["depth"] = 100;
    } else if (wave == "fm") {
        v["frequency"] = 4;
    } else if (wave == "noise") {
        v["frequency"] = 6;
    }
    return path(sample(wave, [&](const std::string& key) { return v[key]; }, time), box);
}

QIcon WavePreview::icon(const std::string& wave) {
    constexpr double kScale = 3;
    const QSize size(28, 18);
    QPixmap pm(size * kScale);
    pm.setDevicePixelRatio(kScale);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(themed(0x7fa8f5), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(glyph(wave, QRectF(QPointF(2, 3), QSizeF(size.width() - 4, size.height() - 6))));
    return QIcon(pm);
}

void WavePreview::paintEvent(QPaintEvent*) {
    const SignalWave::Get get = [this](const std::string& key) {
        const auto it = values_.find(key);
        return it == values_.end() ? 0.0 : it->second;
    };
    const double time = SignalWave::timeToShow(wave_, get);
    const Trace t = sample(wave_, get, time);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(themed(0x262d3a));
    p.setBrush(themed(0x0b0f17));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
    QFont f = font();
    f.setPixelSize(10);
    p.setFont(f);
    const double line = 14;
    const QRectF box = QRectF(rect()).adjusted(8, line + 4, -8, -line - 5);
    // The 0 V line, when it is in sight.
    if (t.low < 0 && t.high > 0) {
        const double zero = box.bottom() - box.height() * (0 - t.low) / (t.high - t.low);
        p.setPen(QPen(themed(0x4a5570), 1, Qt::DashLine));
        p.drawLine(QPointF(box.left(), zero), QPointF(box.right(), zero));
    }
    p.setPen(QPen(themed(0xf5a524), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path(t, box));
    p.setPen(themed(0x9aa4b5));
    const QRectF top(8, 3, width() - 16, line), bottom(8, height() - line - 3, width() - 16, line);
    p.drawText(top, Qt::AlignLeft | Qt::AlignVCenter, UiText::format(t.high, "V", 3));
    if (t.high > t.low) p.drawText(bottom, Qt::AlignLeft | Qt::AlignVCenter, UiText::format(t.low, "V", 3));
    if (wave_ != "dc") p.drawText(bottom, Qt::AlignRight | Qt::AlignVCenter, tr("tela de %1").arg(UiText::format(time, "s", 3)));
}

} // namespace simc::ui

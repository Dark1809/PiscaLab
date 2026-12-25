// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.
#include "simc/modelgen/ModelGen.h"

#include "simc/core/Text.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace simc::modelgen {

double thermalVoltage(double tempC) {
    constexpr double k = 1.380649e-23, q = 1.602176634e-19;
    return k * (tempC + 273.15) / q;
}

double diodeVoltage(const DiodeFit& f, double current) {
    if (f.is <= 0 || f.n <= 0) return NAN;
    return f.n * thermalVoltage(f.tempC) * std::log(current / f.is + 1.0) + current * f.rs;
}

DiodeFit fitDiode(std::vector<DiodePoint> points, double tempC) {
    DiodeFit f;
    f.tempC = tempC;
    std::sort(points.begin(), points.end(), [](const auto& a, const auto& b) { return a.current < b.current; });
    f.points = points;
    if (points.size() < 3) {
        f.problem = translate("Core", "São precisos pelo menos 3 pontos da curva (2 de corrente baixa e 1 de corrente alta).");
        return f;
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& p = points[i];
        if (!(p.current > 0) || !(p.voltage > 0) || !std::isfinite(p.current) || !std::isfinite(p.voltage)) {
            f.problem = translate("Core", "Todos os pontos precisam de corrente e tensão maiores que zero.");
            return f;
        }
        if (i > 0 && p.current == points[i - 1].current) {
            f.problem = translate("Core", "Dois pontos têm a mesma corrente. Use correntes diferentes.");
            return f;
        }
        if (i > 0 && p.voltage <= points[i - 1].voltage) {
            f.problem = translate("Core", "A tensão tem que subir quando a corrente sobe. Confira se não trocou dois valores.");
            return f;
        }
    }
    const double vt = thermalVoltage(tempC);
    f.lowA = 0;
    f.lowB = 1;
    f.high = int(points.size()) - 1;
    const auto& p1 = points[0];
    const auto& p2 = points[1];
    const auto& ph = points.back();
    f.n = (p2.voltage - p1.voltage) / (vt * std::log(p2.current / p1.current));
    f.is = p1.current * std::exp(-p1.voltage / (f.n * vt));
    f.rs = (ph.voltage - f.n * vt * std::log(ph.current / f.is + 1.0)) / ph.current;
    if (f.rs < 0) {
        f.warnings.push_back(translate("Core", "A resistência série deu negativa e foi zerada: o ponto de maior corrente "
                             "está abaixo da curva dos outros. Confira esse ponto."));
        f.rs = 0;
    }
    if (f.n < 0.5 || f.n > 4)
        f.warnings.push_back(translate("Core", "O coeficiente N ficou fora do comum (0,5 a 4). Confira os dois pontos de menor corrente."));

    std::set<std::string> sources;
    for (const auto& p : points)
        if (!p.source.empty()) sources.insert(p.source);
    if (sources.size() > 1)
        f.warnings.push_back(translate("Core", "Os pontos vieram de variantes ou figuras diferentes. Misturar datasheets "
                             "dá um modelo que não é de nenhuma das peças."));

    f.maxError = 0;
    for (const auto& p : points) {
        const double v = diodeVoltage(f, p.current);
        f.modelVoltage.push_back(v);
        f.error.push_back(v - p.voltage);
        f.maxError = std::max(f.maxError, std::fabs(v - p.voltage));
    }
    f.minCurrent = p1.current;
    f.maxCurrent = ph.current;
    f.ok = true;
    return f;
}

} // namespace simc::modelgen

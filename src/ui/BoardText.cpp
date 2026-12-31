// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "BoardText.h"

#include "Language.h"

#include <QMap>

namespace simc::ui {

using namespace pcb;

QString BoardWords::millimetres(double um, int decimals) {
    QString s = QString::number(um / 1000.0, 'f', decimals);
    return s.replace(QLatin1Char('.'), Language::decimalPoint()) + QStringLiteral(" mm");
}

QString BoardWords::side(Side s) { return s == Side::Top ? tr("Cima") : tr("Baixo"); }

QString BoardWords::footprint(const std::string& id) {
    if (isOwnFootprint(id)) {
        const auto f = makeFootprint(id);
        return f && !f->name.empty() ? QString::fromStdString(f->name) : tr("desenho seu, sem nome");
    }
    const QString key = QString::fromStdString(id);
    const QMap<QString, QString> fixed{
        {"", tr("nenhum")},
        {"R-AXIAL", tr("Com pernas, deitado (furos a 10,16 mm)")},
        {"R-AXIAL-S", tr("Pequeno, deitado (furos a 7,62 mm)")},
        {"R-AXIAL-L", tr("Grande, deitado (furos a 15,24 mm)")},
        {"R-POWER", tr("De cerâmica, potência (furos a 25,4 mm)")},
        {"R-0603", tr("SMD 0603 (1,6 × 0,8 mm)")},
        {"R-2512", tr("SMD 2512 (6,3 × 3,2 mm)")},
        {"C-DISC-L", tr("Disco azul, alta tensão (furos a 5 mm)")},
        {"HC49", tr("Cristal HC-49, alto (furos a 4,88 mm)")},
        {"HC49-S", tr("Cristal HC-49/S, baixo (furos a 4,88 mm)")},
        {"C-MLCC", tr("Cerâmico amarelo, multicamada (furos a 2,54 mm)")},
        {"CP-13", tr("Redondo de 13 mm (furos a 5 mm)")},
        {"CP-16", tr("Redondo de 16 mm (furos a 7,5 mm)")},
        {"CP-SMD-6.3", tr("Eletrolítico SMD de 6,3 mm")},
        {"CP-SMD-10", tr("Eletrolítico SMD de 10 mm")},
        {"TANT-5", tr("Tântalo, gota (furos a 2,5 mm)")},
        {"TANT-A", tr("Tântalo SMD, tamanho A (3216)")},
        {"TANT-B", tr("Tântalo SMD, tamanho B (3528)")},
        {"L-TOROID", tr("Toroide em pé, 14 mm (furos a 5,3 mm)")},
        {"L-SMD-7", tr("Indutor SMD blindado, 7 × 7 mm")},
        {"L-SMD-12", tr("Indutor SMD blindado, 12 × 12 mm")},
        {"DO-201", tr("DO-201, grosso, 3 A")},
        {"SMA", tr("SMA (SMD)")},
        {"SMB", tr("SMB (SMD)")},
        {"MINIMELF", tr("MiniMELF, vidro (SMD)")},
        {"LED-8", tr("LED de 8 mm")},
        {"LED-10", tr("LED de 10 mm")},
        {"LED-RECT", tr("LED retangular, 5 × 2 mm")},
        {"LED-1206", tr("LED SMD 1206")},
        {"LED-3020", tr("LED SMD 3020")},
        {"TO-126", tr("TO-126, médio com furo")},
        {"TO-247", tr("TO-247, grande com furo")},
        {"TO-220-H", tr("TO-220 deitado, parafusado na placa")},
        {"TO-3", tr("TO-3, lata de metal com dois parafusos")},
        {"TO-252", tr("DPAK, TO-252 (SMD)")},
        {"TO-263", tr("D2PAK, TO-263 (SMD)")},
        {"SOT-89", tr("SOT-89 (SMD)")},
        {"SOT-23-5", tr("SOT-23-5 (SMD, 5 pernas)")},
        {"GBU", tr("Ponte GBU, 4 pernas em linha, grande")},
        {"BR-ROUND", tr("Ponte redonda, 4 pernas em quadrado")},
        {"BR-DIP", tr("Ponte DIP de 4 pernas")},
        {"BUTTON-6L", tr("Botão 6 × 6 mm, haste comprida (13 mm)")},
        {"BUTTON-SMD", tr("Botão 6 × 6 mm (SMD)")},
        {"SWITCH-DIP", tr("Chave DIP de 1 tecla")},
        {"BAT-2032", tr("Suporte de moeda CR2032 (SMD)")},
        {"BAT-AAA", tr("Suporte de 1 pilha AAA")},
        {"BAT-18650", tr("Suporte de 1 bateria 18650")},
        {"TRAFO-EI30", tr("Transformador de placa EI30")},
        {"TQFP-32", tr("TQFP-32 (SMD, pernas a 0,8 mm)")},
        {"TQFP-44", tr("TQFP-44 (SMD, pernas a 0,8 mm)")},
        {"R-0805", tr("SMD 0805 (2,0 × 1,25 mm)")},
        {"R-1206", tr("SMD 1206 (3,2 × 1,6 mm)")},
        {"C-DISC", tr("Disco com pernas (furos a 5 mm)")},
        {"CP-5", tr("Redondo de 5 mm (furos a 2 mm)")},
        {"CP-6.3", tr("Redondo de 6,3 mm (furos a 2,5 mm)")},
        {"CP-8", tr("Redondo de 8 mm (furos a 3,5 mm)")},
        {"CP-10", tr("Redondo de 10 mm (furos a 5 mm)")},
        {"L-RADIAL", tr("Bobina redonda de 8,7 mm (furos a 5 mm)")},
        {"DO-35", tr("DO-35, vidro pequeno")},
        {"DO-41", tr("DO-41, o comum de 1 A")},
        {"SOD-123", tr("SOD-123 (SMD)")},
        {"LED-5", tr("LED de 5 mm")},
        {"LED-3", tr("LED de 3 mm")},
        {"LED-0805", tr("LED SMD 0805")},
        {"TO-92", tr("TO-92, pequeno de plástico")},
        {"TO-220", tr("TO-220, com aba de metal")},
        {"SOT-23", tr("SOT-23 (SMD)")},
        {"SOT-223", tr("SOT-223 (SMD)")},
        {"KBP", tr("Ponte KBP, 4 pernas em linha")},
        {"BUTTON-6", tr("Botão 6 × 6 mm, 4 pernas")},
        {"SLIDE", tr("Chave deslizante, 3 pernas")},
        {"BUTTON-12", tr("Botão 12 × 12 mm, com tampa colorida")},
        {"TOGGLE", tr("Chave de alavanca (MTS-102)")},
        {"C-FILM", tr("Poliéster, caixinha (furos a 5 mm)")},
        {"POT-16", tr("Potenciômetro redondo de 16 mm, eixo para cima")},
        {"POT-16H", tr("Potenciômetro redondo de 16 mm, em pé, eixo para fora da placa")},
        {"POT-9", tr("Potenciômetro pequeno de 9 mm (RK09)")},
        {"POT-SLIDE", tr("Potenciômetro deslizante de 45 mm")},
        {"POT-3296", tr("Trimpot 3296 (ajuste com chave de fenda)")},
        {"TRIM-3386", tr("Trimpot quadrado de uma volta (3386P)")},
        {"TRIM-6", tr("Trimpot redondo de 6 mm (RM-065)")},
        {"SEG7", tr("Display de 1 dígito (0,56\")")},
        {"SEG7X4", tr("Display de 4 dígitos (0,56\")")},
        {"TQFP-100", tr("TQFP-100 (SMD, pernas a 0,5 mm)")},
        {"WROOM-32", tr("Módulo ESP32-WROOM-32 (SMD)")},
        {"WROOM-S3", tr("Módulo ESP32-S3-WROOM-1 (SMD)")},
        {"WROOM-C3", tr("Módulo ESP32-C3-WROOM-02 (SMD)")},
        {"JACK-DC", tr("Jack P4 para plugue de 5,5 mm (DC-005)")},
        {"JACK-P2", tr("Jack P2 estéreo de 3,5 mm (SJ1-3523N)")},
        {"USB-C", tr("USB-C de energia, 6 contatos (SMD)")},
        {"HOLE-3.2", tr("Furo de 3,2 mm para parafuso M3")},
    };
    if (const auto it = fixed.find(key); it != fixed.end()) return *it;
    const QStringList p = key.split(QLatin1Char('-'));
    if (p[0] == QLatin1String("DIP") && p.size() == 2 && p[1].endsWith(QLatin1Char('S')))
        return tr("%1 com soquete").arg(QString(key).remove('S').remove('W'));
    if (p[0] == QLatin1String("HEADERA") && p.size() == 2) return tr("Barra de %n pino(s) deitada, para a borda", nullptr, p[1].toInt());
    if (p[0] == QLatin1String("TERMINAL35") && p.size() == 2) return tr("Borne pequeno, %n via(s) (3,5 mm)", nullptr, p[1].toInt());
    if (p[0] == QLatin1String("DIP") && p.size() == 2)
        return p[1].endsWith(QLatin1Char('W')) || p[1].toInt() > 28 ? tr("%1, chip largo com pernas (15,24 mm)").arg(QString(key).remove('W'))
                                                                    : tr("%1, chip com pernas (7,62 mm)").arg(key);
    if (p[0] == QLatin1String("SOIC")) return p.size() == 2 && p[1].endsWith(QLatin1Char('W')) ? tr("%1, chip SMD largo").arg(QString(key).remove('W')) : tr("%1, chip SMD").arg(key);
    if (p[0] == QLatin1String("HEADER") && p.size() == 2) return tr("Barra de %n pino(s) (2,54 mm)", nullptr, p[1].toInt());
    if (p[0] == QLatin1String("SOCKET") && p.size() == 2) return tr("Barra fêmea de %n pino(s) (2,54 mm)", nullptr, p[1].toInt());
    if (p[0] == QLatin1String("HEADER2") && p.size() == 2) return tr("Barra de pinos dupla, 2 × %1 (2,54 mm)").arg(p[1].toInt() / 2);
    if (p[0] == QLatin1String("SOCKET2") && p.size() == 2) return tr("Barra fêmea dupla, 2 × %1 (2,54 mm)").arg(p[1].toInt() / 2);
    if (p[0] == QLatin1String("JST") && p.size() == 3)
        return p[1] == QLatin1String("XH") ? tr("JST XH, %n via(s) (2,5 mm)", nullptr, p[2].toInt()) : tr("JST PH, %n via(s) (2 mm)", nullptr, p[2].toInt());
    if (p[0] == QLatin1String("TERMINAL") && p.size() == 2) return tr("Borne de parafuso, %n via(s)", nullptr, p[1].toInt());
    if (p[0] == QLatin1String("MODULE") && p.size() == 3)
        return tr("Placa pronta, 2 × %1 pinos, fileiras a %2 mm").arg(p[1].toInt() / 2).arg(QString(p[2]).replace(QLatin1Char('.'), Language::decimalPoint()));
    return key;
}

QString BoardWords::choice(const FootprintChoice& c) {
    QString s = footprint(c.footprint);
    if (!c.order.empty()) s += QStringLiteral(" · ") + QString::fromStdString(c.order);
    if (!c.examples.empty()) s += QStringLiteral(" · ") + QString::fromStdString(c.examples);
    return s;
}

QString BoardWords::issue(const BoardIssue& i, const Board& b) {
    const QString x = QString::fromStdString(i.a), y = QString::fromStdString(i.b);
    switch (i.code) {
    case BoardIssueCode::Short:
        return tr("Curto: %1 encosta em %2. Afaste ou apague a trilha.").arg(x, y);
    case BoardIssueCode::TooClose:
        return tr("%1 está a %3 de %2, e o mínimo é %4. Afaste um do outro.").arg(x, y, millimetres(i.value), millimetres(b.rules.clearance));
    case BoardIssueCode::NearEdge:
        return tr("%1 está perto demais da borda, ou fora da placa. Afaste ou aumente a placa.").arg(x);
    case BoardIssueCode::NotRouted:
        return tr("Falta(m) %n ligação(ões) em %1. Use Trilha ou Rotear.", nullptr, i.count).arg(x);
    case BoardIssueCode::PartsOverlap:
        return tr("%1 e %2 estão uma em cima da outra. Afaste as peças.").arg(x, y);
    case BoardIssueCode::PartOutside:
        return tr("%1 está fora da placa. Arraste para dentro.").arg(x);
    case BoardIssueCode::TooLarge:
        return tr("A placa tem %1 × %2 e passou do tamanho máximo que você pediu. Aproxime as peças, use duas faces ou aumente o máximo.")
            .arg(millimetres(b.outline.width(), 1), millimetres(b.outline.height(), 1));
    case BoardIssueCode::NoOutline:
        return tr("A placa está sem contorno, e ninguém sabe onde cortar. Desenhe um no botão Contorno, ou use Fazer a placa.");
    case BoardIssueCode::LooseFigures:
        return tr("Há %n figura(s) ou linha(s) fora do contorno, que não vai(vão) para a fábrica. No Contorno, use Cortar, Estender ou Apagar.", nullptr, i.count);
    case BoardIssueCode::CrossedOutline:
        return tr("O contorno da placa cruza a si mesmo, e a fábrica não aceita. Mova um dos cantos.");
    case BoardIssueCode::ThinTrack:
        return tr("Trilha de %1 com só %2 de largura. Aumente a largura.").arg(x, millimetres(i.value));
    case BoardIssueCode::ThinForCurrent:
        return tr("A trilha de %1 tem %2 e a corrente pede %3. Ela pode esquentar demais. Aumente a largura ou refaça as trilhas.")
            .arg(QString::fromStdString(b.netName(i.a)), millimetres(i.value), millimetres(b.currentWidth(i.a)));
    case BoardIssueCode::HolesTooClose:
        return tr("Os furos de %1 e %2 estão quase juntos, e a broca pode quebrar. Afaste.").arg(x, y);
    case BoardIssueCode::UnderAntenna:
        return tr("Tem cobre embaixo da antena de %1, e o Wi-Fi fica fraco. Tire as trilhas de lá.").arg(x);
    case BoardIssueCode::NoFootprint:
        return tr("%1 não tem footprint. Clique na peça e escolha um.").arg(x);
    case BoardIssueCode::NoConnector:
        return tr("%1 não chega a nenhum conector, então a placa fica sem alimentação. Use Conector para pôr um.").arg(x);
    case BoardIssueCode::OtherSideOnly:
        if (b.rules.copper == Side::Top)
            return x.isEmpty() ? tr("O cobre fica só em cima e há trilhas embaixo. Passe para cima ou use duas faces.")
                               : tr("%1 é SMD e está embaixo, mas o cobre fica só em cima. Vire a peça (F).").arg(x);
        return x.isEmpty() ? tr("A placa é de uma face e há trilhas em cima. Passe para baixo ou use duas faces.")
                           : tr("%1 é SMD e está em cima, mas o cobre fica só embaixo. Vire a peça (F).").arg(x);
    }
    return {};
}

QString BoardWords::warning(const FootprintWarning& w) {
    const QString a = QString::fromStdString(w.a), b = QString::fromStdString(w.b);
    switch (w.problem) {
    case FootprintProblem::PadsTouch:
        return tr("Os pads %1 e %2 encostam ou quase. Diminua os pads ou confira a distância entre as pernas.").arg(a, b);
    case FootprintProblem::NoCopper:
        return tr("O pad %1 quase não tem cobre em volta do furo. Aumente o pad.").arg(a);
    case FootprintProblem::SmallHole:
        return tr("O furo do pad %1 tem menos de 0,3 mm. Muitas fábricas não fazem.").arg(a);
    case FootprintProblem::NoNumber:
        return tr("Há um pad sem número, então nenhum pino chega nele.");
    case FootprintProblem::FewPads:
        return tr("Faltam %n pad(s) para os pinos desta peça.", nullptr, w.count);
    }
    return {};
}

} // namespace simc::ui

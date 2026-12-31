// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "DiagnosticText.h"
#include "Language.h"

#include "simc/core/Units.h"

namespace simc::ui {

namespace {
// "3.6" -> "3,6 V"
QString volts(const QString& number) {
    return QString::number(number.toDouble(), 'g', 3).replace(QLatin1Char('.'), Language::decimalPoint()) + QStringLiteral(" V");
}
} // namespace

namespace {
// One of the numbers of a "<a>|<b>" detail, as "16 MHz".
QString hertz(const QString& detail, int index) {
    return QString::fromStdString(formatValue(detail.section(QLatin1Char('|'), index, index).toDouble(), "Hz", 6, Language::decimalPoint().toLatin1()));
}
} // namespace

QString DiagnosticText::describe(const Diagnostic& d) {
    const QString s = QString::fromStdString(d.subject);
    const QString x = QString::fromStdString(d.detail).trimmed();
    switch (d.code) {
    case DiagCode::UnconnectedPin:
        return tr("O pino %2 de %1 está sem ligação. Ligue um fio a ele ou apague o componente.").arg(s, x);
    case DiagCode::NoGround:
        return tr("O circuito não tem terra. Coloque um símbolo de terra (GND) para o simulador ter uma referência de 0 V.");
    case DiagCode::NetWithoutGroundPath:
        return tr("O nó %1 não tem caminho até o terra. Ligue-o ao circuito ou ao terra.").arg(s);
    case DiagCode::DuplicateReference:
        return tr("Há mais de um componente chamado %1. Renomeie um deles.").arg(s);
    case DiagCode::InvalidValue:
        return tr("O valor \"%2\" de %1 não é válido. Corrija-o no painel de propriedades.").arg(s, x);
    case DiagCode::ConflictingLabels:
        return tr("Os nomes %1 e %2 estão no mesmo fio, então todos os pontos com esses nomes ficam ligados. Se não for isso, apague um dos rótulos.").arg(s, x);
    case DiagCode::InvalidPinMapping:
        return tr("A ligação de pinos de %1 está incompleta. Revise a tabela símbolo → modelo.").arg(s);
    case DiagCode::UnknownSource:
        return tr("A varredura DC usa a fonte %1, que não existe no circuito. Escolha uma fonte de tensão ou corrente.").arg(s);
    case DiagCode::EmptyCircuit:
        return tr("O circuito está vazio. Adicione componentes da biblioteca (A).");
    case DiagCode::SimulatorError:
        return tr("O simulador encontrou um erro: %1. Confira os valores e as ligações do circuito.").arg(x);
    case DiagCode::AnalogIgnoredInFastMode:
        return tr("O modo Rápido simula só a parte digital; os componentes analógicos ficaram de fora. Use o modo Preciso para simular tudo junto.");
    case DiagCode::TooManyEvents:
        return tr("A simulação digital parou: o circuito gerou eventos demais (talvez esteja oscilando). Confira se há uma saída ligada de volta na própria entrada.");
    case DiagCode::PrecisionNotAvailable: {
        const QStringList names{tr("básico"), tr("intermediário"), tr("avançado")};
        const QStringList parts = x.split(QLatin1Char('>'));
        const QString chosen = names.value(parts.value(0).toInt()), used = names.value(parts.value(1).toInt());
        return tr("%1 não tem o nível %2; o simulador usou o nível %3, o mais próximo. Escolha outro nível no painel de propriedades se quiser.")
            .arg(s, chosen, used);
    }
    case DiagCode::LimitExceeded: {
        const QStringList parts = x.split(QLatin1Char('|'));
        const QString key = parts.value(0);
        const QString unit = key == QLatin1String("vmax") ? QStringLiteral("V")
                             : key == QLatin1String("imax") ? QStringLiteral("A")
                             : key == QLatin1String("pmax") ? QStringLiteral("W")
                                                            : QStringLiteral("°C");
        const QString what = key == QLatin1String("vmax") ? tr("a tensão máxima")
                             : key == QLatin1String("imax") ? tr("a corrente média máxima")
                             : key == QLatin1String("pmax") ? tr("a potência máxima")
                                                            : tr("a temperatura de junção máxima");
        auto num = [&](const QString& v) {
            return QString::fromStdString(formatValue(v.toDouble(), unit.toStdString(), 3, Language::decimalPoint().toLatin1()));
        };
        return tr("%1 passou %2 do datasheet: %3 (limite %4). Na vida real ele poderia queimar; troque a peça ou mude o circuito.")
            .arg(s, what, num(parts.value(1)), num(parts.value(2)));
    }
    case DiagCode::ParameterNotInformed:
        return tr("%1: o parâmetro %2 não foi informado no datasheet; o modelo usa o valor padrão do SPICE.").arg(s, x);
    case DiagCode::SimulatorStopped:
        return tr("Simulação interrompida. Os dados mostrados vão só até onde ela chegou.");
    case DiagCode::NoProgram:
        return tr("%1: nenhum programa carregado. Escolha o arquivo no painel Propriedades; "
                  "sem programa os pinos ficam como entradas.").arg(s);
    case DiagCode::ProgramError:
        return tr("%1: o microcontrolador não vai rodar: %2.").arg(s, x);
    case DiagCode::McuUnpowered:
        return tr("%1: o chip ficou sem alimentação (menos de %2) e não rodou. "
                  "Ligue o pino %4 numa fonte de %3 e o GND no terra.")
            .arg(s, volts(x.section('|', 0, 0)), volts(x.section('|', 1, 1)), x.section('|', 2));
    case DiagCode::McuOvervoltage:
        if (x.startsWith(QStringLiteral("VCC|")))
            return tr("%1: a alimentação chegou a %2, e o chip real queima acima de %3. Use a tensão certa ou um regulador.")
                .arg(s, volts(x.section('|', 1, 1)), volts(x.section('|', 2, 2)));
        return tr("%1: o pino %4 recebeu %2, e o chip real só aguenta %3. "
                  "Baixe a tensão, por exemplo com dois resistores (divisor).")
            .arg(s, volts(x.section('|', 1, 1)), volts(x.section('|', 2, 2)), x.section('|', 0, 0));
    case DiagCode::McuStopped:
        return tr("%1: o simulador do chip parou em %2 e os pinos viraram entradas. "
                  "Rode de novo; se repetir, confira o programa.")
            .arg(s, QString::fromStdString(formatValue(x.toDouble(), "s")).replace(QLatin1Char('.'), Language::decimalPoint()));
    case DiagCode::McuCrystalWiring:
        return tr("%1: o cristal não está ligado nos dois pinos, então o chip não roda. "
                  "Ligue uma perna em XTAL1 e a outra em XTAL2, ou apague o cristal: sem ele, o chip usa o campo Clock.").arg(s);
    case DiagCode::McuWrongCrystal:
        return tr("%1: o cristal é de %2, e os fuses pedem um de %3 a %4. Com esse o oscilador não liga e o chip não roda. "
                  "Troque o cristal ou a Fonte do clock.")
            .arg(s, hertz(x, 0), hertz(x, 1), hertz(x, 2));
    case DiagCode::McuCrystalRange:
        return tr("%1: o cristal é de %2, e os fuses estão para um de %3 a %4. Aqui o chip roda, mas o de verdade pode não ligar. "
                  "Ajuste a Fonte do clock nas propriedades.")
            .arg(s, hertz(x, 0), hertz(x, 1), hertz(x, 2));
    case DiagCode::McuCrystalCaps:
        return tr("%1: o cristal %2 pede um capacitor de cada perna até o GND, de 12 a 22 pF (o comum é 22 pF). "
                  "Aqui o chip roda sem eles, mas o de verdade pode não ligar.")
            .arg(s, x);
    case DiagCode::McuClockGuessed:
        return tr("%1: não consigo saber a frequência do sinal que chega em XTAL1. O chip roda em %2, o valor do campo Clock.")
            .arg(s, hertz(x, 0));
    case DiagCode::McuBadFuse:
        return tr("%1: o fuse baixo %2 escolhe um clock que este chip não tem ou que o PiscaLab não simula, então ele não roda. "
                  "Escolha a Fonte do clock nas propriedades.")
            .arg(s, QStringLiteral("0x%1").arg(x.toInt(), 2, 16, QLatin1Char('0')));
    case DiagCode::McuTooFast:
        return tr("%1: o clock é de %2, e o datasheet só garante este chip até %3. Aqui ele roda; o de verdade pode falhar.")
            .arg(s, hertz(x, 0), hertz(x, 1));
    case DiagCode::McuNoRadio:
        return tr("%1: o programa liga o Wi-Fi ou o Bluetooth, que o %2 simulado ainda não tem, e para nesse ponto. "
                  "Tire essa parte do programa para testar o resto.")
            .arg(s, x);
    case DiagCode::DisplayUnpowered:
        return tr("%1: o display está sem alimentação. Ligue a alimentação dele em %2 e o GND no terra.").arg(s, volts(x));
    case DiagCode::DisplayNoContrast:
        return tr("%1: o texto está lá, mas sem contraste. Ligue o pino V0 no meio de um potenciômetro de 10 kΩ "
                  "(pontas no 5 V e no GND) e gire, ou ligue V0 direto no GND.")
            .arg(s);
    case DiagCode::DisplaySilent:
        return tr("%1: o display tem alimentação, mas nenhum programa o ligou. "
                  "Confira se os fios vão nos mesmos pinos que o programa usa e se ele inicia o display (begin).")
            .arg(s);
    case DiagCode::DisplayWrongAddress:
        return tr("%1: o programa procura um display no endereço %2, mas este está no %3. "
                  "Mude o endereço no programa ou nas propriedades do display.")
            .arg(s, x.section('|', 0, 0), x.section('|', 1, 1));
    case DiagCode::DisplaySwappedWires:
        return tr("%1: os fios SDA e SCL estão trocados entre si. Inverta os dois.").arg(s);
    case DiagCode::DisplayOnlyReads:
        return tr("%1: o pino RW está em 1 (ou solto), e assim o LCD só deixa ler, não escreve nada. "
                  "Ligue o RW no GND, ou num pino do chip se o programa usa o RW.")
            .arg(s);
    case DiagCode::DisplayOldSimulator:
        return tr("%1: o simulador do ESP32 instalado é antigo demais para este display. "
                  "Feche o PiscaLab, rode \"make esp32\" na pasta do código e abra de novo.")
            .arg(s);
    case DiagCode::DisplayTooHigh:
        return tr("%1: chegam %2 nos pinos de sinal, e este display é feito para 3,3 V. Na bancada isso pode estragá-lo. "
                  "Alimente o chip com 3,3 V, ou ponha em cada fio um resistor de 1 kΩ, com outro de 2 kΩ do display até o GND.")
            .arg(s, volts(x));
    case DiagCode::SensorUnpowered:
        return tr("%1: está sem alimentação, ou com tensão baixa demais, e não responde. "
                  "Ligue o VCC dele em %2 e o GND no terra.")
            .arg(s, volts(x));
    case DiagCode::BusSilent:
        return tr("%1: nenhum programa falou com este módulo. "
                  "Confira se SDA e SCL vão nos pinos de I²C do chip (no ATmega328P, PC4 e PC5; no ESP32, normalmente GPIO21 e GPIO22) e se o programa o inicia.")
            .arg(s);
    case DiagCode::BusWrongAddress:
        return tr("%1: o programa chama o endereço %2, mas este módulo está no %3. "
                  "Mude o endereço no programa ou nas propriedades do módulo.")
            .arg(s, x.section('|', 0, 0), x.section('|', 1, 1));
    case DiagCode::BusSwappedWires:
        return tr("%1: os fios SDA e SCL estão trocados entre si. Inverta os dois.").arg(s);
    case DiagCode::WiresOldSimulator:
        return tr("%1: o simulador do ESP32 instalado é de antes das comunicações por fio (serial, I²C e SPI com resposta). "
                  "Feche o PiscaLab, rode \"make esp32\" na pasta do código e abra de novo.")
            .arg(s);
    case DiagCode::CardSilent:
        return tr("%1: nenhum programa iniciou este cartão. "
                  "Confira se o CS vai no pino que o programa usa (no Arduino, SD.begin(10) é o PB2; no ESP32, SD.begin(5) é o GPIO5) e se o programa inicia o cartão.")
            .arg(s);
    case DiagCode::CardWrongPins:
        return tr("%1: os fios não estão nos pinos de SPI do chip. "
                  "Ligue MOSI com MOSI, MISO com MISO e SCK com SCK (no ATmega328P, PB3, PB4 e PB5; no ESP32, normalmente GPIO23, GPIO19 e GPIO18).")
            .arg(s);
    case DiagCode::CardOnlyAvr:
        return tr("%1: por enquanto o cartão SD só responde ao ESP32 e aos AVR que têm SPI, como o ATmega328P.").arg(s);
    case DiagCode::MemoryOldSimulator:
        return tr("%1: o programa grava dados na flash, e o simulador do ESP32 instalado é antigo demais para ler de volta. "
                  "Feche o PiscaLab, rode \"make esp32\" na pasta do código e abra de novo.")
            .arg(s);
    case DiagCode::KeypadOldSimulator:
        return tr("%1: o simulador do ESP32 instalado é de antes do teclado, e o programa pode não ver as teclas. "
                  "Feche o PiscaLab, rode \"make esp32\" na pasta do código e abra de novo.")
            .arg(s);
    case DiagCode::ModelMissing:
        return tr("%1: falta o modelo (.subckt) deste componente. Abra Criar componente e escolha o arquivo.").arg(s);
    }
    return {};
}

} // namespace simc::ui

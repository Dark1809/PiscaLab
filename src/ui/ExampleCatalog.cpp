// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "ExampleCatalog.h"

#include "Examples.h"

#include <QCoreApplication>

namespace simc::ui {

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(ExampleCatalog) };
} // namespace

QVector<ExampleInfo> exampleCatalog(const std::filesystem::path& basicLibrary) {
    // Path of a program shipped with a chip of the basic library.
    auto program = [basicLibrary](const char* component, const char* file) {
        return (basicLibrary / component / "exemplos" / file).string();
    };
    return {
        {"rc", Text::tr("Circuito RC"), Text::tr("Carga e descarga do capacitor no osciloscópio"), [] { return Examples::rc(); }},
        {"meters", Text::tr("Voltímetro e amperímetro"), Text::tr("Medir tensão e corrente num circuito em série"),
         [] { return Examples::meters(); }},
        {"counter", Text::tr("Contador de 4 bits"), Text::tr("Segure o botão RESET e a contagem volta a 0"),
         [] { return Examples::counter(); }, true},
        {"adder", Text::tr("Somador de 4 bits"), Text::tr("Clique nas chaves e veja A + B no display"), [] { return Examples::adder(); }, true},
        {"decoder", Text::tr("Decodificador 3:8"), Text::tr("As chaves escolhem qual dos oito LEDs acende"),
         [] { return Examples::decoder(); }, true},
        {"bcd-display", Text::tr("BCD para 7 segmentos"), Text::tr("Decodificador, resistores e um display de verdade"),
         [] { return Examples::bcdDisplay(); }, true},
        {"counter99", Text::tr("Contador de 0 a 99"), Text::tr("Dois contadores de década em fila: unidades e dezenas"),
         [] { return Examples::counter99(); }, true},
        {"blink", Text::tr("ATmega328P piscando um LED"), Text::tr("O programa pisca-led no pino D13"),
         [program] { return Examples::blink(program("atmega328p", "pisca-led.hex")); }, true},
        {"button", Text::tr("ATmega328P com botão"), Text::tr("Clique no botão com a simulação rodando"),
         [program] { return Examples::button(program("atmega328p", "botao-led.hex")); }, true},
        {"joystick", Text::tr("Joystick e dois servos"), Text::tr("Arraste a alavanca e os servos vão para a posição"),
         [program] { return Examples::joystickServos(program("atmega328p", "joystick-servos.hex")); }, true},
        {"seg7", Text::tr("Contador em 7 segmentos"), Text::tr("Display de 4 dígitos ligado no ATmega328P"),
         [program] { return Examples::sevenSegments(program("atmega328p", "contador-7seg.hex")); }, true},
        {"lcd", Text::tr("LCD 16x2 com 4 fios de dados"), Text::tr("Texto no LCD, e um potenciômetro ajusta o contraste"),
         [program] { return Examples::lcdParallel(program("atmega328p", "lcd-paralelo.hex")); }, true},
        {"lcd-16", Text::tr("LCD 16x2 com os 16 pinos"), Text::tr("8 fios de dados (D0 a D7), e o programa também lê o LCD pelo RW"),
         [program] { return Examples::lcdAllPins(program("atmega328p", "lcd-16-pinos.hex")); }, true},
        {"lcd-i2c", Text::tr("LCD 16x2 em I²C"), Text::tr("O mesmo LCD com só dois fios para o chip"),
         [program] { return Examples::lcdI2c(program("atmega328p", "lcd-i2c.hex")); }, true},
        {"oled", Text::tr("OLED 128x64 em I²C"), Text::tr("O ATmega328P desenha uma bola quicando"),
         [program] { return Examples::oled(program("atmega328p", "oled-i2c.hex")); }, true},
        {"tiny85", Text::tr("ATtiny85 com terminal de +5 V"), Text::tr("Alimentação sem fio até a fonte"),
         [program] { return Examples::tiny85(program("attiny85", "pisca-led.hex")); }, true},
        {"esp32", Text::tr("ESP32 piscando um LED"), Text::tr("Módulo WROOM-32 em 3,3 V, LED no GPIO2"),
         [program] { return Examples::esp32(program("esp32-wroom-32", "pisca-led.bin")); }, true},
        {"esp32-pot", Text::tr("Placa ESP32 com potenciômetro"), Text::tr("O potenciômetro muda o brilho do LED"),
         [program] { return Examples::esp32Pot(program("placa-esp32", "pot-pwm.bin")); }, true},
        {"esp32-oled", Text::tr("ESP32 com display OLED"), Text::tr("Só quatro fios: 3V3, GND, SDA e SCL"),
         [program] { return Examples::esp32Oled(program("placa-esp32", "oled-i2c.bin")); }, true},
        {"esp32c3-mini", Text::tr("ESP32-C3 mini piscando"), Text::tr("A placa pequena pisca o LED dela mesma"),
         [program] { return Examples::esp32c3Mini(program("placa-esp32-c3-mini", "pisca-led.bin")); }, true},
        {"esp32c3-rgb", Text::tr("ESP32-C3 com botão e LED RGB"), Text::tr("Cada clique no botão troca a cor do LED da placa"),
         [program] { return Examples::esp32c3Button(program("placa-esp32-c3", "botao-rgb.bin")); }, true},
        {"esp32s3-rgb", Text::tr("ESP32-S3 com LED RGB"), Text::tr("O potenciômetro escolhe a cor do LED da placa"),
         [program] { return Examples::esp32s3Pot(program("placa-esp32-s3", "pot-rgb.bin")); }, true},
    };
}

} // namespace simc::ui

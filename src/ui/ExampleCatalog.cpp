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
        {"supply-board", Text::tr("Placa de alimentação"), Text::tr("Jack P4, regulador de 5 V e conectores, pronta para virar placa"),
         [] { return Examples::supplyBoard(); }},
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
        {"eeprom", Text::tr("LED que lembra (EEPROM)"), Text::tr("Pare e rode de novo: o LED volta como estava"),
         [program] { return Examples::button(program("atmega328p", "led-lembra.hex")); }, true},
        {"crystal", Text::tr("ATmega328P com cristal"), Text::tr("Cristal de 16 MHz, e um botão que divide o clock pelo programa"),
         [program] { return Examples::crystal(program("atmega328p", "divide-clock.hex")); }, true},
        {"serial", Text::tr("Monitor serial com o ATmega328P"), Text::tr("O programa manda o potenciômetro, e você digita o limite do LED"),
         [program] { return Examples::serialMonitor(program("atmega328p", "monitor-serial.hex")); }, true},
        {"serial-chips", Text::tr("Dois ATmega328P conversando"), Text::tr("O potenciômetro de um muda o brilho do LED do outro, por TX e RX"),
         [program] { return Examples::twoChipsSerial(program("atmega328p", "conversa-envia.hex"), program("atmega328p", "conversa-recebe.hex")); }, true},
        {"i2c-chips", Text::tr("Dois ATmega328P no mesmo I²C"), Text::tr("Um chama o outro: manda o potenciômetro e lê o botão"),
         [program] { return Examples::twoChipsI2c(program("atmega328p", "i2c-mestre.hex"), program("atmega328p", "i2c-escravo.hex")); }, true},
        {"spi-chips", Text::tr("Dois ATmega328P no SPI"), Text::tr("Potenciômetro e botão, um byte vai enquanto outro vem"),
         [program] { return Examples::twoChipsSpi(program("atmega328p", "spi-mestre.hex"), program("atmega328p", "spi-escravo.hex")); }, true},
        {"logger", Text::tr("Registrador no cartão SD"), Text::tr("Grava a tensão num arquivo que você abre depois"),
         [program] { return Examples::dataLogger(program("atmega328p", "registrador-sd.hex")); }, true},
        {"weather", Text::tr("Relógio e estação do tempo"), Text::tr("DS3231, BMP280 e LCD nos mesmos dois fios de I²C"),
         [program] { return Examples::weatherStation(program("atmega328p", "estacao-i2c.hex")); }, true},
        {"level", Text::tr("Nível de bolha com MPU6050"), Text::tr("Arraste a inclinação e a bolha anda no OLED"),
         [program] { return Examples::bubbleLevel(program("atmega328p", "nivel-mpu.hex")); }, true},
        {"joystick", Text::tr("Joystick e dois servos"), Text::tr("Arraste a alavanca e os servos vão para a posição"),
         [program] { return Examples::joystickServos(program("atmega328p", "joystick-servos.hex")); }, true},
        {"distance", Text::tr("Sensor de distância HC-SR04"), Text::tr("Arraste a distância: o LED acende a menos de 10 cm"),
         [program] { return Examples::distance(program("atmega328p", "distancia.hex")); }, true},
        {"climate", Text::tr("Termômetro com DHT11 e LCD"), Text::tr("Arraste a temperatura e a umidade e veja no display"),
         [program] { return Examples::climate(program("atmega328p", "dht11-lcd.hex")); }, true},
        {"keypad", Text::tr("Teclado 4x4 com senha"), Text::tr("Segure as teclas 1, 2, 3, 4 e # para acender o LED"),
         [program] { return Examples::keypad(program("atmega328p", "teclado-senha.hex")); }, true},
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
        {"matrix", Text::tr("Letreiro com matriz de LED"), Text::tr("Quatro MAX7219 em SPI: um texto que corre"),
         [program] { return Examples::ledMatrix(program("atmega328p", "matriz-texto.hex")); }, true},
        {"screen", Text::tr("Tela colorida com o ATmega328P"), Text::tr("Uma bola quicando no TFT de 128x160, em SPI e 3,3 V"),
         [program] { return Examples::colourScreen(program("atmega328p", "tft-bola.hex")); }, true},
        {"tiny85", Text::tr("ATtiny85 com terminal de +5 V"), Text::tr("Alimentação sem fio até a fonte"),
         [program] { return Examples::tiny85(program("attiny85", "pisca-led.hex")); }, true},
        {"esp32", Text::tr("ESP32 piscando um LED"), Text::tr("Módulo WROOM-32 em 3,3 V, LED no GPIO2"),
         [program] { return Examples::esp32(program("esp32-wroom-32", "pisca-led.bin")); }, true},
        {"esp32-pot", Text::tr("Placa ESP32 com potenciômetro"), Text::tr("O potenciômetro muda o brilho do LED"),
         [program] { return Examples::esp32Pot(program("placa-esp32", "pot-pwm.bin")); }, true},
        {"esp32-serial", Text::tr("Monitor serial com o ESP32"), Text::tr("Veja o potenciômetro no gráfico e digite o limite do LED"),
         [program] { return Examples::esp32Pot(program("placa-esp32", "monitor-serial.bin")); }, true},
        {"esp32-memory", Text::tr("ESP32 que conta as vezes que ligou"), Text::tr("Rode mais de uma vez: o LED dá uma piscada a mais em cada"),
         [program] { return Examples::esp32Led(program("placa-esp32", "conta-ligadas.bin")); }, true},
        {"esp32-sensors", Text::tr("ESP32 com HC-SR04 e DHT11"), Text::tr("Os dois sensores juntos, no Monitor serial (Ctrl+6)"),
         [program] { return Examples::esp32Sensors(program("placa-esp32", "sensores.bin")); }, true},
        {"esp32-chips", Text::tr("Dois ESP32 conversando"), Text::tr("O botão de uma placa acende o LED da outra, por TX e RX"),
         [program] { return Examples::twoEsp32Serial(program("placa-esp32", "conversa-serial.bin")); }, true},
        {"esp32-logger", Text::tr("ESP32 com BMP280 e cartão SD"), Text::tr("Grava a temperatura num arquivo do cartão, uma linha por segundo"),
         [program] { return Examples::esp32Logger(program("placa-esp32", "registrador-sd.bin")); }, true},
        {"esp32-oled", Text::tr("ESP32 com display OLED"), Text::tr("Só quatro fios: 3V3, GND, SDA e SCL"),
         [program] { return Examples::esp32Oled(program("placa-esp32", "oled-i2c.bin")); }, true},
        {"esp32-screen", Text::tr("ESP32 com tela colorida"), Text::tr("O potenciômetro move a barra e o número no TFT de 240x320"),
         [program] { return Examples::esp32Screen(program("placa-esp32", "tft-medidor.bin")); }, true},
        {"esp32c3-mini", Text::tr("ESP32-C3 mini piscando"), Text::tr("A placa pequena pisca o LED dela mesma"),
         [program] { return Examples::esp32c3Mini(program("placa-esp32-c3-mini", "pisca-led.bin")); }, true},
        {"esp32c3-rgb", Text::tr("ESP32-C3 com botão e LED RGB"), Text::tr("Cada clique no botão troca a cor do LED da placa"),
         [program] { return Examples::esp32c3Button(program("placa-esp32-c3", "botao-rgb.bin")); }, true},
        {"esp32s3-rgb", Text::tr("ESP32-S3 com LED RGB"), Text::tr("O potenciômetro escolhe a cor do LED da placa"),
         [program] { return Examples::esp32s3Pot(program("placa-esp32-s3", "pot-rgb.bin")); }, true},
        {"stm32", Text::tr("STM32 Blue Pill piscando"), Text::tr("O STM32F103 pisca o LED da própria placa"),
         [program] { return Examples::bluePill(program("placa-blue-pill", "pisca-led.bin")); }, true},
        {"stm32-pot", Text::tr("STM32 com potenciômetro"), Text::tr("O ADC lê o potenciômetro e o PWM muda o brilho do LED"),
         [program] { return Examples::bluePillPot(program("placa-blue-pill", "pot-led.bin")); }, true},
        {"stm32-oled", Text::tr("STM32 com display OLED"), Text::tr("Uma bola quicando, por I²C nos pinos PB6 e PB7"),
         [program] { return Examples::bluePillOled(program("placa-blue-pill", "oled-i2c.bin")); }, true},
    };
}

} // namespace simc::ui

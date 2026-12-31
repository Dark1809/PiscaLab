// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

#include "UiText.h"

#include <QLocale>
#include "Language.h"

#include <map>

#include <QStringList>

#include <cmath>

#include "simc/core/SignalWave.h"
#include "simc/core/Displays.h"
#include "simc/core/Modules.h"
#include "simc/core/Units.h"

#include <tuple>

namespace simc::ui {

QString UiText::kindName(const std::string& k) {
    if (k == "resistor") return tr("Resistor");
    if (k == "mcu") return tr("Microcontrolador");
    if (k == "subckt") return tr("Componente do usuário");
    if (k == "capacitor") return tr("Capacitor");
    if (k == "inductor") return tr("Indutor");
    if (k == "potentiometer") return tr("Potenciômetro");
    if (k == "joystick") return tr("Joystick (2 eixos e botão)");
    if (k == "conn-header") return tr("Barra de pinos macho");
    if (k == "conn-header2") return tr("Barra de pinos macho dupla");
    if (k == "conn-socket") return tr("Barra de pinos fêmea");
    if (k == "conn-socket2") return tr("Barra de pinos fêmea dupla");
    if (k == "conn-screw") return tr("Borne de parafuso");
    if (k == "conn-jst") return tr("Conector JST");
    if (k == "conn-icsp") return tr("Conector de gravação ICSP");
    if (k == "conn-dc") return tr("Jack P4 (energia)");
    if (k == "conn-usbc") return tr("USB-C (só energia)");
    if (k == "conn-audio") return tr("Jack P2 (áudio)");
    if (k == "mux4") return tr("Mux 4:1");
    if (k == "demux2") return tr("Demux 1:2");
    if (k == "demux4") return tr("Demux 1:4");
    if (k == "decoder") return tr("Decodificador 2:4");
    if (k == "encoder") return tr("Codificador 4:2");
    if (k == "switch") return tr("Chave");
    if (k == "button") return tr("Botão");
    if (k == "diode") return tr("Diodo");
    if (k == "npn") return tr("Transistor BJT (NPN)");
    if (k == "nmos") return tr("MOSFET (canal N)");
    if (k == "pmos") return tr("MOSFET (canal P)");
    if (k == "pnp") return tr("Transistor BJT (PNP)");
    if (k == "njf") return tr("JFET (canal N)");
    if (k == "pjf") return tr("JFET (canal P)");
    if (k == "led") return tr("LED");
    if (k == "zener") return tr("Diodo zener");
    if (k == "schottky") return tr("Diodo Schottky");
    if (k == "scr") return tr("SCR (tiristor)");
    if (k == "triac") return tr("TRIAC");
    if (k == "diac") return tr("DIAC");
    if (k == "bridge") return tr("Ponte retificadora");
    if (k == "opamp") return tr("Amplificador operacional");
    if (k == "regulator") return tr("Regulador de tensão");
    if (k == "transformer") return tr("Transformador");
    if (k == "ecap") return tr("Capacitor eletrolítico");
    if (k == "lamp") return tr("Lâmpada");
    if (k == "crystal") return tr("Cristal");
    if (k == "spdt") return tr("Chave comutadora");
    if (k == "funcgen") return tr("Gerador de funções");
    if (k == "battery") return tr("Bateria");
    if (k == "motor-dc") return tr("Motor DC (ideal)");
    if (k == "motor-dcp") return tr("Motor DC (com parâmetros)");
    if (k == "servo") return tr("Servo motor");
    if (k == "seg7") return tr("Display de 7 segmentos (1 dígito)");
    if (k == "seg7x4") return tr("Display de 7 segmentos (4 dígitos)");
    if (k == "lcd1602") return tr("LCD de texto 16x2");
    if (k == "lcd2004") return tr("LCD de texto 20x4");
    if (k == "lcd1602i2c") return tr("LCD de texto 16x2 com I²C");
    if (k == "lcd2004i2c") return tr("LCD de texto 20x4 com I²C");
    if (k == "oled12864") return tr("Display OLED 128x64 I²C");
    if (k == "oled12864spi") return tr("Display OLED 128x64 SPI");
    if (k == "tft240x320") return tr("Display colorido TFT 240x320 (ILI9341)");
    if (k == "tft128x160") return tr("Display colorido TFT 128x160 (ST7735)");
    if (k == "tft240x240") return tr("Display colorido IPS 240x240 (ST7789)");
    if (k == "matrix8x8") return tr("Matriz de LED 8x8 (MAX7219)");
    if (k == "matrix32x8") return tr("Matriz de LED 32x8 (4 × MAX7219)");
    if (k == "keypad4x4") return tr("Teclado 4x4");
    if (k == "hcsr04") return tr("Sensor de distância HC-SR04");
    if (k == "dht11") return tr("Sensor de temperatura e umidade DHT11");
    if (k == "bmp280") return tr("Sensor de pressão e temperatura BMP280");
    if (k == "mpu6050") return tr("Acelerômetro e giroscópio MPU6050");
    if (k == "bh1750") return tr("Sensor de luz BH1750");
    if (k == "ds3231") return tr("Relógio com bateria DS3231");
    if (k == "eeprom24c32") return tr("Memória EEPROM 24C32 (4 KB)");
    if (k == "sdcard") return tr("Cartão SD (64 MB)");
    if (k == "stepper") return tr("Motor de passo bipolar");
    if (k == "stepper-uni") return tr("Motor de passo unipolar (5 fios)");
    if (k == "vcvs") return tr("Fonte de tensão controlada por tensão");
    if (k == "vccs") return tr("Fonte de corrente controlada por tensão");
    if (k == "cccs") return tr("Fonte de corrente controlada por corrente");
    if (k == "ccvs") return tr("Fonte de tensão controlada por corrente");
    if (k == "voltmeter") return tr("Voltímetro");
    if (k == "ammeter") return tr("Amperímetro");
    if (k == "vdc") return tr("Tensão DC");
    if (k == "vac") return tr("Tensão AC");
    if (k == "vpulse") return tr("Gerador de pulso");
    if (k == "idc") return tr("Corrente DC");
    if (k == "iac") return tr("Corrente AC");
    if (k == "ipulse") return tr("Pulso de corrente");
    if (k == "ground") return tr("Terra");
    if (k == "vterm") return tr("Terminal de alimentação");
    if (k == "vgen") return tr("Gerador de sinal");
    if (k == "and2") return tr("Porta E (AND)");
    if (k == "or2") return tr("Porta OU (OR)");
    if (k == "nand2") return tr("Porta NE (NAND)");
    if (k == "nor2") return tr("Porta NOU (NOR)");
    if (k == "xor2") return tr("Porta XOR");
    if (k == "xnor2") return tr("Porta XNOR");
    if (k == "not") return tr("Inversor (NÃO)");
    if (k == "buffer") return tr("Buffer");
    if (k == "dff") return tr("Flip-flop D");
    if (k == "jkff") return tr("Flip-flop JK");
    if (k == "tff") return tr("Flip-flop T");
    if (k == "srlatch") return tr("Latch SR");
    if (k == "counter4") return tr("Contador binário 4 bits");
    if (k == "mux2") return tr("Mux 2:1");
    if (k == "clock") return tr("Gerador de clock");
    if (k == "lswitch") return tr("Chave lógica (0/1)");
    if (k == "lled") return tr("LED lógico");
    if (k == "and3") return tr("Porta AND de 3 entradas");
    if (k == "and4") return tr("Porta AND de 4 entradas");
    if (k == "or3") return tr("Porta OR de 3 entradas");
    if (k == "or4") return tr("Porta OR de 4 entradas");
    if (k == "nand3") return tr("Porta NAND de 3 entradas");
    if (k == "nand4") return tr("Porta NAND de 4 entradas");
    if (k == "nor3") return tr("Porta NOR de 3 entradas");
    if (k == "nor4") return tr("Porta NOR de 4 entradas");
    if (k == "tribuf") return tr("Buffer tri-state");
    if (k == "dec3to8") return tr("Decodificador 3:8");
    if (k == "dec4to16") return tr("Decodificador 4:16");
    if (k == "decbcd") return tr("Decodificador BCD para decimal");
    if (k == "bcd7seg") return tr("Decodificador BCD para 7 segmentos");
    if (k == "hex7seg") return tr("Decodificador hexadecimal para 7 segmentos");
    if (k == "enc8to3") return tr("Codificador 8:3");
    if (k == "prienc4") return tr("Codificador de prioridade 4:2");
    if (k == "prienc8") return tr("Codificador de prioridade 8:3");
    if (k == "encbcd") return tr("Codificador decimal para BCD");
    if (k == "bin2gray") return tr("Conversor binário para Gray");
    if (k == "gray2bin") return tr("Conversor Gray para binário");
    if (k == "bin2bcd") return tr("Conversor binário para BCD");
    if (k == "mux8") return tr("Mux 8:1");
    if (k == "mux16") return tr("Mux 16:1");
    if (k == "mux2x4") return tr("Mux 2:1 de 4 bits");
    if (k == "demux8") return tr("Demux 1:8");
    if (k == "demux16") return tr("Demux 1:16");
    if (k == "halfadd") return tr("Meio somador");
    if (k == "fulladd") return tr("Somador completo");
    if (k == "add4") return tr("Somador de 4 bits");
    if (k == "addbcd") return tr("Somador BCD");
    if (k == "halfsub") return tr("Meio subtrator");
    if (k == "fullsub") return tr("Subtrator completo");
    if (k == "addsub4") return tr("Somador e subtrator de 4 bits");
    if (k == "comp1") return tr("Comparador de 1 bit");
    if (k == "comp4") return tr("Comparador de 4 bits");
    if (k == "mul4") return tr("Multiplicador de 4 bits");
    if (k == "alu4") return tr("ULA de 4 bits (ALU)");
    if (k == "parity8") return tr("Gerador de paridade de 8 bits");
    if (k == "srnand") return tr("Latch S̅R̅ (com NAND)");
    if (k == "srgate") return tr("Latch SR com habilitação");
    if (k == "dlatch") return tr("Latch D");
    if (k == "dffpc") return tr("Flip-flop D com preset e clear");
    if (k == "jkffpc") return tr("Flip-flop JK com preset e clear");
    if (k == "jkffn") return tr("Flip-flop JK de borda de descida");
    if (k == "tffpc") return tr("Flip-flop T com preset e clear");
    if (k == "ram16x4") return tr("Memória RAM 16x4");
    if (k == "reg4") return tr("Registrador de 4 bits");
    if (k == "reg8") return tr("Registrador de 8 bits");
    if (k == "sipo4") return tr("Registrador de deslocamento de 4 bits");
    if (k == "sipo8") return tr("Registrador de deslocamento de 8 bits");
    if (k == "piso8") return tr("Registrador paralelo para serial de 8 bits");
    if (k == "shift4") return tr("Registrador universal de 4 bits");
    if (k == "cntbcd") return tr("Contador de década (0 a 9)");
    if (k == "cntud4") return tr("Contador crescente e decrescente de 4 bits");
    if (k == "cntudbcd") return tr("Contador de década crescente e decrescente");
    if (k == "cntload4") return tr("Contador de 4 bits com carga");
    if (k == "cnt8") return tr("Contador binário 8 bits");
    if (k == "ring4") return tr("Contador em anel de 4 bits");
    if (k == "johnson4") return tr("Contador Johnson de 4 bits");
    if (k == "lhex") return tr("Display hexadecimal (4 bits)");
    return QString::fromStdString(k);
}

QString UiText::parameterName(const std::string& key) {
    if (key == "value") return tr("Valor");
    if (key == "clock") return tr("Clock");
    if (key == "sync") return tr("Passo de sincronização");
    if (key == "tolerance") return tr("Tolerância");
    if (key == "dc") return tr("Valor");
    if (key == "low") return tr("Nível baixo");
    if (key == "high") return tr("Nível alto");
    if (key == "frequency") return tr("Frequência");
    if (key == "duty") return tr("Ciclo de trabalho");
    if (key == "delay") return tr("Atraso");
    if (key == "amplitude") return tr("Amplitude (pico)");
    if (key == "offset") return tr("Nível DC (offset)");
    if (key == "tpd") return tr("Atraso (tpd)");
    if (key == "state") return tr("Estado");
    if (key == "position") return tr("Posição do cursor");
    if (key == "x") return tr("Eixo X (VRx)");
    if (key == "y") return tr("Eixo Y (VRy)");
    if (key == "release") return tr("Ao soltar");
    if (key == "color") return tr("Cor");
    if (key == "common") return tr("Pino comum");
    if (key == "screen") return tr("Cor da tela");
    if (key == "address") return tr("Endereço I²C");
    if (key == "bv") return tr("Tensão de ruptura (zener)");
    if (key == "ibv") return tr("Corrente na ruptura");
    if (key == "beta") return tr("Transcondutância (Beta)");
    if (key == "rgk") return tr("Resistência do gate");
    if (key == "vbo") return tr("Tensão de disparo");
    if (key == "gain") return tr("Ganho");
    if (key == "gbw") return tr("Produto ganho × banda");
    if (key == "rout") return tr("Resistência de saída");
    if (key == "vout") return tr("Tensão de saída");
    if (key == "dropout") return tr("Queda mínima (entrada − saída)");
    if (key == "lp") return tr("Indutância do primário");
    if (key == "ratio") return tr("Relação de espiras (prim./sec.)");
    if (key == "k") return tr("Acoplamento");
    if (key == "rw") return tr("Resistência do enrolamento");
    if (key == "vnom") return tr("Tensão nominal");
    if (key == "rpm") return tr("Rotação nominal (sem carga)");
    if (key == "r") return tr("Resistência da bobina");
    if (key == "l") return tr("Indutância da bobina");
    if (key == "ke") return tr("Constante do motor (Ke = Kt)");
    if (key == "km") return tr("Constante de torque (Km)");
    if (key == "j") return tr("Inércia do rotor (J)");
    if (key == "b") return tr("Atrito viscoso (B)");
    if (key == "tload") return tr("Torque da carga");
    if (key == "anglemax") return tr("Ângulo máximo");
    if (key == "pmin") return tr("Pulso para 0°");
    if (key == "pmax") return tr("Pulso para o ângulo máximo");
    if (key == "t60") return tr("Tempo para girar 60°");
    if (key == "poles") return tr("Polos do rotor");
    if (key == "gear") return tr("Redução (engrenagem)");
    if (key == "pnom") return tr("Potência nominal");
    if (key == "pins") return tr("Número de pinos");
    if (key == "pinsPerRow") return tr("Pinos por fileira");
    if (key == "plug") return tr("Fonte no conector");
    if (key == "distance") return tr("Distância");
    if (key == "celsius") return tr("Temperatura");
    if (key == "humidity") return tr("Umidade");
    if (key == "ambient") return tr("Temperatura");
    if (key == "pressure") return tr("Pressão do ar");
    if (key == "lux") return tr("Luz");
    if (key == "roll") return tr("Inclinação em X (rolagem)");
    if (key == "pitch") return tr("Inclinação em Y (arfagem)");
    if (key == "wave") return tr("Forma de onda");
    if (key == "voltage") return tr("Tensão");
    if (key == "phase") return tr("Fase");
    if (key == "width") return tr("Largura do pulso");
    if (key == "rise") return tr("Tempo de subida");
    if (key == "fall") return tr("Tempo de descida");
    if (key == "tau1") return tr("Constante de subida (τ)");
    if (key == "tau2") return tr("Constante de descida (τ)");
    if (key == "fmod") return tr("Frequência que modula");
    if (key == "depth") return tr("Profundidade da modulação");
    if (key == "modindex") return tr("Índice de modulação");
    if (key == "rint") return tr("Resistência interna");
    if (key == "is") return tr("Corrente de saturação (Is)");
    if (key == "n") return tr("Coef. de emissão (N)");
    if (key == "rs") return tr("Resistência série (Rs)");
    if (key == "cjo") return tr("Capacitância de junção (Cjo)");
    if (key == "tt") return tr("Tempo de trânsito (TT)");
    if (key == "bf") return tr("Ganho hFE (Bf)");
    if (key == "br") return tr("Ganho reverso (Br)");
    if (key == "vto") return tr("Tensão de limiar (Vto)");
    if (key == "kp") return tr("Transcondutância (Kp)");
    if (key == "lambda") return tr("Modulação de canal (λ)");
    if (key == "m") return tr("Gradiente da junção (M)");
    if (key == "xti") return tr("Expoente de temperatura de Is (XTI)");
    if (key == "eg") return tr("Energia da banda proibida (EG)");
    if (key == "temp") return tr("Temperatura do componente");
    if (key == "vaf") return tr("Tensão Early (Vaf)");
    if (key == "ikf") return tr("Corrente de joelho (Ikf)");
    if (key == "rb") return tr("Resistência de base (Rb)");
    if (key == "rc") return tr("Resistência de coletor (Rc)");
    if (key == "re") return tr("Resistência de emissor (Re)");
    if (key == "cje") return tr("Capacitância base-emissor (Cje)");
    if (key == "cjc") return tr("Capacitância base-coletor (Cjc)");
    if (key == "tf") return tr("Tempo de trânsito direto (Tf)");
    if (key == "rd") return tr("Resistência de dreno (Rd)");
    if (key == "cgso") return tr("Capacitância gate-fonte (Cgso)");
    if (key == "cgdo") return tr("Capacitância gate-dreno (Cgdo)");
    if (key == "cgs") return tr("Capacitância gate-fonte (Cgs)");
    if (key == "cgd") return tr("Capacitância gate-dreno (Cgd)");
    return QString::fromStdString(key);
}

QString UiText::spiceName(const std::string& key) {
    static const std::map<std::string, const char*> names = {
        {"is", "Is"},   {"n", "N"},       {"rs", "Rs"},     {"cjo", "Cjo"},   {"m", "M"},       {"tt", "Tt"},
        {"bv", "Bv"},   {"ibv", "Ibv"},   {"xti", "XTI"},   {"eg", "EG"},     {"temp", "TEMP"}, {"bf", "Bf"},
        {"br", "Br"},   {"vaf", "Vaf"},   {"ikf", "Ikf"},   {"rb", "Rb"},     {"rc", "Rc"},     {"re", "Re"},
        {"cje", "Cje"}, {"cjc", "Cjc"},   {"tf", "Tf"},     {"vto", "Vto"},   {"kp", "Kp"},     {"lambda", "λ"},
        {"rd", "Rd"},   {"cgso", "Cgso"}, {"cgdo", "Cgdo"}, {"beta", "Beta"}, {"cgs", "Cgs"},   {"cgd", "Cgd"}};
    const auto it = names.find(key);
    return it != names.end() ? QString::fromUtf8(it->second) : QString::fromStdString(key);
}

QString UiText::parameterEffect(const std::string& key) {
    if (key == "is") return tr("Onde começa a conduzir");
    if (key == "n") return tr("Inclinação da curva");
    if (key == "rs") return tr("Queda extra com corrente alta");
    if (key == "cjo") return tr("Velocidade em alta frequência");
    if (key == "m") return tr("Como Cj varia na reversa");
    if (key == "tt") return tr("Tempo de recuperação");
    if (key == "bv") return tr("Onde conduz ao contrário");
    if (key == "ibv") return tr("Corrente no ponto de ruptura");
    if (key == "xti" || key == "eg") return tr("Como a curva anda com a temperatura");
    if (key == "temp") return tr("Temperatura desta peça (nível avançado)");
    if (key == "bf") return tr("Quanto a base amplifica");
    if (key == "br") return tr("Ganho com coletor e emissor trocados");
    if (key == "vaf") return tr("Inclinação de Ic com Vce (0 = plana)");
    if (key == "ikf") return tr("Onde o ganho cai em corrente alta");
    if (key == "rb" || key == "rc" || key == "re") return tr("Quedas extras nos terminais");
    if (key == "cje" || key == "cjc") return tr("Velocidade em alta frequência");
    if (key == "tf") return tr("Frequência de transição (fT)");
    if (key == "vto") return tr("Tensão de gate para começar a conduzir");
    if (key == "kp" || key == "beta") return tr("Quanta corrente passa por volt de gate");
    if (key == "lambda") return tr("Inclinação de Id com Vds");
    if (key == "rd") return tr("Parte da Rds(on)");
    if (key == "cgso" || key == "cgdo" || key == "cgs" || key == "cgd") return tr("Velocidade de chaveamento");
    return {};
}

QString UiText::parameterHelp(const std::string& key) {
    if (key == "tolerance") return tr("Quanto o valor real pode variar do nominal. Usado no nível avançado.");
    if (key == "clock") return tr("Velocidade em que o microcontrolador roda. O programa precisa ter sido compilado para ela (F_CPU).");
    if (key == "sync") return tr("De quanto em quanto tempo o chip e o circuito trocam informação. Menor = mais fiel, "
                                 "mais lento. 50 µs serve para LEDs, botões e PWM comuns.");
    if (key == "duty") return tr("Parte do período em que o pulso fica no nível alto.");
    if (key == "delay") return tr("Tempo até o sinal começar a mudar.");
    if (key == "amplitude") return tr("Do meio da onda até o pico. No ruído é o valor eficaz (RMS). Também é o sinal usado na análise AC.");
    if (key == "offset") return tr("Tensão DC somada à onda.");
    if (key == "tpd") return tr("Tempo entre a entrada mudar e a saída responder.");
    if (key == "state") return tr("Clique para trocar entre 0 e 1. Também dá para clicar na chave no desenho.");
    if (key == "position") return tr("0% = cursor no pino 1, 100% = no pino 3. Durante a simulação, clique ou use a roda do mouse sobre ele.");
    if (key == "x") return tr("0% = todo à esquerda (0 V no VRx), 50% = centro, 100% = todo à direita (tensão do +5V).");
    if (key == "y") return tr("0% = todo para baixo (0 V no VRy), 50% = centro, 100% = todo para cima (tensão do +5V).");
    if (key == "release") return tr("Volta ao centro: como o joystick de verdade, que tem mola. Fica onde soltar: bom para deixar um servo parado numa posição.");
    if (key == "distance") return tr("Do sensor até o obstáculo. Acima de 400 cm ele não ouve o eco: é como não ter nada na frente.");
    if (key == "celsius") return tr("O DHT11 mede de 0 a 50 °C, em graus inteiros.");
    if (key == "humidity") return tr("Umidade relativa do ar. O DHT11 mede de 20 a 90 %, em números inteiros.");
    if (key == "ambient") return tr("O que o termômetro do módulo mede, de -40 a 85 °C.");
    if (key == "pressure") return tr("Ao nível do mar são uns 1013 hPa, e caem perto de 12 hPa a cada 100 m de altura.");
    if (key == "lux") return tr("Sala à noite: uns 150 lx. Dia nublado: 1000 lx. Sol direto: 50000 lx.");
    if (key == "roll") return tr("Quanto a placa gira em volta do eixo X. Parada na mesa é 0°. O giroscópio sente enquanto você arrasta.");
    if (key == "pitch") return tr("Quanto a placa gira em volta do eixo Y. Parada na mesa é 0°. O giroscópio sente enquanto você arrasta.");
    if (key == "common") return tr("Catodo comum: o pino comum vai no GND e o segmento acende com o pino dele em nível alto. Anodo comum: o contrário, com o comum no positivo.");
    if (key == "screen") return tr("Só muda a aparência.");
    if (key == "address") return tr("Tem de ser o mesmo endereço que está no programa.");
    if (key == "color") return tr("Cada cor tem uma tensão direta típica (vermelho ~2 V, azul e branco ~3 V).");
    if (key == "bv") return tr("Tensão em que o diodo conduz ao contrário. Num zener é a tensão de regulação. 0 = sem ruptura.");
    if (key == "pins" || key == "pinsPerRow") return tr("O pino 1 fica no lugar e os outros entram ou saem embaixo, então os fios já feitos continuam certos.");
    if (key == "plug") return tr("Ligada: o conector alimenta o circuito, como se a fonte estivesse encaixada. Desligada: ele está vazio.");
    if (key == "wave") return tr("O sinal que o gerador faz. Os campos abaixo mudam conforme a escolha.");
    if (key == "phase") return tr("Adianta a onda, em graus: 90° é um quarto do período.");
    if (key == "width") return tr("Tempo no nível alto. Tem de caber no período (1 / frequência); o que passar é cortado.");
    if (key == "rise" || key == "fall") return tr("Quanto demora para ir de um nível ao outro. 0 = quase instantâneo.");
    if (key == "tau1" || key == "tau2") return tr("Depois de 1 τ o sinal andou 63% do caminho; depois de 5 τ, quase tudo.");
    if (key == "fmod") return tr("Frequência do sinal que modula. A outra frequência é a da portadora.");
    if (key == "depth") return tr("Quanto a amplitude varia: 100% vai de zero ao dobro.");
    if (key == "modindex") return tr("Desvio de frequência dividido pela frequência que modula. 0 = sem modulação.");
    if (key == "vbo") return tr("Acima desta tensão o DIAC dispara e passa a conduzir.");
    if (key == "rgk") return tr("Resistor interno entre gate e catodo: quanto menor, mais corrente de gate é preciso para disparar.");
    if (key == "ratio") return tr("10 = o secundário tem 1/10 da tensão do primário.");
    if (key == "rpm") return tr("Rotação do motor sem carga na tensão nominal. Com isso o app calcula o resto.");
    if (key == "vnom") return tr("Tensão de trabalho: a lâmpada acende com brilho total e o motor gira na rotação nominal.");
    if (key == "ke") return tr("Do datasheet: V por rad/s (igual a Kt em N·m/A). Ke = V / (rpm × 2π/60).");
    if (key == "km") return tr("Do datasheet: torque por ampère (N·m/A).");
    if (key == "j") return tr("Do datasheet: inércia do rotor em kg·m². Quanto maior, mais devagar acelera.");
    if (key == "b") return tr("Perda proporcional à velocidade, em N·m·s/rad.");
    if (key == "tload") return tr("Torque que a carga puxa contra o motor, em N·m. 0 = motor livre.");
    if (key == "pmin" || key == "pmax") return tr("Largura do pulso no pino SIG (servo comum: 1 ms = 0°, 2 ms = 180°, período de 20 ms).");
    if (key == "t60") return tr("Velocidade do servo (datasheet: \"0,1 s/60°\").");
    if (key == "poles") return tr("Quantos polos (N e S) o rotor tem; escolha à vontade. Passos por volta = 2 × polos × redução. 100 polos = 200 passos (1,8°, bipolar comum).");
    if (key == "gear") return tr("Redução até o eixo de saída: 1 = sem engrenagem. O 28BYJ-48 tem 16 polos e redução 64 = 2048 passos por volta.");
    if (key == "gain") return tr("Quanto a saída vale para cada unidade da entrada de controle.");
    if (key == "dropout") return tr("A entrada precisa ficar pelo menos isto acima da saída para regular.");
    if (!parameterEffect(key).isEmpty())
        return parameterEffect(key) + QStringLiteral(". ") + tr("Parâmetro do modelo SPICE. Começa no padrão do SPICE; troque pelo valor do datasheet "
                  "e salve na sua biblioteca.");
    return {};
}

QString UiText::notationHelp() {
    return tr("Pode encurtar: 10k · 4k7 · 2,2M · 100n · 1E-3. M é mega, m é mili.");
}

QString UiText::notationTable() {
    const std::tuple<QString, QString, QString> rows[] = {
        {QStringLiteral("G"), tr("giga (bilhão)"), QStringLiteral("1G = 1E9")},
        {QStringLiteral("M"), tr("mega (milhão)"), QStringLiteral("2,2M = 2,2E6")},
        {QStringLiteral("k"), tr("quilo (mil)"), QStringLiteral("10k = 10E3 · 4k7 = 4,7k")},
        {QStringLiteral("m"), tr("mili (milésimo)"), QStringLiteral("100m = 100E-3")},
        {QStringLiteral("u"), tr("micro (milionésimo)"), QStringLiteral("10u = 10E-6")},
        {QStringLiteral("n"), tr("nano (bilionésimo)"), QStringLiteral("100n = 100E-9")},
        {QStringLiteral("p"), tr("pico (trilionésimo)"), QStringLiteral("22p = 22E-12")},
    };
    QString html = QStringLiteral("<b>%1</b><table cellspacing='0' cellpadding='2'>").arg(tr("Valores curtos, em qualquer campo de número"));
    for (const auto& [letter, name, example] : rows)
        html += QStringLiteral("<tr><td><b>%1</b>&nbsp;&nbsp;</td><td>%2&nbsp;&nbsp;&nbsp;</td><td>%3</td></tr>").arg(letter, name, example);
    return html + QStringLiteral("</table>") + tr("Maiúscula importa: M é mega, m é mili. A unidade (Ω, F, V) é opcional.");
}

QString UiText::choiceName(const std::string& key, const std::string& option) {
    (void)key;
    if (option == "center") return tr("volta ao centro (mola)");
    if (option == "stay") return tr("fica onde soltar");
    if (option == "plugged") return tr("ligada");
    if (option == "unplugged") return tr("desligada");
    if (option == "red") return tr("vermelho");
    if (option == "green") return tr("verde");
    if (option == "blue") return tr("azul");
    if (option == "yellow") return tr("amarelo");
    if (option == "white") return tr("branco");
    if (option == "cathode") return tr("catodo comum");
    if (option == "anode") return tr("anodo comum");
    if (option == "lcd-blue") return tr("azul com letras brancas");
    if (option == "lcd-green") return tr("verde com letras pretas");
    if (option == "sine") return tr("seno");
    if (option == "square") return tr("quadrada");
    if (option == "triangle") return tr("triangular");
    if (option == "sawtooth") return tr("dente de serra");
    if (option == "sawdown") return tr("dente de serra invertida");
    if (option == "dc") return tr("DC (tensão contínua)");
    if (option == "cosine") return tr("cosseno");
    if (option == "pwm") return tr("PWM");
    if (option == "pulse") return tr("pulso (tempos à mão)");
    if (option == "step") return tr("degrau (sobe uma vez)");
    if (option == "exp") return tr("exponencial (uma vez)");
    if (option == "am") return tr("AM (modula a amplitude)");
    if (option == "fm") return tr("FM (modula a frequência)");
    if (option == "noise") return tr("ruído");
    return QString::fromStdString(option);
}

QString UiText::datasheetName(const std::string& key, const std::string& base) {
    const bool bjt = base == "npn" || base == "pnp";
    const bool fet = base == "nmos" || base == "pmos" || base == "njf" || base == "pjf";
    if (key == "vmax") return bjt ? tr("Vce máx.") : fet ? tr("Vds máx.") : tr("Vr máx.");
    if (key == "imax") return bjt ? tr("Ic máx.") : fet ? tr("Id máx.") : tr("If médio máx.");
    if (key == "pmax") return tr("Potência máx.");
    if (key == "tjmax") return tr("Junção máx.");
    if (key == "cjo") return tr("Capacitância");
    if (key == "trr") return tr("Recuperação (trr)");
    if (key == "vf") return tr("Tensão direta");
    if (key == "hfe") return tr("Ganho (hFE)");
    if (key == "vth") return base == "njf" || base == "pjf" ? tr("Vgs de corte") : tr("Limiar (Vth)");
    if (key == "rdson") return tr("RDS(on)");
    return QString::fromStdString(key);
}

QString UiText::duration(double seconds) {
    if (seconds < 60.0) return format(seconds, "s", 3);
    const auto total = qint64(seconds);
    const auto two = [](qint64 n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); };
    if (total < 3600) return QStringLiteral("%1 min %2 s").arg(total / 60).arg(two(total % 60));
    return QStringLiteral("%1 h %2 min %3 s").arg(total / 3600).arg(two(total / 60 % 60), two(total % 60));
}

QString UiText::pageName(const Schematic& s, int index) {
    const std::string& name = s.pages().at(index).name;
    return name.empty() ? tr("Folha %1").arg(index + 1) : QString::fromStdString(name);
}

QString UiText::noteSize(int width, int height, const DrawingSheet& sheet) {
    const QString steps = tr("%1 × %2 passos da grade").arg(width).arg(height);
    if (!sheet.shown) return steps;
    const auto mm = [&](int v) { return QLocale().toString(v * sheet.step, 'g', 5); };
    return steps + QLatin1Char('\n') + tr("%1 × %2 mm no papel").arg(mm(width), mm(height));
}

QString UiText::format(double value, const std::string& unit, int digits) {
    return QString::fromStdString(formatValue(value, unit, digits, Language::decimalPoint().toLatin1()));
}

QString UiText::generatorLabel(const Component& c) {
    auto shown = [&](const char* key, const char* unit) {
        return format(c.parameter(key).value_or(0.0), unit).remove(QLatin1Char(' '));
    };
    const auto waves = c.choices("wave");
    const auto i = std::size_t(c.parameter("wave").value_or(0.0));
    const std::string wave = i < waves.size() ? waves[i] : std::string("dc");
    if (wave == "dc") return shown("voltage", "V");
    QString text = shown("amplitude", "V");
    if (SignalWave::twoLevels(wave))
        text = c.parameter("low") == 0.0 ? shown("high", "V") : tr("%1 a %2").arg(shown("low", "V"), shown("high", "V"));
    if (SignalWave::periodic(wave)) text += QLatin1Char(' ') + shown("frequency", "Hz");
    if (wave == "pwm") text += QLatin1Char(' ') + shown("duty", "%");
    return text;
}

QString UiText::sensorValue(const std::string& key, double value) {
    if (key == "distance" && value > kUltrasonicReach) return tr("nada na frente");
    const QString number = QString::number(value, 'f', 0);
    if (key == "pressure") return number + QStringLiteral(" hPa");
    if (key == "lux") return number + QStringLiteral(" lx");
    if (key == "ambient") return number + QStringLiteral(" °C");
    if (key == "roll" || key == "pitch") return (key == "roll" ? QStringLiteral("X ") : QStringLiteral("Y ")) + number + QStringLiteral("°");
    return key == "distance" ? number + QStringLiteral(" cm") : key == "celsius" ? number + QStringLiteral(" °C") : number + QStringLiteral(" %");
}

QString UiText::valueText(const Component& c) {
    const std::string k = c.kindId();
    auto p = [&](const char* key) { return c.parameter(key).value_or(0.0); };
    if (k == "clock") return format(p("frequency"), "Hz");
    if (k == "mcu") return {};
    if (k == "lswitch") return p("state") == 1.0 ? QStringLiteral("1") : QStringLiteral("0");
    if (c.isDigital() || c.isInstrument()) return {};
    if (k == "resistor") return format(p("value"), "\xCE\xA9");
    if (k == "switch" || k == "button") return p("state") == 1.0 ? tr("fechada") : tr("aberta");
    if (k == "potentiometer") return QStringLiteral("%1 · %2%").arg(format(p("value"), "\xCE\xA9")).arg(p("position"));
    if (k == "joystick") return QStringLiteral("X %1% · Y %2%").arg(p("x")).arg(p("y"));
    if (isKeypadKind(k) || isSensorKind(k)) return {}; // the drawing shows them
    if (k == "capacitor") return format(p("value"), "F");
    if (k == "inductor") return format(p("value"), "H");
    if (k == "ecap") return format(p("value"), "F");
    if (k == "crystal") return format(p("frequency"), "Hz");
    if (k == "zener") return format(p("bv"), "V");
    if (k == "led") return choiceName("color", c.choices("color").at(std::size_t(p("color"))));
    if (k == "lamp") return QStringLiteral("%1 · %2").arg(format(p("vnom"), "V"), format(p("pnom"), "W"));
    if (k == "spdt") return p("state") == 1.0 ? tr("C–B") : tr("C–A");
    if (k == "regulator") return format(p("vout"), "V");
    if (k == "battery") return format(p("voltage"), "V");
    if (k == "conn-dc" || k == "conn-usbc") return p("plug") == 0.0 ? format(p("voltage"), "V") : tr("sem fonte");
    if (c.parameter("pins")) return p("pins") == 1.0 ? tr("1 pino") : tr("%1 pinos").arg(p("pins"));
    if (c.parameter("pinsPerRow")) return tr("2 × %1 pinos").arg(p("pinsPerRow"));
    if (k == "vgen" || k == "funcgen") {
        const std::string wave = c.choices("wave").at(std::size_t(p("wave")));
        const QString label = generatorLabel(c);
        // "PWM · 5V 1kHz 50%"; without the explanation in brackets.
        return wave == "dc" ? label : choiceName("wave", wave).section(QStringLiteral(" ("), 0, 0) + QStringLiteral(" · ") + label;
    }
    if (k == "vterm") return (p("voltage") > 0 ? QStringLiteral("+") : QString()) + format(p("voltage"), "V").remove(QLatin1Char(' '));
    if (k == "motor-dc") return QStringLiteral("%1 · %2 rpm").arg(format(p("vnom"), "V")).arg(p("rpm"));
    if (k == "motor-dcp") return format(p("r"), "\xCE\xA9");
    if (isSegmentKind(k)) return choiceName("common", c.choices("common").at(std::size_t(p("common"))));
    if (isBusModuleKind(k) || k == "oled12864" || k == "lcd1602i2c" || k == "lcd2004i2c")
        return QString::fromStdString(c.choices("address").at(std::size_t(p("address"))));
    if (k == "sdcard") return QStringLiteral("64 MB");
    if (k == "lcd1602" || k == "lcd2004") return kindName(k);
    if (k == "oled12864spi") return QStringLiteral("SPI");
    if (k == "tft240x320") return QStringLiteral("ILI9341");
    if (k == "tft128x160") return QStringLiteral("ST7735");
    if (k == "tft240x240") return QStringLiteral("ST7789");
    if (isLedMatrixKind(k)) return QStringLiteral("MAX7219");
    if (k == "servo") return QStringLiteral("%1°").arg(p("anglemax"));
    if (k == "stepper" || k == "stepper-uni") {
        const double steps = 2.0 * c.parameter("poles").value_or(0) * c.parameter("gear").value_or(1);
        return tr("%1 polos · %2 passos/volta").arg(p("poles")).arg(QString::number(steps, 'f', 0));
    }
    if (k == "transformer") return QStringLiteral("%1:1").arg(QString::number(p("ratio")).replace(QLatin1Char('.'), Language::decimalPoint()));
    if (k == "diac") return format(p("vbo"), "V");
    if (k == "vcvs" || k == "cccs") return QStringLiteral("×%1").arg(QString::number(p("gain")).replace(QLatin1Char('.'), Language::decimalPoint()));
    if (k == "vccs") return format(p("gain"), "S");
    if (k == "ccvs") return format(p("gain"), "\xCE\xA9");
    if (k == "opamp" || k == "scr" || k == "triac" || k == "bridge" || k == "pnp" || k == "pmos" || k == "njf" ||
        k == "pjf" || k == "schottky" || k == "diode" || k == "npn" || k == "nmos")
        return {};
    const char* u = k[0] == 'i' ? "A" : "V";
    if (k == "vdc" || k == "idc") return format(p("dc"), u);
    if (k == "vpulse" || k == "ipulse")
        return QStringLiteral("%1–%2 · %3")
            .arg(format(p("low"), ""), format(p("high"), u), format(p("frequency"), "Hz"));
    if (k == "vac" || k == "iac")
        return QStringLiteral("%1 · %2").arg(format(p("amplitude"), u), format(p("frequency"), "Hz"));
    return {};
}

namespace {
QString joinNames(const std::vector<std::string>& refs) {
    QStringList l;
    for (const auto& r : refs) l << QString::fromStdString(r);
    if (l.size() <= 1) return l.join(QString());
    const QString last = l.takeLast();
    return l.join(QStringLiteral(", ")) + UiText::tr(" e ") + last;
}

QString lcd(double v, char unit) {
    const double a = std::abs(v);
    const char* prefix = "";
    double scale = 1.0;
    if (a == 0.0 || a >= 1.0) { prefix = ""; scale = 1.0; }
    else if (a >= 1e-3) { prefix = "m"; scale = 1e3; }
    else if (a >= 1e-6) { prefix = "\xC2\xB5"; scale = 1e6; }
    else { prefix = "n"; scale = 1e9; }
    const double s = v * scale;
    const int decimals = std::abs(s) >= 100 ? 0 : std::abs(s) >= 10 ? 1 : 2;
    // Same decimal comma as UiText::format (pt-BR interface).
    return QString::number(s, 'f', decimals).replace(QLatin1Char('.'), Language::decimalPoint()) + QLatin1Char(' ') + QString::fromUtf8(prefix) + QLatin1Char(unit);
}
} // namespace

QString UiText::meterDisplay(const MeterReading& r) {
    if (r.overload) return QStringLiteral("OL");
    if (!r.value) return QStringLiteral("—");
    return lcd(*r.value, r.unit);
}

QString UiText::meterTitle(const MeterReading& r) {
    switch (r.issue) {
    case MeterIssue::None: return r.status == MeterStatus::Ok ? tr("Correto") : QString();
    case MeterIssue::AmmeterInParallel: return tr("Aviso: amperímetro em paralelo");
    case MeterIssue::AmmeterOnSource: return tr("Erro: curto na fonte, fusível aberto");
    case MeterIssue::FuseBlown: return tr("Erro: fusível de 500 mA aberto");
    case MeterIssue::VoltmeterInSeries: return tr("Erro de ligação: voltímetro em série");
    case MeterIssue::ReversedPolarity: return tr("Informação: polaridade invertida");
    case MeterIssue::OverRange: return tr("Fundo de escala excedido");
    case MeterIssue::NoReading: return tr("Sem leitura na análise AC");
    }
    return {};
}

QString UiText::meterMessage(const MeterReading& r) {
    const QString shown = meterDisplay(r);
    switch (r.issue) {
    case MeterIssue::None:
        if (r.status != MeterStatus::Ok) return {};
        return r.unit == 'A'
                   ? tr("Correto. O amperímetro está em série: mede a corrente do circuito quase sem mudá-la (0,05 Ω).")
                   : tr("Correto. O voltímetro está em paralelo: mede a tensão quase sem carregar o circuito (10 MΩ).");
    case MeterIssue::AmmeterInParallel: {
        QString t = tr("Aviso. O amperímetro tem ~0 Ω e curto-circuita %1. ").arg(joinNames(r.others));
        if (r.original)
            t += tr("A leitura de %1 não é a corrente do circuito original (%2). ").arg(shown, lcd(*r.original, 'A'));
        else
            t += tr("A leitura de %1 não é a corrente do circuito original. ").arg(shown);
        return t + tr("Leitura marcada como suspeita. Para medir corrente, abra o circuito e ligue o amperímetro em série.");
    }
    case MeterIssue::AmmeterOnSource:
        return tr("Erro de curto. O amperímetro está direto nos terminais de %1. O fusível do medidor (500 mA) abriu "
                  "e a leitura virou OL. Ligue o amperímetro em série com a carga, nunca sobre a fonte.")
            .arg(joinNames(r.others));
    case MeterIssue::FuseBlown:
        return tr("Erro. Passaram mais de 500 mA pelo amperímetro e o fusível do medidor abriu; a leitura virou OL. "
                  "Confira se ele não está em curto e ligue-o em série com uma carga.");
    case MeterIssue::VoltmeterInSeries: {
        QString t = tr("Erro de ligação. Com 10 MΩ em série, quase não passa corrente e o voltímetro lê a tensão da fonte. ");
        if (!r.others.empty())
            t += (r.others.size() == 1 ? tr("%1 fica sem queda, como se o circuito estivesse desligado. ")
                                       : tr("%1 ficam sem queda, como se o circuito estivesse desligado. "))
                     .arg(joinNames(r.others));
        if (r.circuitCurrent) t += tr("Corrente no circuito: %1. ").arg(lcd(*r.circuitCurrent, 'A'));
        return t + tr("Ligue o voltímetro em paralelo com o componente que quer medir.");
    }
    case MeterIssue::ReversedPolarity:
        return tr("Informação. A leitura vem com sinal negativo e o circuito segue normal. Num medidor analógico o "
                  "ponteiro encostaria no começo da escala. Para ler positivo, troque as pontas + e −.");
    case MeterIssue::OverRange:
        return tr("Fundo de escala excedido: a tensão passa de 1000 V e o display mostra OL.");
    case MeterIssue::NoReading:
        return tr("O multímetro mede DC: na análise AC ele não mostra leitura. Use Transitório ou Ponto de operação.");
    }
    return {};
}

} // namespace simc::ui

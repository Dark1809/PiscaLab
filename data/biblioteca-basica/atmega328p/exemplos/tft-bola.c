// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Display colorido TFT 128x160 (ST7735): uma bola quicando sobre faixas de cor.
//   SDA em PB3 (D11, MOSI), SCK em PB5 (D13), CS em PB2 (D10), A0 em PB1 (D9),
//   RST em PB0 (D8).
// Os sinais do display são de 3,3 V: aqui o ATmega328P também está em 3,3 V, e
// por isso roda a 8 MHz (o datasheet não garante 16 MHz com essa tensão).
// O chip não tem memória para uma cópia da tela (40 KB), então o programa só
// redesenha o quadrado em volta da bola.
// Compilado para 8 MHz.
#include <avr/io.h>
#include <util/delay.h>

#define COLOUR(r, g, b) ((uint16_t)((r) >> 3 << 11 | (g) >> 2 << 5 | (b) >> 3))

static const uint16_t stripes[] = {
    COLOUR(228, 60, 60), COLOUR(240, 150, 40), COLOUR(240, 215, 60), COLOUR(70, 180, 90),
    COLOUR(50, 140, 220), COLOUR(60, 80, 180), COLOUR(140, 80, 180), COLOUR(40, 40, 48),
};

static void byte(uint8_t value) {
    SPDR = value;
    while (!(SPSR & _BV(SPIF))) {}
}

static void command(uint8_t value) {
    PORTB &= ~_BV(PB1);                                  // A0 baixo: comando
    byte(value);
    PORTB |= _BV(PB1);                                   // A0 alto: dados
}

static void window(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1) {
    command(0x2A);
    byte(0); byte(x0); byte(0); byte(x1);                // colunas
    command(0x2B);
    byte(0); byte(y0); byte(0); byte(y1);                // linhas
    command(0x2C);                                       // e agora os pontos
}

static void dot(uint16_t colour) {
    byte(colour >> 8);
    byte(colour);
}

int main(void) {
    PORTB |= _BV(PB2);
    DDRB |= _BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3) | _BV(PB5);
    SPCR = _BV(SPE) | _BV(MSTR);
    SPSR = _BV(SPI2X);                                   // 4 MHz, o máximo a 8 MHz
    _delay_ms(5);
    PORTB |= _BV(PB0);                                   // solta o RST
    _delay_ms(120);
    PORTB &= ~_BV(PB2);                                  // CS baixo: é com este display
    command(0x11);                                       // acorda
    _delay_ms(120);
    command(0x3A); byte(0x05);                           // 16 bits por ponto
    command(0x36); byte(0xC0);                           // pinos em cima
    window(0, 0, 127, 159);
    for (uint8_t y = 0; y < 160; ++y)
        for (uint8_t x = 0; x < 128; ++x) dot(stripes[y / 20]);
    command(0x29);                                       // mostra
    int16_t x = 30, y = 40;
    int8_t dx = 3, dy = 2;
    for (;;) {
        window(x - 12, y - 12, x + 12, y + 12);
        for (int8_t j = -12; j <= 12; ++j) {
            const uint16_t behind = stripes[(uint8_t)(y + j) / 20];
            const uint8_t reach = 81 - j * j;            // raio de 9 pontos
            const uint8_t near = j >= -9 && j <= 9;
            for (int8_t i = -12; i <= 12; ++i) dot(near && (uint8_t)(i * i) <= reach ? 0xFFFF : behind);
        }
        x += dx;
        y += dy;
        if (x < 15 || x > 112) dx = -dx;
        if (y < 14 || y > 145) dy = -dy;
        _delay_ms(30);
    }
}

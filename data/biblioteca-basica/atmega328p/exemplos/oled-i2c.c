// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Display OLED 128x64 I2C: uma bola quicando embaixo do título.
//   SDA em PC4 (A4), SCL em PC5 (A5), endereço 0x3C.
// O programa desenha numa cópia da tela na memória (1024 bytes: cada byte são
// 8 pontos, um embaixo do outro) e manda a cópia inteira para o display.
// Compilado para 16 MHz.
#include <avr/io.h>
#include <string.h>
#include <util/delay.h>

static uint8_t screen[1024];

static const uint8_t title[] = {                         // 5 colunas por letra e um espaço
    0x7F, 0x09, 0x09, 0x09, 0x06, 0x00,  // P
    0x00, 0x44, 0x7D, 0x40, 0x00, 0x00,  // i
    0x48, 0x54, 0x54, 0x54, 0x20, 0x00,  // s
    0x38, 0x44, 0x44, 0x44, 0x20, 0x00,  // c
    0x20, 0x54, 0x54, 0x54, 0x78, 0x00,  // a
    0x7F, 0x40, 0x40, 0x40, 0x40, 0x00,  // L
    0x20, 0x54, 0x54, 0x54, 0x78, 0x00,  // a
    0x7F, 0x48, 0x44, 0x44, 0x38, 0x00,  // b
};

static const uint8_t setUp[] = {
    0xAE, 0xA8, 63, 0xD3, 0, 0x40, 0xA1, 0xC8, 0xDA, 0x12,
    0x81, 0xCF, 0xA4, 0xA6, 0xD5, 0x80,
    0x8D, 0x14,                                          // liga a fonte interna
    0x20, 0,                                             // escreve linha por linha
    0xAF,                                                // liga a tela
};

static void wait(void) { while (!(TWCR & _BV(TWINT))) {} }

static void byte(uint8_t value) {
    TWDR = value;
    TWCR = _BV(TWINT) | _BV(TWEN);
    wait();
}

static void start(uint8_t kind) {                        // 0x00 = comandos, 0x40 = desenho
    TWCR = _BV(TWINT) | _BV(TWSTA) | _BV(TWEN);
    wait();
    byte(0x3C << 1);
    byte(kind);
}

static void stop(void) { TWCR = _BV(TWINT) | _BV(TWSTO) | _BV(TWEN); }

static void show(void) {
    start(0x00);
    byte(0x21); byte(0); byte(127);                      // colunas 0 a 127
    byte(0x22); byte(0); byte(7);                        // as 8 faixas
    stop();
    start(0x40);
    for (uint16_t i = 0; i < sizeof screen; ++i) byte(screen[i]);
    stop();
}

static void dot(uint8_t x, uint8_t y) { screen[y / 8 * 128 + x] |= 1 << (y % 8); }

int main(void) {
    TWBR = 12;                                           // 400 kHz
    _delay_ms(20);
    start(0x00);
    for (uint8_t i = 0; i < sizeof setUp; ++i) byte(setUp[i]);
    stop();
    int8_t x = 20, y = 30, dx = 3, dy = 2;
    for (;;) {
        memset(screen, 0, sizeof screen);
        for (uint8_t i = 0; i < sizeof title; ++i)       // título com o dobro da largura
            screen[16 + 2 * i] = screen[17 + 2 * i] = title[i];
        for (uint8_t i = 0; i < 128; ++i) { dot(i, 12); dot(i, 63); }
        for (uint8_t i = 12; i < 64; ++i) { dot(0, i); dot(127, i); }
        for (int8_t j = -5; j <= 5; ++j)
            for (int8_t i = -5; i <= 5; ++i)
                if (i * i + j * j <= 28) dot((uint8_t)(x + i), (uint8_t)(y + j));
        show();
        x += dx;
        y += dy;
        if (x < 8 || x > 118) dx = -dx;
        if (y < 20 || y > 56) dy = -dy;
        _delay_ms(30);
    }
}

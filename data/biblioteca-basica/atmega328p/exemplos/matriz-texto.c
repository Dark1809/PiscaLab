// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Matriz de LED 32x8 (4 x MAX7219): um texto que corre da direita para a esquerda.
//   DIN em PB3 (D11, MOSI), CLK em PB5 (D13, SCK), CS em PB2 (D10).
// Cada MAX7219 recebe 16 bits: o número da linha e os 8 LEDs dela. Os quatro
// ficam em fila: os primeiros 16 bits vão parar no módulo da esquerda. Quando
// o CS sobe, todos mostram o que receberam.
// Compilado para 16 MHz.
#include <avr/io.h>
#include <util/delay.h>

static const uint8_t text[] = {                          // cada byte é uma coluna, o bit 0 em cima
    0x7F, 0x09, 0x09, 0x09, 0x06, 0x00,  // P
    0x44, 0x7D, 0x40, 0x00,              // i
    0x48, 0x54, 0x54, 0x54, 0x20, 0x00,  // s
    0x38, 0x44, 0x44, 0x44, 0x20, 0x00,  // c
    0x20, 0x54, 0x54, 0x54, 0x78, 0x00,  // a
    0x7F, 0x40, 0x40, 0x40, 0x40, 0x00,  // L
    0x20, 0x54, 0x54, 0x54, 0x78, 0x00,  // a
    0x7F, 0x48, 0x44, 0x44, 0x38, 0x00,  // b
    0x00, 0x0E, 0x1F, 0x3E, 0x7C, 0x3E, 0x1F, 0x0E,  // coração
};

static void byte(uint8_t value) {
    SPDR = value;
    while (!(SPSR & _BV(SPIF))) {}
}

static void all(uint8_t address, uint8_t value) {        // o mesmo comando nos quatro
    PORTB &= ~_BV(PB2);
    for (uint8_t i = 0; i < 4; ++i) {
        byte(address);
        byte(value);
    }
    PORTB |= _BV(PB2);
}

int main(void) {
    PORTB |= _BV(PB2);
    DDRB |= _BV(PB2) | _BV(PB3) | _BV(PB5);
    SPCR = _BV(SPE) | _BV(MSTR);                         // 4 MHz, modo 0
    all(0x0F, 0);                                        // sem teste
    all(0x09, 0);                                        // LEDs soltos, sem tabela de números
    all(0x0B, 7);                                        // usa as 8 linhas
    all(0x0A, 4);                                        // brilho, de 0 a 15
    for (uint8_t row = 1; row <= 8; ++row) all(row, 0);
    all(0x0C, 1);                                        // liga
    for (;;) {
        for (int16_t first = -32; first < (int16_t)sizeof text; ++first) {
            for (uint8_t row = 0; row < 8; ++row) {
                PORTB &= ~_BV(PB2);
                for (uint8_t module = 0; module < 4; ++module) {
                    uint8_t leds = 0;
                    for (uint8_t i = 0; i < 8; ++i) {
                        const int16_t at = first + 8 * module + i;
                        leds <<= 1;
                        if (at >= 0 && at < (int16_t)sizeof text && text[at] >> row & 1) leds |= 1;
                    }
                    byte(row + 1);
                    byte(leds);
                }
                PORTB |= _BV(PB2);
            }
            _delay_ms(50);
        }
    }
}

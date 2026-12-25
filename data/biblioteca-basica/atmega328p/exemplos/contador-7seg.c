// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Contador num display de 7 segmentos com 4 dígitos (catodo comum):
//   segmentos a, f, b em PC1, PC2, PC5 e e, d, c, g em PB5, PB4, PB3, PB2
//   dígitos   D1, D2, D3, D4 em PC0, PC3, PC4, PB1 (em 0 V o dígito acende)
// Só um dígito fica aceso por vez, 4 ms cada um. Como a troca é rápida, o
// olho vê os quatro acesos: é a multiplexação.
// Compilado para 16 MHz.
#include <avr/io.h>
#include <util/delay.h>

// Quais segmentos cada algarismo acende: bit 0 = a ... bit 6 = g.
static const uint8_t numbers[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

static void digitsOff(void) {
    PORTC |= _BV(PC0) | _BV(PC3) | _BV(PC4);
    PORTB |= _BV(PB1);
}

static void segments(uint8_t s) {
    PORTC &= ~(_BV(PC1) | _BV(PC2) | _BV(PC5));
    PORTB &= ~(_BV(PB2) | _BV(PB3) | _BV(PB4) | _BV(PB5));
    if (s & 0x01) PORTC |= _BV(PC1);                     // a
    if (s & 0x02) PORTC |= _BV(PC5);                     // b
    if (s & 0x04) PORTB |= _BV(PB3);                     // c
    if (s & 0x08) PORTB |= _BV(PB4);                     // d
    if (s & 0x10) PORTB |= _BV(PB5);                     // e
    if (s & 0x20) PORTC |= _BV(PC2);                     // f
    if (s & 0x40) PORTB |= _BV(PB2);                     // g
}

static void digitOn(uint8_t d) {
    if (d == 0) PORTC &= ~_BV(PC0);
    if (d == 1) PORTC &= ~_BV(PC3);
    if (d == 2) PORTC &= ~_BV(PC4);
    if (d == 3) PORTB &= ~_BV(PB1);
}

int main(void) {
    digitsOff();
    DDRC = 0x3F;
    DDRB = 0x3E;
    uint16_t count = 0;
    for (;;) {
        // 6 voltas de 16 ms: soma 1 cerca de 10 vezes por segundo.
        for (uint8_t turn = 0; turn < 6; ++turn) {
            uint16_t rest = count;
            uint8_t digit[4];
            for (uint8_t i = 4; i-- > 0; rest /= 10) digit[i] = rest % 10;
            for (uint8_t i = 0; i < 4; ++i) {
                digitsOff();
                segments(numbers[digit[i]]);
                digitOn(i);
                _delay_ms(4);
            }
        }
        count = count == 9999 ? 0 : count + 1;
    }
}

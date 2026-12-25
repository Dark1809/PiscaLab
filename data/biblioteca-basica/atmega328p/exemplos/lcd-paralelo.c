// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// LCD de texto 16x2 ligado direto nos pinos, com 4 fios de dados:
//   RS em PB1 (D9), E em PB2 (D10)
//   D4, D5, D6, D7 em PB3 (D11), PB4 (D12), PB5 (D13), PC0 (A0)
//   RW no GND (o programa só escreve)
// No Arduino seria: LiquidCrystal lcd(9, 10, 11, 12, 13, A0);
// Compilado para 16 MHz.
#include <avr/io.h>
#include <util/delay.h>

static void half(uint8_t value) {                        // 4 bits, D7 a D4
    PORTB = (PORTB & ~(_BV(PB3) | _BV(PB4) | _BV(PB5))) | ((value & 0x07) << PB3);
    if (value & 0x08) PORTC |= _BV(PC0);
    else PORTC &= ~_BV(PC0);
    PORTB |= _BV(PB2);                                   // pulso no E: o LCD lê
    _delay_us(1);
    PORTB &= ~_BV(PB2);
    _delay_us(50);
}

static void send(uint8_t value, uint8_t isText) {
    if (isText) PORTB |= _BV(PB1);
    else PORTB &= ~_BV(PB1);
    half(value >> 4);
    half(value & 0x0F);
}

static void command(uint8_t c) {
    send(c, 0);
    if (c < 4) _delay_ms(2);                             // limpar demora mais
}

static void print(const char* text) {
    while (*text) send((uint8_t)*text++, 1);
}

static void number(uint16_t value) {
    char text[6];
    uint8_t i = 5;
    text[5] = 0;
    do text[--i] = (char)('0' + value % 10);
    while (value /= 10);
    print(text + i);
}

int main(void) {
    DDRB |= _BV(PB1) | _BV(PB2) | _BV(PB3) | _BV(PB4) | _BV(PB5);
    DDRC |= _BV(PC0);
    _delay_ms(50);                                       // o LCD acorda devagar
    half(3);
    _delay_ms(5);
    half(3);
    half(3);
    half(2);                                             // daqui em diante, 4 fios
    command(0x28);                                       // 2 linhas
    command(0x0C);                                       // liga a tela
    command(0x01);                                       // limpa
    print("Oi, PiscaLab!");
    for (uint16_t seconds = 0;; ++seconds) {
        command(0x80 | 0x40);                            // começo da 2a linha
        print("Tempo: ");
        number(seconds);
        print(" s");
        _delay_ms(1000);
    }
}

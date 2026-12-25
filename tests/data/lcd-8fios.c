// SPDX-License-Identifier: CC0-1.0
// Test program: text LCD with 8 data wires on an ATmega328P at 16 MHz.
// RS PB1, E PB2, D0 PB3, D1 PB4, D2 PB5, D3 to D7 PC0 to PC4, RW on ground.
#include <avr/io.h>
#include <util/delay.h>

static void send(uint8_t value, uint8_t rs) {
    PORTB = (uint8_t)((value & 0x07) << 3 | (rs ? _BV(PB1) : 0));
    PORTC = value >> 3;
    PORTB |= _BV(PB2);
    _delay_us(1);
    PORTB &= ~_BV(PB2);
    _delay_us(50);
    if (!rs && value < 4) _delay_ms(2);
}

static void print(const char* text) {
    while (*text) send((uint8_t)*text++, 1);
}

int main(void) {
    DDRB = 0x3E;
    DDRC = 0x1F;
    _delay_ms(50);
    send(0x38, 0);
    _delay_ms(5);
    send(0x38, 0);
    send(0x0C, 0);
    send(0x01, 0);
    print("Oito fios 0123");
    send(0xC0, 0);
    print("D0 a D3 ok");
    for (;;) {}
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Blinks PB5 (pin 13 of the usual boards) and says "oi" on the serial port.
#define F_CPU 16000000UL
#include <avr/io.h>
#include <util/delay.h>

static void send(char c) {
    while (!(UCSR0A & (1 << UDRE0))) {}
    UDR0 = c;
}

int main(void) {
    UBRR0 = 103; // 9600 baud
    UCSR0B = 1 << TXEN0;
    DDRB |= 1 << PB5;
    send('o');
    send('i');
    for (;;) {
        PINB = 1 << PB5; // flips the pin
        _delay_ms(500);
    }
}

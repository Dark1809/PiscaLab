// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Pisca o LED do D13 (PB5) a cada 500 ms, avisa na serial e faz eco do que receber.
#define F_CPU 16000000UL
#define BAUD 9600
#include <avr/io.h>
#include <util/delay.h>
#include <util/setbaud.h>

static void putch(char c) {
    while (!(UCSR0A & _BV(UDRE0))) {}
    UDR0 = c;
}
static void print(const char *s) { while (*s) putch(*s++); }

int main(void) {
    UBRR0H = UBRRH_VALUE;
    UBRR0L = UBRRL_VALUE;
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);
    UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);
    DDRB |= _BV(PB5);
    print("Ola do ATmega328P simulado!\r\n");

    for (;;) {
        PORTB ^= _BV(PB5);
        print(PORTB & _BV(PB5) ? "LED ligado\r\n" : "LED desligado\r\n");
        for (int i = 0; i < 500; i++) {
            if (UCSR0A & _BV(RXC0)) putch(UDR0);
            _delay_ms(1);
        }
    }
}

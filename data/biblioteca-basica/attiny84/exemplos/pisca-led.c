// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Pisca o LED ligado no PB2 (pino 5 do ATtiny84) a cada 500 ms.
#define F_CPU 8000000UL
#include <avr/io.h>
#include <util/delay.h>

int main(void) {
    DDRB |= _BV(PB2);
    for (;;) {
        PORTB ^= _BV(PB2);
        _delay_ms(500);
    }
}

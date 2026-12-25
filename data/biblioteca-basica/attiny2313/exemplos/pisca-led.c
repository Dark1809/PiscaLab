// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Pisca o LED ligado no PB0 (pino 12 do ATtiny2313) a cada 500 ms.
#define F_CPU 8000000UL
#include <avr/io.h>
#include <util/delay.h>

int main(void) {
    DDRB |= _BV(PB0);
    for (;;) {
        PORTB ^= _BV(PB0);
        _delay_ms(500);
    }
}

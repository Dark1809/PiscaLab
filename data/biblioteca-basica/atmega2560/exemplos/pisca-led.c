// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Pisca o LED ligado no PB7 (pino 26 do ATmega2560) a cada 500 ms.
#define F_CPU 16000000UL
#include <avr/io.h>
#include <util/delay.h>

int main(void) {
    DDRB |= _BV(PB7);
    for (;;) {
        PORTB ^= _BV(PB7);
        _delay_ms(500);
    }
}

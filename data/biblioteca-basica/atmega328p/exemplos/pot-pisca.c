// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Potenciômetro em PC0 (A0): o ADC lê a tensão e o LED de PB5 (D13) pisca
// mais devagar quanto maior ela for (meio período de 50 ms a ~1,07 s).
#define F_CPU 16000000UL
#include <avr/io.h>
#include <util/delay.h>

static uint16_t readAdc0(void) {
    ADMUX = _BV(REFS0);                                  // referência AVCC, canal 0
    ADCSRA = _BV(ADEN) | _BV(ADSC) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
    while (ADCSRA & _BV(ADSC)) {}
    return ADC;                                          // 0 a 1023
}

int main(void) {
    DDRB |= _BV(PB5);
    for (;;) {
        PORTB ^= _BV(PB5);
        const uint16_t wait = 50 + readAdc0();
        for (uint16_t i = 0; i < wait; i++) _delay_ms(1);
    }
}

// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Joystick posicionando dois servos:
//   VRx do joystick em PC0 (A0) -> servo X em PB1 (D9)
//   VRy do joystick em PC1 (A1) -> servo Y em PB2 (D10)
//   SW  do joystick em PD2 (D2) -> apertado, leva os dois servos a 90 graus
// O Timer1 gera um pulso a cada 20 ms em cada servo: 1 ms = 0, 2 ms = 180 graus.
// Compilado para 16 MHz.
#include <avr/io.h>

static uint16_t readAdc(uint8_t channel) {
    ADMUX = _BV(REFS0) | channel;                        // referência AVCC
    ADCSRA = _BV(ADEN) | _BV(ADSC) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
    while (ADCSRA & _BV(ADSC)) {}
    return ADC;                                          // 0 a 1023
}

// 0 a 1023 vira 1000 a 2000 microssegundos; o Timer1 conta de 0,5 em 0,5.
static uint16_t pulse(uint16_t reading) {
    return 2000 + (uint16_t)((uint32_t)reading * 2000 / 1023);
}

int main(void) {
    DDRB |= _BV(PB1) | _BV(PB2);
    PORTD |= _BV(PD2);                                   // pull-up do botão
    ICR1 = 39999;                                        // período de 20 ms
    OCR1A = OCR1B = 3000;                                // começa em 90 graus
    TCCR1A = _BV(COM1A1) | _BV(COM1B1) | _BV(WGM11);     // PWM rápido até ICR1
    TCCR1B = _BV(WGM13) | _BV(WGM12) | _BV(CS11);        // clock / 8
    for (;;) {
        uint16_t x = 3000, y = 3000;
        if (PIND & _BV(PD2)) {                           // botão solto
            x = pulse(readAdc(0));
            y = pulse(readAdc(1));
        }
        while (!(TIFR1 & _BV(TOV1))) {}                  // espera começar um período
        TIFR1 = _BV(TOV1);
        OCR1A = x;
        OCR1B = y;
    }
}

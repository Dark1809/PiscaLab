// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Sensor de distância HC-SR04: TRIG em PB2 (D10) e ECHO em PB1 (D9). Manda a
// distância em centímetros pela serial (9600), e o LED em PB5 (D13) acende
// quando tem alguma coisa a menos de 10 cm.
// Compilado para 16 MHz.
#include <avr/io.h>
#include <stdio.h>
#include <util/delay.h>

static void print(const char* text) {
    for (; *text; ++text) {
        while (!(UCSR0A & _BV(UDRE0))) {}
        UDR0 = *text;
    }
}

// Duração do pulso no ECHO, em unidades de 4 us, ou 0 se ele não vier.
static uint16_t echo(void) {
    TCNT1 = 0;
    while (!(PINB & _BV(PB1)))
        if (TCNT1 > 1250) return 0;                      // 5 ms sem resposta
    TCNT1 = 0;
    while (PINB & _BV(PB1)) {}
    return TCNT1;
}

int main(void) {
    char text[24];
    UBRR0 = 103;                                         // 9600 baud
    UCSR0B = _BV(TXEN0);
    DDRB = _BV(PB5) | _BV(PB2);
    TCCR1B = _BV(CS11) | _BV(CS10);                      // Timer1 conta a cada 4 us
    for (;;) {
        PORTB |= _BV(PB2);                               // pulso de 10 us no TRIG
        _delay_us(10);
        PORTB &= ~_BV(PB2);
        const uint16_t time = echo();
        if (time == 0) {
            print("sem resposta do sensor\r\n");
        } else if (time > 58u * 400 / 4) {
            PORTB &= ~_BV(PB5);
            print("nada na frente\r\n");
        } else {
            const uint16_t cm = (time * 4 + 29) / 58;     // 58 us por centimetro
            if (cm < 10) PORTB |= _BV(PB5);
            else PORTB &= ~_BV(PB5);
            sprintf(text, "distancia:%u\r\n", cm);
            print(text);
        }
        _delay_ms(60);                                   // espera o eco anterior sumir
    }
}

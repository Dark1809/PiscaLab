// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Conversa entre dois chips, lado que envia: vinte vezes por segundo manda a
// leitura do potenciômetro (PC0, A0) pelo TX (PD1). O outro chip responde, e o
// LED de PB5 (D13) fica aceso enquanto as respostas chegam pelo RX (PD0).
#define F_CPU 16000000UL
#include <avr/io.h>
#include <util/delay.h>

static void escreve(const char *s) {
    for (; *s; s++) {
        while (!(UCSR0A & _BV(UDRE0))) {}
        UDR0 = *s;
    }
}

static void escreveNumero(uint16_t n) {
    char texto[6];
    uint8_t i = 5;
    texto[5] = 0;
    do {
        texto[--i] = '0' + n % 10;
        n /= 10;
    } while (n);
    escreve(texto + i);
}

static uint16_t lePotenciometro(void) {
    ADMUX = _BV(REFS0);                                  // referência AVCC, canal 0
    ADCSRA = _BV(ADEN) | _BV(ADSC) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
    while (ADCSRA & _BV(ADSC)) {}
    return ADC;                                          // 0 a 1023
}

int main(void) {
    uint8_t semResposta = 10;
    DDRB |= _BV(PB5);
    UBRR0 = 103;                                         // 9600 bits por segundo
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);
    for (;;) {
        escreve("pot:");
        escreveNumero(lePotenciometro());
        escreve("\n");
        if (semResposta < 10) semResposta++;
        for (uint8_t ms = 0; ms < 50; ms++) {
            while (UCSR0A & _BV(RXC0)) {                 // chegou uma letra
                if (UDR0 == '\n') semResposta = 0;       // o fim de uma resposta
            }
            _delay_ms(1);
        }
        if (semResposta < 5) PORTB |= _BV(PB5);
        else PORTB &= ~_BV(PB5);
    }
}

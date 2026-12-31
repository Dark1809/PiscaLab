// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Monitor serial: manda a leitura do potenciômetro (PC0, A0) e o limite, dez
// vezes por segundo. Digite um número de 0 a 1023 no monitor para mudar o
// limite. O LED de PB5 (D13) acende quando a leitura passa dele.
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
    uint16_t limite = 500, digitado = 0;
    uint8_t algarismos = 0;
    DDRB |= _BV(PB5);
    UBRR0 = 103;                                         // 9600 bits por segundo
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);
    escreve("Digite um limite de 0 a 1023 e aperte Enter\n");
    for (;;) {
        for (uint8_t ms = 0; ms < 100; ms++) {
            while (UCSR0A & _BV(RXC0)) {                 // chegou uma letra
                const char c = UDR0;
                if (c >= '0' && c <= '9') {
                    if (digitado < 1000) digitado = digitado * 10 + (c - '0');
                    algarismos++;
                } else if (algarismos) {                 // o fim da linha
                    limite = digitado > 1023 ? 1023 : digitado;
                    digitado = algarismos = 0;
                }
            }
            _delay_ms(1);
        }
        const uint16_t pot = lePotenciometro();
        if (pot > limite) PORTB |= _BV(PB5);
        else PORTB &= ~_BV(PB5);
        escreve("pot:");
        escreveNumero(pot);
        escreve(",limite:");
        escreveNumero(limite);
        escreve("\n");
    }
}

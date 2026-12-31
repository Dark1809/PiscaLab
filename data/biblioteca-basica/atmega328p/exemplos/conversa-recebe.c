// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Conversa entre dois chips, lado que recebe: cada linha "pot:512" que chega
// pelo RX (PD0) muda o brilho do LED de PB1 (D9), e a resposta "brilho:50%"
// volta pelo TX (PD1).
#define F_CPU 16000000UL
#include <avr/io.h>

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

int main(void) {
    uint16_t numero = 0;
    uint8_t algarismos = 0;
    DDRB |= _BV(PB1);
    TCCR1A = _BV(COM1A1) | _BV(WGM11);                   // PWM no pino PB1
    TCCR1B = _BV(WGM13) | _BV(WGM12) | _BV(CS10);        // rápido, até ICR1
    ICR1 = 1023;
    UBRR0 = 103;                                         // a mesma velocidade do outro: 9600
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);
    for (;;) {
        while (!(UCSR0A & _BV(RXC0))) {}                 // espera uma letra
        const char c = UDR0;
        if (c >= '0' && c <= '9') {
            if (numero < 1000) numero = numero * 10 + (c - '0');
            algarismos++;
        } else if (c == '\n') {                          // a linha acabou
            if (algarismos) {
                if (numero > 1023) numero = 1023;
                OCR1A = numero;
                escreve("brilho:");
                escreveNumero((uint32_t)numero * 100 / 1023);
                escreve("%\n");
            }
            numero = algarismos = 0;
        }
    }
}

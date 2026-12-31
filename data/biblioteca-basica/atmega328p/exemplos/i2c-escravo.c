// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Dois chips no mesmo I2C, lado que é chamado (escravo), no endereço 0x10.
// SDA em PC4 (A4) e SCL em PC5 (A5). O byte que chega é o brilho do LED de PD6
// (D6), e a resposta é o botão de PD2 (D2): 1 apertado, 0 solto.
#define F_CPU 16000000UL
#include <avr/interrupt.h>
#include <avr/io.h>

#define ENDERECO 0x10

ISR(TWI_vect) {
    switch (TWSR & 0xF8) {
    case 0x80: OCR0A = TWDR; break;                      // chegou um byte
    case 0xA8:                                           // o mestre quer ler
    case 0xB8: TWDR = PIND & _BV(PD2) ? 0 : 1; break;
    }
    TWCR = _BV(TWINT) | _BV(TWEA) | _BV(TWEN) | _BV(TWIE); // pronto para o próximo passo
}

int main(void) {
    DDRD |= _BV(PD6);
    PORTD |= _BV(PD2);                                   // pull-up do botão
    TCCR0A = _BV(COM0A1) | _BV(WGM01) | _BV(WGM00);      // PWM no pino PD6
    TCCR0B = _BV(CS01);
    TWAR = ENDERECO << 1;
    TWCR = _BV(TWEA) | _BV(TWEN) | _BV(TWIE);
    sei();
    for (;;) {}
}

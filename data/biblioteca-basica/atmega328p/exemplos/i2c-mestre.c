// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Dois chips no mesmo I2C, lado que manda (mestre). SDA em PC4 (A4) e SCL em
// PC5 (A5). Cinquenta vezes por segundo envia a leitura do potenciômetro
// (PC0, A0) para o endereço 0x10 e lê de volta o botão do outro chip, que
// acende o LED de PB5 (D13).
#define F_CPU 16000000UL
#include <avr/io.h>
#include <util/delay.h>

#define ESCRAVO 0x10

static void espera(void) { while (!(TWCR & _BV(TWINT))) {} }

static uint8_t manda(uint8_t b) {                        // 1 se o outro lado confirmou
    TWDR = b;
    TWCR = _BV(TWINT) | _BV(TWEN);
    espera();
    const uint8_t estado = TWSR & 0xF8;
    return estado == 0x18 || estado == 0x28 || estado == 0x40;
}

static uint8_t chama(uint8_t endereco, uint8_t leitura) {
    TWCR = _BV(TWINT) | _BV(TWSTA) | _BV(TWEN);
    espera();
    return manda(endereco << 1 | leitura);
}

static uint8_t recebe(uint8_t mais) {                    // mais = 0 no último byte
    TWCR = _BV(TWINT) | _BV(TWEN) | (mais ? _BV(TWEA) : 0);
    espera();
    return TWDR;
}

static void para(void) {
    TWCR = _BV(TWINT) | _BV(TWSTO) | _BV(TWEN);
    while (TWCR & _BV(TWSTO)) {}
}

int main(void) {
    DDRB |= _BV(PB5);
    TWBR = 72;                                           // 100 kHz
    ADMUX = _BV(REFS0) | _BV(ADLAR);                     // referência AVCC, canal 0, 8 bits em ADCH
    ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
    for (;;) {
        ADCSRA |= _BV(ADSC);
        while (ADCSRA & _BV(ADSC)) {}
        uint8_t botao = 0;
        if (chama(ESCRAVO, 0)) manda(ADCH);              // 0 a 255
        if (chama(ESCRAVO, 1)) botao = recebe(0);
        para();
        if (botao == 1) PORTB |= _BV(PB5);
        else PORTB &= ~_BV(PB5);
        _delay_ms(20);
    }
}

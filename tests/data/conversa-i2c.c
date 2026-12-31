// SPDX-License-Identifier: CC0-1.0
// Teste do I²C entre dois ATmega328P. O mestre (QUEM=1) grava 16 bytes no
// escravo (QUEM=2) e lê de volta com repetição de start. Resultados na EEPROM.
// avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os -DQUEM=1 ...
#include <avr/eeprom.h>
#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/delay.h>

#ifndef PULLUP
#define PULLUP 1
#endif
#define ESCRAVO 0x42

static uint8_t lugar;
static void anota(uint8_t v) { eeprom_write_byte((uint8_t*)(uint16_t)lugar++, v); }

#if QUEM == 1
static uint8_t passo(uint8_t controle) {
    TWCR = _BV(TWINT) | _BV(TWEN) | controle;
    while (!(TWCR & _BV(TWINT))) {}
    return TWSR & 0xF8;
}
static uint8_t manda(uint8_t b) {
    TWDR = b;
    return passo(0);
}
static void para(void) {
    TWCR = _BV(TWINT) | _BV(TWEN) | _BV(TWSTO);
    while (TWCR & _BV(TWSTO)) {}
}

int main(void) {
    if (PULLUP) PORTC |= _BV(PC4) | _BV(PC5);
    TWBR = 12; // 400 kHz
    _delay_ms(5);
    anota(passo(_BV(TWSTA)));                  // 0: 0x08
    anota(manda(0x30 << 1));                   // 1: 0x20, ninguém
    para();
    passo(_BV(TWSTA));
    anota(manda(ESCRAVO << 1));                // 2: 0x18
    anota(manda(0));                           // 3: 0x28, a posição
    for (uint8_t i = 0; i < 16; ++i) manda(i * 13);
    para();
    passo(_BV(TWSTA));
    manda(ESCRAVO << 1);
    manda(0);
    anota(passo(_BV(TWSTA)));                  // 4: 0x10
    anota(manda(ESCRAVO << 1 | 1));            // 5: 0x40
    uint8_t certos = 0, estado = 0;
    for (uint8_t i = 0; i < 16; ++i) {
        estado = passo(i < 15 ? _BV(TWEA) : 0);
        if (TWDR == (uint8_t)(i * 13 + 1)) ++certos;
    }
    anota(estado);                             // 6: 0x58
    para();
    anota(certos);                             // 7: 16
    for (;;) {}
}
#else
static volatile uint8_t mapa[16], onde, primeiro, paradas;
ISR(TWI_vect) {
    switch (TWSR & 0xF8) {
    case 0x60: primeiro = 1; break;            // chamado para receber
    case 0x80:
        if (primeiro) onde = TWDR;
        else mapa[onde++ & 15] = TWDR + 1;
        primeiro = 0;
        break;
    case 0xA0: ++paradas; break;               // stop, ou outro start
    case 0xA8:                                 // chamado para mandar
    case 0xB8:
        _delay_us(60);                         // o mestre espera
        TWDR = mapa[onde++ & 15];
        break;
    }
    TWCR = _BV(TWINT) | _BV(TWEA) | _BV(TWEN) | _BV(TWIE);
}
int main(void) {
    if (PULLUP) PORTC |= _BV(PC4) | _BV(PC5);
    TWAR = ESCRAVO << 1;
    TWCR = _BV(TWEA) | _BV(TWEN) | _BV(TWIE);
    sei();
    _delay_ms(50);
    anota(paradas);                            // 0: 2
    for (;;) {}
}
#endif

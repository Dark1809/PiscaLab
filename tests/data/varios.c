// SPDX-License-Identifier: CC0-1.0
// Several chips on the same wires, for tests/test_card.cpp. PD7 at GND makes the
// leader; the others have their number (1 to 5) on PD4 to PD6, where a wire to
// GND is a 0. Serial goes round in a ring: each one sends what came plus 1. On
// I2C (address 0x10 + number) and SPI (one select wire for each) every follower
// answers with the last byte and its number. The leader keeps it all in the EEPROM.
#define F_CPU 16000000UL
#include <avr/eeprom.h>
#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/delay.h>

static uint8_t number, last;

ISR(USART_RX_vect) { UDR0 = UDR0 + 1; }
ISR(SPI_STC_vect) { SPDR = SPDR ^ (number << 4); }
ISR(TWI_vect) {
    switch (TWSR & 0xF8) {
    case 0x80: last = TWDR; break;
    case 0xA8:
    case 0xB8: TWDR = last ^ (number << 4); break;
    }
    TWCR = _BV(TWINT) | _BV(TWEA) | _BV(TWEN) | _BV(TWIE);
}

static uint8_t step(uint8_t control) {
    TWCR = _BV(TWINT) | _BV(TWEN) | control;
    while (!(TWCR & _BV(TWINT))) {}
    return TWSR & 0xF8;
}

static uint8_t select(uint8_t who, uint8_t on) { // PB0, PB1, PC0, PC1, PC2
    volatile uint8_t *port = who < 3 ? &PORTB : &PORTC;
    const uint8_t mask = who < 3 ? _BV(who - 1) : _BV(who - 3);
    if (on) *port &= ~mask;
    else *port |= mask;
    return 0;
}

static uint8_t transfer(uint8_t b) {
    SPDR = b;
    while (!(SPSR & _BV(SPIF))) {}
    return SPDR;
}

int main(void) {
    PORTD |= 0xF0;
    _delay_us(200);
    number = PIND >> 4 & 7;
    UBRR0 = 0; // 1 Mbaud
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);
    if (PIND & _BV(PD7)) {
        UCSR0B |= _BV(RXCIE0);
        TWAR = (0x10 + number) << 1;
        TWCR = _BV(TWEA) | _BV(TWEN) | _BV(TWIE);
        DDRB |= _BV(PB4);
        SPCR = _BV(SPE) | _BV(SPIE);
        sei();
        for (;;) {}
    }
    DDRC = 7;
    PORTC = 7;
    DDRB = _BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3) | _BV(PB5);
    PORTB = _BV(PB0) | _BV(PB1) | _BV(PB2);
    SPCR = _BV(SPE) | _BV(MSTR); // 4 MHz
    TWBR = 12;                   // 400 kHz
    _delay_ms(1);
    UDR0 = 1;
    for (uint16_t i = 0; i < 1000 && !(UCSR0A & _BV(RXC0)); i++) _delay_us(1);
    eeprom_write_byte((uint8_t *)0, UCSR0A & _BV(RXC0) ? UDR0 : 0);
    for (uint8_t who = 1; who <= 5; who++) {
        uint8_t got = 0xFF;
        step(_BV(TWSTA));
        TWDR = (0x10 + who) << 1;
        if (step(0) == 0x18) {
            TWDR = who;
            step(0);
            step(_BV(TWSTA));
            TWDR = (0x10 + who) << 1 | 1;
            step(0);
            step(0);
            got = TWDR;
        }
        TWCR = _BV(TWINT) | _BV(TWSTO) | _BV(TWEN);
        eeprom_write_byte((uint8_t *)10 + who, got);
        select(who, 1);
        transfer(who + 8);
        _delay_us(10);
        eeprom_write_byte((uint8_t *)20 + who, transfer(0));
        select(who, 0);
    }
    for (;;) {}
}

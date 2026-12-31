// SPDX-License-Identifier: CC0-1.0
// An ATmega328P that answers an ESP32 by every wire, for
// tests/test_esp32_buses.cpp. Serial (38400, 8 bits, even parity): each byte plus
// 1. I2C at 0x11: the last byte changed with 0x10, then plus 1, plus 2.... SPI:
// each byte changed with 0x10, in the next one.
// avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os -s -o ecoa.elf ecoa.c &&
// avr-objcopy -O ihex ecoa.elf ecoa.hex
#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/delay.h>

static uint8_t last, count;

ISR(USART_RX_vect) { UDR0 = UDR0 + 1; }
ISR(SPI_STC_vect) { SPDR = SPDR ^ 0x10; }
ISR(TWI_vect) {
    switch (TWSR & 0xF8) {
    case 0x80: last = TWDR; break;
    case 0xA8: count = 0; // and the first byte
    // fall through
    case 0xB8:
        _delay_us(20); // holds the clock
        TWDR = (last ^ 0x10) + count++;
        break;
    }
    TWCR = _BV(TWINT) | _BV(TWEA) | _BV(TWEN) | _BV(TWIE);
}

int main(void) {
    UBRR0 = 25; // 38400
    UCSR0C = _BV(UPM01) | _BV(UCSZ01) | _BV(UCSZ00);
    UCSR0B = _BV(RXEN0) | _BV(TXEN0) | _BV(RXCIE0);
    TWAR = 0x11 << 1;
    TWCR = _BV(TWEA) | _BV(TWEN) | _BV(TWIE);
    DDRB |= _BV(PB4);
    SPCR = _BV(SPE) | _BV(SPIE);
    sei();
    for (;;) {}
}

// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab (test program, see tests/test_displays.cpp).
// I2C made with plain pin writes, as on the ATtiny85: SDA = PB0, SCL = PB2,
// open drain (the pins are only ever driven low). Sends a pattern to an OLED
// at 0x3C, reads one byte back and shows on PB1 whether all was acknowledged.
// avr-gcc -mmcu=attiny85 -DF_CPU=8000000UL -Os oled-bitbang.c
#include <avr/io.h>
#include <util/delay.h>

static uint8_t missed = 0;
static void sda(uint8_t v) { if (v) DDRB &= ~_BV(PB0); else DDRB |= _BV(PB0); _delay_us(2); }
static void scl(uint8_t v) { if (v) DDRB &= ~_BV(PB2); else DDRB |= _BV(PB2); _delay_us(2); }
static void start(void) { sda(1); scl(1); sda(0); scl(0); }
static void stop(void) { sda(0); scl(1); sda(1); }
static void put(uint8_t v) {
    for (uint8_t i = 0; i < 8; ++i, v <<= 1) { sda(v & 0x80); scl(1); scl(0); }
    sda(1);
    scl(1);
    if (PINB & _BV(PB0)) missed = 1;
    scl(0);
}
static uint8_t get(void) {
    uint8_t v = 0;
    sda(1);
    for (uint8_t i = 0; i < 8; ++i) { scl(1); v = v << 1 | (PINB & 1); scl(0); }
    sda(1); scl(1); scl(0);                              // no acknowledge
    return v;
}

int main(void) {
    static const uint8_t commands[] = {0x8D, 0x14, 0x20, 0, 0xA1, 0xC8, 0xAF, 0x21, 0, 127, 0x22, 0, 7};
    _delay_ms(5);
    start(); put(0x78); put(0);
    for (uint8_t i = 0; i < sizeof commands; ++i) put(commands[i]);
    stop();
    start(); put(0x78); put(0x40);
    for (uint16_t i = 0; i < 1024; ++i) put(i < 128 ? 0x0F : i % 128 == 5 ? 0xFF : 0);
    stop();
    start(); put(0x79);
    if (get() != 0) missed = 1;
    stop();
    DDRB |= _BV(PB1);
    if (!missed) PORTB |= _BV(PB1);
    for (;;) {}
}

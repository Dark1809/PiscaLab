// SPDX-License-Identifier: CC0-1.0
// Test program: the fuses are in the code (FUSES of avr-libc), and only an
// .elf carries them. avr-gcc -mmcu=atmega328p -DF_CPU=1000000UL -Os -s
#include <avr/io.h>
#include <util/delay.h>

FUSES = {.low = LFUSE_DEFAULT, .high = HFUSE_DEFAULT, .extended = EFUSE_DEFAULT};

int main(void) {
    DDRB = _BV(PB5) | _BV(PB6);
    for (;;) {
        PINB = _BV(PB5) | _BV(PB6);
        _delay_ms(50);
    }
}

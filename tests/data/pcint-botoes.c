// Test program for tests/test_phase8.cpp: two buttons to GND on PC2 (on) and
// PC3 (off), read by the pin change interrupt, and an LED on PD0.
// avr-gcc -mmcu=atmega328p -Os -o pcint-botoes.elf pcint-botoes.c && avr-objcopy -O ihex -R .eeprom pcint-botoes.elf pcint-botoes.hex
#define F_CPU 16000000UL
#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/delay.h>

int main(void) {
    DDRC = 0b00000000;
    PORTC = 0b00001100;
    DDRD = 0b11111111;
    PORTD = 0b00000000;
    PCICR = 0b00000010;
    PCMSK1 = 0b00001100;
    sei();
    for (;;) {}
}

ISR(PCINT1_vect) {
    if (!(PINC & (1 << 2))) PORTD |= 0b00000001;
    else if (!(PINC & (1 << 3))) PORTD &= 0b11111110;
    _delay_ms(10);
}

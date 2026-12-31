// SPDX-License-Identifier: CC0-1.0
// Teste do receptor da USART com TX e RX do mesmo ATmega328P ligados por um
// fio, e PB0 num segundo teste. Cada resultado vai para um byte da EEPROM.
// avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os ...
#include <avr/eeprom.h>
#include <avr/io.h>
#include <util/delay.h>

static uint8_t lugar;
static void anota(uint8_t v) { eeprom_write_byte((uint8_t*)(uint16_t)lugar++, v); }
static uint8_t erros(void) { return UCSR0A & (_BV(FE0) | _BV(DOR0) | _BV(UPE0)); }

int main(void) {
    UBRR0 = 1; // 500 mil bits por segundo
    // 9 bits, paridade ímpar, 2 paradas.
    UCSR0C = _BV(UPM01) | _BV(UPM00) | _BV(USBS0) | _BV(UCSZ01) | _BV(UCSZ00);
    UCSR0B = _BV(RXEN0) | _BV(TXEN0) | _BV(UCSZ02) | _BV(TXB80);
    _delay_ms(1);
    UDR0 = 0xA5;
    while (!(UCSR0A & _BV(RXC0))) {}
    anota(erros());                  // 0: 0
    anota(UCSR0B >> RXB80 & 1);      // 1: o nono bit, 1
    anota(UDR0);                     // 2: 0xA5
    // Cinco bytes sem ler nenhum: cabem dois, mais um esperando. O último
    // que chegou fica no lugar do que esperava, e DOR conta a perda.
    UCSR0B = 0;
    UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);
    _delay_ms(1);
    for (uint8_t i = 1; i <= 5; ++i) {
        while (!(UCSR0A & _BV(UDRE0))) {}
        UDR0 = i;
    }
    _delay_ms(1);
    anota(UDR0);                     // 3: 1
    anota(UDR0);                     // 4: 2
    anota(erros());                  // 5: DOR
    UDR0;
    // Um byte feito à mão no pino TX, com o bit de parada em 0.
    UCSR0B = _BV(RXEN0);
    DDRD |= _BV(PD1);
    PORTD |= _BV(PD1);
    _delay_ms(1);
    PORTD &= ~_BV(PD1);
    _delay_us(20);                   // dez bits em 0
    PORTD |= _BV(PD1);
    _delay_ms(1);
    anota(UCSR0A & _BV(RXC0) ? erros() : 0xEE); // 6: FE
    anota(UDR0);                     // 7: 0
    for (;;) {}
}

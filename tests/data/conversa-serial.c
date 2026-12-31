// SPDX-License-Identifier: CC0-1.0
// Teste da serial entre dois ATmega328P. Um pergunta (QUEM=1) e o outro
// devolve cada byte mais 1 (QUEM=2). VELOCIDADE é o valor de UBRR0 com U2X.
// avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os -DQUEM=1 -DVELOCIDADE=16 ...
#include <avr/eeprom.h>
#include <avr/io.h>
#include <util/delay.h>

static void envia(uint8_t b) {
    while (!(UCSR0A & _BV(UDRE0))) {}
    UDR0 = b;
}

static uint8_t recebe(uint8_t* erros) {
    while (!(UCSR0A & _BV(RXC0))) {}
    *erros |= UCSR0A & (_BV(FE0) | _BV(DOR0) | _BV(UPE0));
    return UDR0;
}

int main(void) {
    uint8_t erros = 0;
    UCSR0A = _BV(U2X0);
    UBRR0 = VELOCIDADE;
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);
#if QUEM == 1
    _delay_ms(5);
    uint16_t certos = 0;
    for (uint16_t i = 0; i < 64; ++i) {
        envia((uint8_t)(i * 7));
        if (recebe(&erros) == (uint8_t)(i * 7 + 1)) ++certos;
    }
    eeprom_write_byte((uint8_t*)0, (uint8_t)certos); // o teste lê aqui
    eeprom_write_byte((uint8_t*)1, erros);
    for (;;) {}
#else
    for (;;) envia((uint8_t)(recebe(&erros) + 1));
#endif
}

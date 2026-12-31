// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Cada clique no botão entre PD2 (D2) e o terra troca o LED de PB5 (D13), e o
// estado fica gravado na EEPROM: desligado e ligado de novo, o chip lembra.
#include <avr/eeprom.h>
#include <avr/io.h>
#include <util/delay.h>

#define ACESO ((uint8_t*)0) // endereço na EEPROM

static void led(uint8_t aceso) {
    if (aceso) PORTB |= _BV(PB5);
    else PORTB &= ~_BV(PB5);
}

int main(void) {
    DDRB |= _BV(PB5);   // PB5 é saída
    PORTD |= _BV(PD2);  // PD2 é entrada com pull-up
    uint8_t aceso = eeprom_read_byte(ACESO) == 1; // num chip novo vem 255
    led(aceso);
    for (;;) {
        if (PIND & _BV(PD2)) continue; // solto
        aceso = !aceso;
        led(aceso);
        eeprom_update_byte(ACESO, aceso);
        _delay_ms(20);                 // o contato do botão treme
        while (!(PIND & _BV(PD2))) {}  // espera soltar
        _delay_ms(20);
    }
}

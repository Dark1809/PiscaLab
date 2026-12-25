// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Botão entre PD2 (D2) e o terra, com o pull-up interno ligado: enquanto o
// botão estiver apertado, o LED de PB5 (D13) acende.
#include <avr/io.h>

int main(void) {
    DDRB |= _BV(PB5);   // PB5 é saída
    PORTD |= _BV(PD2);  // PD2 é entrada com pull-up
    for (;;) {
        if (PIND & _BV(PD2)) PORTB &= ~_BV(PB5); // solto: nível 1, LED apagado
        else PORTB |= _BV(PB5);                  // apertado: nível 0, LED aceso
    }
}

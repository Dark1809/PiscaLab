// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// O chip usa um cristal de 16 MHz (fuse baixo 0xFF) e pisca o LED de PB5 (D13)
// duas vezes por segundo. Cada clique no botão entre PD2 (D2) e o terra muda o
// divisor do clock, no registrador CLKPR: 1, 2, 4, 8 e volta. O programa é o
// mesmo, mas tudo fica mais lento, porque as contas de tempo são para 16 MHz.
// Compilado com F_CPU=16000000UL.
#include <avr/io.h>
#include <avr/power.h>
#include <util/delay.h>

int main(void) {
    uint8_t divisor = 0, solto = 1, tempo = 0;
    DDRB |= _BV(PB5);   // PB5 é saída
    PORTD |= _BV(PD2);  // PD2 é entrada com pull-up
    for (;;) {
        _delay_ms(10);
        if (++tempo == 25) {
            tempo = 0;
            PINB = _BV(PB5); // escrever 1 em PINB inverte o pino
        }
        const uint8_t agora = PIND & _BV(PD2) ? 1 : 0;
        if (solto && !agora) {
            divisor = (divisor + 1) & 3;
            // Duas escritas seguidas em CLKPR: primeiro 0x80, depois o divisor.
            clock_prescale_set((clock_div_t)divisor);
        }
        solto = agora;
    }
}

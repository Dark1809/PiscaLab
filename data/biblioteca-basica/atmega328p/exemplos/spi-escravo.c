// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Dois chips no SPI, lado que é chamado (escravo). MOSI em PB3 (D11), MISO em PB4
// (D12), SCK em PB5 (D13) e SS em PB2 (D10). O primeiro byte de cada conversa é o
// brilho do LED de PD6 (D6). A resposta sai no segundo: 1 com o botão de PD2 (D2)
// apertado, 0 com ele solto.
#define F_CPU 16000000UL
#include <avr/interrupt.h>
#include <avr/io.h>

static volatile uint8_t segundo;

ISR(SPI_STC_vect) {
    const uint8_t byte = SPDR;
    if (!segundo) {
        OCR0A = byte;
        SPDR = PIND & _BV(PD2) ? 0 : 1;                  // fica pronto para o próximo byte
    }
    segundo = !segundo;
}

ISR(PCINT0_vect) {
    if (PINB & _BV(PB2)) segundo = 0;                    // SS subiu: a conversa acabou
}

int main(void) {
    DDRB = _BV(PB4);                                     // só o MISO é saída
    DDRD = _BV(PD6);
    PORTD = _BV(PD2);                                    // pull-up do botão
    TCCR0A = _BV(COM0A1) | _BV(WGM01) | _BV(WGM00);      // PWM no pino PD6
    TCCR0B = _BV(CS01);
    PCICR = _BV(PCIE0);
    PCMSK0 = _BV(PCINT2);
    SPCR = _BV(SPE) | _BV(SPIE);                         // ligado, escravo
    sei();
    for (;;) {}
}

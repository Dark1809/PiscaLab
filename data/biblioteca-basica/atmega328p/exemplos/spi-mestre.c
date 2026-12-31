// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Dois chips no SPI, lado que manda (mestre). MOSI em PB3 (D11), MISO em PB4
// (D12), SCK em PB5 (D13) e SS em PB2 (D10). Cinquenta vezes por segundo envia a
// leitura do potenciômetro (PC0, A0) e, na mesma troca, recebe o botão do outro
// chip, que acende o LED de PD7 (D7).
#define F_CPU 16000000UL
#include <avr/io.h>
#include <util/delay.h>

static uint8_t troca(uint8_t byte) {                     // um byte vai enquanto outro vem
    SPDR = byte;
    while (!(SPSR & _BV(SPIF))) {}
    return SPDR;
}

int main(void) {
    DDRB = _BV(PB2) | _BV(PB3) | _BV(PB5);               // SS, MOSI e SCK são saídas
    PORTB = _BV(PB2);                                    // SS em 1: ninguém escolhido
    DDRD = _BV(PD7);
    SPCR = _BV(SPE) | _BV(MSTR) | _BV(SPR0);             // ligado, mestre, 1 MHz
    ADMUX = _BV(REFS0) | _BV(ADLAR);                     // referência AVCC, canal 0, 8 bits em ADCH
    ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
    for (;;) {
        ADCSRA |= _BV(ADSC);
        while (ADCSRA & _BV(ADSC)) {}
        PORTB &= ~_BV(PB2);                              // escolhe o escravo
        troca(ADCH);
        _delay_us(20);                                   // tempo para ele preparar a resposta
        const uint8_t botao = troca(0);
        PORTB |= _BV(PB2);
        if (botao == 1) PORTD |= _BV(PD7);
        else PORTD &= ~_BV(PD7);
        _delay_ms(20);
    }
}

// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// LCD de texto 16x2 com todos os 16 pinos em uso, com 8 fios de dados:
//   RS em PB0 (D8), RW em PB1 (D9), E em PB2 (D10)
//   D0 a D7 em PD0 a PD7 (D0 a D7 do Arduino)
// Com o RW no chip, o programa também lê o LCD: antes de cada comando ele
// espera o aviso de ocupado (D7) apagar, em vez de esperar um tempo fixo.
// Na segunda linha ele mostra o que leu de volta da memória do LCD.
// No Arduino seria: LiquidCrystal lcd(8, 9, 10, 0, 1, 2, 3, 4, 5, 6, 7);
// Compilado para 16 MHz.
#include <avr/io.h>
#include <util/delay.h>

#define RS PB0
#define RW PB1
#define E PB2

static uint8_t read(uint8_t isText) {
    uint8_t value;
    DDRD = 0;                                            // o LCD vai usar os fios
    PORTD = 0;
    if (isText) PORTB |= _BV(RS);
    else PORTB &= ~_BV(RS);
    PORTB |= _BV(RW);
    PORTB |= _BV(E);                                     // com E em 1, o LCD responde
    _delay_us(1);
    value = PIND;
    PORTB &= ~_BV(E);
    PORTB &= ~_BV(RW);
    DDRD = 0xFF;                                         // os fios voltam para o chip
    return value;
}

static void wait(void) {
    while (read(0) & 0x80) {}                            // D7 em 1: ocupado
}

static void write(uint8_t value, uint8_t isText) {
    if (isText) PORTB |= _BV(RS);
    else PORTB &= ~_BV(RS);
    PORTD = value;
    PORTB |= _BV(E);
    _delay_us(1);
    PORTB &= ~_BV(E);                                    // aqui o LCD lê os 8 fios
}

static void send(uint8_t value, uint8_t isText) {
    wait();
    write(value, isText);
}

static void print(const char* text) {
    while (*text) send((uint8_t)*text++, 1);
}

int main(void) {
    DDRB |= _BV(RS) | _BV(RW) | _BV(E);
    DDRD = 0xFF;
    _delay_ms(50);                                       // o LCD acorda devagar
    write(0x38, 0);                                      // 8 fios, 2 linhas
    _delay_ms(5);
    send(0x38, 0);
    send(0x0C, 0);                                       // liga a tela
    send(0x01, 0);                                       // limpa
    print("16 pinos");
    for (uint8_t count = 0;; ++count) {
        send(0x80 | 10, 0);
        send('0' + count / 10 % 10, 1);
        send('0' + count % 10, 1);
        send(0x80 | 0x40, 0);
        print("Lido: ");
        for (uint8_t i = 0; i < 10; ++i) {
            uint8_t letter;
            send(0x80 | (10 - 8 + i), 0);                // letra i + 2 da 1a linha
            wait();
            letter = read(1);
            send(0x80 | (0x46 + i), 0);
            send(letter, 1);
        }
        _delay_ms(1000);
    }
}

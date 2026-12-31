// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Teclado 4x4: linhas R1 a R4 em PC3 a PC0, colunas C1 a C4 em PB4 a PB1.
// Digite a senha 1234 e aperte #: o LED em PD2 acende. A tecla * apaga o que
// foi digitado. Cada tecla aparece no monitor serial (9600).
// Compilado para 16 MHz.
#include <avr/io.h>
#include <util/delay.h>
#include <string.h>

static const char keys[4][5] = {"123A", "456B", "789C", "*0#D"};

static void letter(char c) {
    while (!(UCSR0A & _BV(UDRE0))) {}
    UDR0 = c;
}

static void print(const char* text) {
    while (*text) letter(*text++);
}

// Uma linha de cada vez em 0; as outras ficam soltas. A coluna que aparece em
// 0 é a da tecla apertada.
static char scan(void) {
    for (uint8_t row = 0; row < 4; ++row) {
        DDRC = _BV(PC3 - row);
        _delay_us(5);
        for (uint8_t column = 0; column < 4; ++column)
            if (!(PINB & _BV(PB4 - column))) return keys[row][column];
    }
    return 0;
}

int main(void) {
    char typed[9] = "";
    uint8_t count = 0;
    UBRR0 = 103;
    UCSR0B = _BV(TXEN0);
    DDRD |= _BV(PD2);
    PORTB = _BV(PB4) | _BV(PB3) | _BV(PB2) | _BV(PB1);   // colunas com pull-up
    print("Digite a senha e aperte #\r\n");
    for (;;) {
        const char key = scan();
        if (!key) continue;
        _delay_ms(20);                                   // o contato treme um pouco
        if (scan() != key) continue;
        letter(key);
        if (key == '#') {
            if (!strcmp(typed, "1234")) {
                PORTD |= _BV(PD2);
                print(" senha certa\r\n");
            } else {
                PORTD &= ~_BV(PD2);
                print(" senha errada\r\n");
            }
            count = 0;
        } else if (key == '*') {
            print(" apagado\r\n");
            count = 0;
        } else if (count < 8) {
            typed[count++] = key;
        }
        typed[count] = 0;
        while (scan()) {}                                // espera soltar
        _delay_ms(20);
    }
}

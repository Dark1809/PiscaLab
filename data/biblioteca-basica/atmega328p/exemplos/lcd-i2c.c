// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// LCD de texto 16x2 com adaptador I2C: só dois fios, SDA em PC4 (A4) e SCL em
// PC5 (A5), e o endereço 0x27.
// O adaptador repassa cada byte para o LCD assim: bit 0 = RS, bit 1 = RW,
// bit 2 = E, bit 3 = luz de fundo, bits 4 a 7 = D4 a D7.
// Compilado para 16 MHz.
#include <avr/io.h>
#include <util/delay.h>

static void wait(void) { while (!(TWCR & _BV(TWINT))) {} }

static void start(uint8_t address) {
    TWCR = _BV(TWINT) | _BV(TWSTA) | _BV(TWEN);
    wait();
    TWDR = address << 1;
    TWCR = _BV(TWINT) | _BV(TWEN);
    wait();
}

static void byte(uint8_t value) {
    TWDR = value;
    TWCR = _BV(TWINT) | _BV(TWEN);
    wait();
}

static void stop(void) { TWCR = _BV(TWINT) | _BV(TWSTO) | _BV(TWEN); }

static void half(uint8_t value, uint8_t rs) {
    const uint8_t v = (value & 0xF0) | 0x08 | rs;
    start(0x27);
    byte(v | 0x04);                                      // E em 1
    byte(v);                                             // E em 0: o LCD lê
    stop();
    _delay_us(50);
}

static void send(uint8_t value, uint8_t rs) {
    half(value, rs);
    half(value << 4, rs);
}

static void command(uint8_t c) {
    send(c, 0);
    if (c < 4) _delay_ms(2);                             // limpar demora mais
}

static void print(const char* text) {
    while (*text) send((uint8_t)*text++, 1);
}

int main(void) {
    static const uint8_t heart[8] = {0x00, 0x0A, 0x1F, 0x1F, 0x0E, 0x04, 0x00, 0x00};
    TWBR = 72;                                           // 100 kHz
    _delay_ms(50);                                       // o LCD acorda devagar
    half(0x30, 0);
    _delay_ms(5);
    half(0x30, 0);
    half(0x30, 0);
    half(0x20, 0);                                       // daqui em diante, 4 fios
    command(0x28);                                       // 2 linhas
    command(0x40);                                       // desenho próprio: letra 0
    for (uint8_t i = 0; i < 8; ++i) send(heart[i], 1);
    command(0x0C);                                       // liga a tela
    command(0x01);                                       // limpa
    print("LCD com 2 fios ");
    send(0, 1);                                          // o coração
    for (uint8_t level = 0;; level = (level + 1) % 17) { // barra que enche
        command(0x80 | 0x40);
        for (uint8_t i = 0; i < 16; ++i) send(i < level ? 0xFF : ' ', 1);
        _delay_ms(150);
    }
}

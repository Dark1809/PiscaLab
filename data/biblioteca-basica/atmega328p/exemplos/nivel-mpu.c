// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Nível de bolha: o acelerômetro MPU6050 (0x68) diz para onde a placa está
// inclinada, e a bolha anda no OLED 128x64 (0x3C). Os dois usam os mesmos fios,
// SDA em PC4 (A4) e SCL em PC5 (A5). Os ângulos saem na serial, a 9600.
#define F_CPU 16000000UL
#include <avr/io.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <util/delay.h>

#define OLED 0x3C
#define MPU 0x68

static void espera(void) { while (!(TWCR & _BV(TWINT))) {} }

static uint8_t manda(uint8_t b) {                        // 1 se o outro lado confirmou
    TWDR = b;
    TWCR = _BV(TWINT) | _BV(TWEN);
    espera();
    const uint8_t estado = TWSR & 0xF8;
    return estado == 0x18 || estado == 0x28 || estado == 0x40;
}

static uint8_t chama(uint8_t endereco, uint8_t leitura) {
    TWCR = _BV(TWINT) | _BV(TWSTA) | _BV(TWEN);
    espera();
    return manda(endereco << 1 | leitura);
}

static uint8_t recebe(uint8_t mais) {                    // mais = 0 no último byte
    TWCR = _BV(TWINT) | _BV(TWEN) | (mais ? _BV(TWEA) : 0);
    espera();
    return TWDR;
}

static void para(void) {
    TWCR = _BV(TWINT) | _BV(TWSTO) | _BV(TWEN);
    while (TWCR & _BV(TWSTO)) {}
}

static void grava(uint8_t endereco, uint8_t registrador, uint8_t valor) {
    chama(endereco, 0);
    manda(registrador);
    manda(valor);
    para();
}

static void le(uint8_t endereco, uint8_t registrador, uint8_t *para_onde, uint8_t n) {
    chama(endereco, 0);
    manda(registrador);
    chama(endereco, 1);                                  // start de novo, agora para ler
    while (n--) *para_onde++ = recebe(n);
    para();
}

static uint8_t tela[1024];                               // cada byte são 8 pontos, um embaixo do outro

static const uint8_t preparo[] = {
    0xAE, 0xA8, 63, 0xD3, 0, 0x40, 0xA1, 0xC8, 0xDA, 0x12,
    0x81, 0xCF, 0xA4, 0xA6, 0xD5, 0x80,
    0x8D, 0x14,                                          // liga a fonte interna
    0x20, 0,                                             // escreve linha por linha
    0xAF,                                                // liga a tela
};

static void ponto(int16_t x, int16_t y) {
    if (x >= 0 && x < 128 && y >= 0 && y < 64) tela[y / 8 * 128 + x] |= 1 << (y % 8);
}

static void circulo(int16_t cx, int16_t cy, int16_t r, uint8_t cheio) {
    for (int16_t y = -r; y <= r; y++)
        for (int16_t x = -r; x <= r; x++) {
            const int16_t d = x * x + y * y;
            if (d <= r * r && (cheio || d > (r - 1) * (r - 1))) ponto(cx + x, cy + y);
        }
}

static void mostra(void) {
    chama(OLED, 0);
    manda(0x00);                                         // comandos
    manda(0x21); manda(0); manda(127);
    manda(0x22); manda(0); manda(7);
    para();
    chama(OLED, 0);
    manda(0x40);                                         // desenho
    for (uint16_t i = 0; i < sizeof tela; i++) manda(tela[i]);
    para();
}

static void escreve(const char *s) {
    for (; *s; s++) {
        while (!(UCSR0A & _BV(UDRE0))) {}
        UDR0 = *s;
    }
}

int main(void) {
    char texto[8];
    uint8_t b[6];
    UBRR0 = 103;                                         // 9600 bits por segundo
    UCSR0B = _BV(TXEN0);
    TWBR = 12;                                           // 400 kHz
    _delay_ms(20);
    chama(OLED, 0);
    manda(0x00);
    for (uint8_t i = 0; i < sizeof preparo; i++) manda(preparo[i]);
    para();
    grava(MPU, 0x6B, 0);                                 // o sensor começa dormindo: acorda
    for (;;) {
        le(MPU, 0x3B, b, 6);                             // aceleração em X, Y e Z
        const float x = (int16_t)(b[0] << 8 | b[1]), y = (int16_t)(b[2] << 8 | b[3]), z = (int16_t)(b[4] << 8 | b[5]);
        const int16_t rolagem = lround(atan2(y, z) * 57.2958);
        const int16_t arfagem = lround(atan2(-x, sqrt(y * y + z * z)) * 57.2958);
        memset(tela, 0, sizeof tela);
        circulo(64, 32, 31, 0);
        circulo(64, 32, 9, 0);
        // 1 g são 16384. A bolha vai para o lado mais alto.
        circulo(64 - (int16_t)(y / 16384 * 24), 32 + (int16_t)(x / 16384 * 24), 5, 1);
        mostra();
        escreve("x:");
        escreve(itoa(rolagem, texto, 10));
        escreve(",y:");
        escreve(itoa(arfagem, texto, 10));
        escreve("\n");
        _delay_ms(20);
    }
}

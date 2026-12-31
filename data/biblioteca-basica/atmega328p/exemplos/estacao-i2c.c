// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Três módulos nos mesmos dois fios, SDA em PC4 (A4) e SCL em PC5 (A5): relógio
// DS3231 (0x68), pressão e temperatura BMP280 (0x76) e LCD 16x2 (0x27).
// As contas do BMP280 são as do datasheet, com inteiros.
#define F_CPU 16000000UL
#include <avr/io.h>
#include <stdlib.h>
#include <util/delay.h>

#define LCD 0x27
#define RELOGIO 0x68
#define BMP 0x76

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

// --- LCD com adaptador I2C ---

static void metade(uint8_t valor, uint8_t rs) {
    const uint8_t v = (valor & 0xF0) | 0x08 | rs;
    chama(LCD, 0);
    manda(v | 0x04);
    manda(v);
    para();
    _delay_us(50);
}

static void envia(uint8_t valor, uint8_t rs) {
    metade(valor, rs);
    metade(valor << 4, rs);
}

static void comando(uint8_t c) {
    envia(c, 0);
    if (c < 4) _delay_ms(2);
}

static void escreve(const char *s) {
    while (*s) envia((uint8_t)*s++, 1);
}

static void iniciaLcd(void) {
    _delay_ms(50);
    metade(0x30, 0);
    _delay_ms(5);
    metade(0x30, 0);
    metade(0x30, 0);
    metade(0x20, 0);
    comando(0x28);
    comando(0x0C);
    comando(0x01);
}

// --- BMP280 ---

static uint8_t calibracao[24];
static int32_t sinal(uint8_t i) { return (int16_t)(calibracao[2 * i] | calibracao[2 * i + 1] << 8); }
static int32_t semSinal(uint8_t i) { return (uint16_t)(calibracao[2 * i] | calibracao[2 * i + 1] << 8); }

static int32_t ajuste;                                   // a temperatura entra na conta da pressão

static int16_t decimosDeGrau(int32_t adc) {
    const int32_t a = (((adc >> 3) - (semSinal(0) << 1)) * sinal(1)) >> 11;
    const int32_t d = (adc >> 4) - semSinal(0);
    ajuste = a + ((((d * d) >> 12) * sinal(2)) >> 14);
    return ((ajuste * 5 + 128) >> 8) / 10;
}

static uint16_t hectopascal(int32_t adc) {
    int32_t a = (ajuste >> 1) - 64000;
    int32_t b = (((a >> 2) * (a >> 2)) >> 11) * sinal(8);
    b += (a * sinal(7)) << 1;
    b = (b >> 2) + (sinal(6) << 16);
    a = (((sinal(5) * (((a >> 2) * (a >> 2)) >> 13)) >> 3) + ((sinal(4) * a) >> 1)) >> 18;
    a = ((32768 + a) * semSinal(3)) >> 15;
    if (a == 0) return 0;
    uint32_t p = ((uint32_t)(1048576 - adc) - (b >> 12)) * 3125;
    p = p < 0x80000000 ? (p << 1) / (uint32_t)a : p / (uint32_t)a * 2;
    a = (sinal(11) * (int32_t)(((p >> 3) * (p >> 3)) >> 13)) >> 12;
    b = ((int32_t)(p >> 2) * sinal(10)) >> 13;
    p += (a + b + sinal(9)) >> 4;
    return (p + 50) / 100;
}

static void doisAlgarismos(uint8_t bcd) {                // o relógio guarda 59 como 0x59
    envia('0' + (bcd >> 4), 1);
    envia('0' + (bcd & 15), 1);
}

int main(void) {
    char texto[8];
    uint8_t b[7];
    TWBR = 72;                                           // 100 kHz
    iniciaLcd();
    le(BMP, 0x88, calibracao, 24);
    grava(BMP, 0xF4, 0x27);                              // mede sem parar, uma amostra de cada
    for (;;) {
        le(RELOGIO, 0, b, 7);                            // segundos, minutos, horas, semana, dia, mês, ano
        comando(0x80);                                   // primeira linha
        doisAlgarismos(b[2]);
        envia(':', 1);
        doisAlgarismos(b[1]);
        envia(':', 1);
        doisAlgarismos(b[0]);
        escreve("   ");
        doisAlgarismos(b[4]);
        envia('/', 1);
        doisAlgarismos(b[5] & 0x1F);

        le(BMP, 0xF7, b, 6);
        const int32_t pressao = (int32_t)b[0] << 12 | (uint16_t)b[1] << 4 | b[2] >> 4;
        const int32_t calor = (int32_t)b[3] << 12 | (uint16_t)b[4] << 4 | b[5] >> 4;
        const int16_t t = decimosDeGrau(calor);
        comando(0xC0);                                   // segunda linha
        if (t < 0) envia('-', 1);
        escreve(itoa(abs(t) / 10, texto, 10));
        envia('.', 1);
        envia('0' + abs(t) % 10, 1);
        envia(0xDF, 1);                                  // o sinal de grau do LCD
        escreve("C  ");
        escreve(itoa(hectopascal(pressao), texto, 10));
        escreve("hPa   ");
        _delay_ms(100);
    }
}

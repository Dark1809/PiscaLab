// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// DHT11 com o DATA em PB1 (D9): mostra a temperatura e a umidade num LCD 16x2
// com adaptador I2C (SDA em PC4, SCL em PC5, endereço 0x27).
// Compilado para 16 MHz.
#include <avr/io.h>
#include <stdio.h>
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

// Espera o fio sair do nível `level` e devolve quanto demorou, em unidades de
// 0,5 us, ou 0 se passar de 100 us.
static uint8_t during(uint8_t level) {
    TCNT0 = 0;
    while (((PINB >> PB1) & 1) == level)
        if (TCNT0 > 200) return 0;
    return TCNT0 ? TCNT0 : 1;
}

// Lê os 5 bytes: umidade, 0, temperatura, 0 e a soma. Devolve 1 se deu certo.
static uint8_t readSensor(uint8_t* data) {
    DDRB |= _BV(PB1);                                    // fio em 0 por 20 ms: chama o sensor
    PORTB &= ~_BV(PB1);
    _delay_ms(20);
    DDRB &= ~_BV(PB1);                                   // solta o fio e escuta
    PORTB |= _BV(PB1);
    _delay_us(40);
    if (!during(0) || !during(1)) return 0;              // resposta: 80 us em 0 e 80 us em 1
    for (uint8_t i = 0; i < 40; ++i) {
        if (!during(0)) return 0;                        // cada bit começa com 50 us em 0
        const uint8_t high = during(1);                  // curto = 0, comprido = 1
        if (!high) return 0;
        data[i / 8] = (data[i / 8] << 1) | (high > 90);
    }
    return (uint8_t)(data[0] + data[1] + data[2] + data[3]) == data[4];
}

int main(void) {
    char text[24];
    uint8_t data[5];
    TCCR0B = _BV(CS01);                                  // Timer0 conta a cada 0,5 us
    TWBR = 72;                                           // 100 kHz
    _delay_ms(50);                                       // o LCD acorda devagar
    half(0x30, 0);
    _delay_ms(5);
    half(0x30, 0);
    half(0x30, 0);
    half(0x20, 0);                                       // daqui em diante, 4 fios
    command(0x28);                                       // 2 linhas
    command(0x0C);                                       // liga a tela
    command(0x01);                                       // limpa
    print("Lendo o DHT11...");
    for (;;) {
        _delay_ms(1200);                                 // o sensor mede uma vez por segundo
        const uint8_t ok = readSensor(data);
        command(0x80);
        if (ok) {
            sprintf(text, "Temp.:   %2u \xDF" "C  ", data[2]); // 0xDF = o grau do LCD
            print(text);
            command(0x80 | 0x40);
            sprintf(text, "Umidade: %2u %%   ", data[0]);
            print(text);
        } else {
            print("Sem resposta    ");
            command(0x80 | 0x40);
            print("do sensor       ");
        }
    }
}

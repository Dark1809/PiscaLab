// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Registrador de dados: duas vezes por segundo escreve no arquivo DADOS.CSV do
// cartão SD o tempo e a tensão do potenciômetro (PC0, A0). O LED de PD7 (D7)
// pisca a cada gravação e fica aceso se o cartão falhar. MOSI em PB3 (D11), MISO
// em PB4 (D12), SCK em PB5 (D13) e CS em PB2 (D10).
//
// No Arduino a biblioteca SD faz a parte do cartão e dos arquivos. Aqui está
// tudo à mostra, para um cartão formatado em FAT16.
#define F_CPU 16000000UL
#include <avr/io.h>
#include <stdlib.h>
#include <string.h>
#include <util/delay.h>

static uint8_t bloco[512];                               // o cartão só lê e grava blocos inteiros

// --- cartão ---

static uint8_t porBloco;                                 // cartões grandes contam blocos, não bytes

static uint8_t troca(uint8_t byte) {
    SPDR = byte;
    while (!(SPSR & _BV(SPIF))) {}
    return SPDR;
}

static void solta(void) {
    PORTB |= _BV(PB2);
    troca(0xFF);
}

static uint8_t comando(uint8_t numero, uint32_t valor) {
    PORTB &= ~_BV(PB2);
    for (uint16_t i = 0; i < 60000 && troca(0xFF) != 0xFF; i++) {} // ainda gravando
    troca(0x40 | numero);
    for (int8_t i = 24; i >= 0; i -= 8) troca(valor >> i);
    troca(numero == 0 ? 0x95 : numero == 8 ? 0x87 : 1);  // só estes dois conferem a soma
    uint8_t r = 0xFF;
    for (uint8_t i = 0; i < 10 && r & 0x80; i++) r = troca(0xFF);
    return r;
}

static uint8_t ligaCartao(void) {
    SPCR = _BV(SPE) | _BV(MSTR) | _BV(SPR1);             // devagar no começo: 250 kHz
    PORTB |= _BV(PB2);
    for (uint8_t i = 0; i < 10; i++) troca(0xFF);
    uint8_t r = 0xFF;
    for (uint8_t i = 0; i < 100 && r != 1; i++) {
        r = comando(0, 0);
        solta();
    }
    if (r != 1) return 0;
    const uint32_t novo = comando(8, 0x1AA) == 1 ? 0x40000000 : 0;
    for (uint8_t i = 0; i < 4; i++) troca(0xFF);
    solta();
    for (uint16_t i = 0; i < 1000 && r != 0; i++) {
        comando(55, 0);
        r = comando(41, novo);
        solta();
        _delay_ms(1);
    }
    if (r != 0) return 0;
    comando(58, 0);
    porBloco = troca(0xFF) & 0x40;
    solta();
    comando(16, 512);
    solta();
    SPCR = _BV(SPE) | _BV(MSTR);                         // 4 MHz
    return 1;
}

static uint8_t le(uint32_t n) {
    uint8_t ok = comando(17, porBloco ? n : n << 9) == 0;
    uint16_t espera = 0;
    while (ok && troca(0xFF) != 0xFE)
        if (++espera == 0) ok = 0;
    for (uint16_t i = 0; ok && i < 512; i++) bloco[i] = troca(0xFF);
    troca(0xFF);                                         // a soma, que não conferimos
    troca(0xFF);
    solta();
    return ok;
}

static uint8_t grava(uint32_t n) {
    uint8_t ok = comando(24, porBloco ? n : n << 9) == 0;
    if (ok) {
        troca(0xFE);
        for (uint16_t i = 0; i < 512; i++) troca(bloco[i]);
        troca(0xFF);
        troca(0xFF);
        ok = (troca(0xFF) & 0x1F) == 5;
    }
    solta();
    return ok;
}

// --- arquivo, em FAT16 ---

static uint32_t tabela, raiz, dados;                     // primeiro bloco de cada parte
static uint16_t blocosTabela;
static uint8_t copias, porGrupo;                         // um grupo (cluster) são alguns blocos
static uint32_t entrada, tamanho;                        // onde o arquivo está na raiz, e quantos bytes tem
static uint16_t posicao, grupo;                          // grupo: o último do arquivo

static uint16_t dois(uint16_t i) { return bloco[i] | bloco[i + 1] << 8; }
static uint32_t quatro(uint16_t i) { return dois(i) | (uint32_t)dois(i + 2) << 16; }
static void poe(uint16_t i, uint16_t v) { bloco[i] = v, bloco[i + 1] = v >> 8; }

static uint8_t abre(const char *nome) {                  // 8 letras e mais 3, com espaços no lugar vazio
    if (!le(0)) return 0;
    const uint32_t inicio = quatro(454);                 // a primeira partição
    if (!le(inicio) || dois(11) != 512) return 0;
    porGrupo = bloco[13];
    copias = bloco[16];
    blocosTabela = dois(22);
    if (!blocosTabela) return 0;                         // é FAT32
    tabela = inicio + dois(14);
    raiz = tabela + (uint32_t)copias * blocosTabela;
    dados = raiz + dois(17) / 16;
    uint32_t livre = 0;
    uint16_t lugar = 0;
    uint8_t fim = 0;
    for (uint32_t b = raiz; b < dados && !fim; b++) {
        if (!le(b)) return 0;
        for (uint16_t i = 0; i < 512 && !fim; i += 32) {
            if (!livre && (bloco[i] == 0 || bloco[i] == 0xE5)) livre = b, lugar = i;
            if (bloco[i] == 0) fim = 1;
            if (memcmp(bloco + i, nome, 11)) continue;
            entrada = b;                                 // já existe: continua no fim dele
            posicao = i;
            grupo = dois(i + 26);
            tamanho = quatro(i + 28);
            while (grupo) {
                if (!le(tabela + grupo / 256)) return 0;
                const uint16_t outro = dois(grupo % 256 * 2);
                if (outro >= 0xFFF8) break;
                grupo = outro;
            }
            return 1;
        }
    }
    if (!livre || !le(livre)) return 0;
    entrada = livre;
    posicao = lugar;
    memset(bloco + lugar, 0, 32);
    memcpy(bloco + lugar, nome, 11);
    bloco[lugar + 11] = 0x20;
    poe(lugar + 24, 46 << 9 | 1 << 5 | 1);               // sem relógio: 1 de janeiro de 2026
    return grava(livre);
}

static uint8_t liga(uint16_t qual, uint16_t valor) {     // escreve nas cópias da tabela
    if (!le(tabela + qual / 256)) return 0;
    poe(qual % 256 * 2, valor);
    for (uint8_t c = 0; c < copias; c++)
        if (!grava(tabela + (uint32_t)c * blocosTabela + qual / 256)) return 0;
    return 1;
}

static uint8_t cresce(void) {                            // mais um grupo no fim do arquivo
    for (uint16_t b = 0; b < blocosTabela; b++) {
        if (!le(tabela + b)) return 0;
        for (uint16_t i = 0; i < 256; i++) {
            if (dois(i * 2)) continue;
            const uint16_t novo = b * 256 + i;
            if (!liga(novo, 0xFFFF)) return 0;
            if (grupo && !liga(grupo, novo)) return 0;
            if (!grupo) {
                if (!le(entrada)) return 0;
                poe(posicao + 26, novo);
                if (!grava(entrada)) return 0;
            }
            grupo = novo;
            return 1;
        }
    }
    return 0;                                            // cartão cheio
}

static uint8_t escreve(const char *s) {
    while (*s) {
        const uint16_t noBloco = tamanho % 512;
        const uint8_t qual = tamanho / 512 % porGrupo;
        if (noBloco == 0 && qual == 0 && !cresce()) return 0;
        const uint32_t b = dados + (uint32_t)(grupo - 2) * porGrupo + qual;
        if (noBloco && !le(b)) return 0;
        for (uint16_t i = noBloco; i < 512 && *s; i++, tamanho++) bloco[i] = *s++;
        if (!grava(b)) return 0;
    }
    if (!le(entrada)) return 0;                          // por último, o tamanho novo
    poe(posicao + 28, tamanho);
    poe(posicao + 30, tamanho >> 16);
    return grava(entrada);
}

int main(void) {
    DDRB = _BV(PB2) | _BV(PB3) | _BV(PB5);
    PORTB = _BV(PB2) | _BV(PB4);
    DDRD = _BV(PD7);
    ADMUX = _BV(REFS0);
    ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
    uint8_t ok = ligaCartao() && abre("DADOS   CSV");
    if (ok && tamanho == 0) ok = escreve("segundos;volts\n");
    for (uint16_t meios = 0; ok; meios++) {
        ADCSRA |= _BV(ADSC);
        while (ADCSRA & _BV(ADSC)) {}
        const uint16_t centesimos = ((uint32_t)ADC * 500 + 512) / 1024;
        char linha[24], *p = linha;
        utoa(meios / 2, p, 10);
        p += strlen(p);
        *p++ = ',';
        *p++ = meios & 1 ? '5' : '0';
        *p++ = ';';
        *p++ = '0' + centesimos / 100;
        *p++ = ',';
        *p++ = '0' + centesimos / 10 % 10;
        *p++ = '0' + centesimos % 10;
        *p++ = '\n';
        *p = 0;
        PORTD |= _BV(PD7);
        ok = escreve(linha);
        _delay_ms(100);
        PORTD &= ~_BV(PD7);
        _delay_ms(390);
    }
    PORTD |= _BV(PD7);
    for (;;) {}
}

// SPDX-License-Identifier: CC0-1.0
// Display OLED 128x64 em I2C: SDA no GPIO21, SCL no GPIO22, endereço 0x3C.
// Mostra o título e conta os segundos com números grandes.
#include <Wire.h>

const int ENDERECO = 0x3C;
uint8_t tela[1024];  // cópia da tela: cada byte são 8 pontos, um embaixo do outro

const uint8_t TITULO[] = {  // 5 colunas por letra e um espaço
  0x7F, 0x09, 0x09, 0x09, 0x06, 0x00,  // P
  0x00, 0x44, 0x7D, 0x40, 0x00, 0x00,  // i
  0x48, 0x54, 0x54, 0x54, 0x20, 0x00,  // s
  0x38, 0x44, 0x44, 0x44, 0x20, 0x00,  // c
  0x20, 0x54, 0x54, 0x54, 0x78, 0x00,  // a
  0x7F, 0x40, 0x40, 0x40, 0x40, 0x00,  // L
  0x20, 0x54, 0x54, 0x54, 0x78, 0x00,  // a
  0x7F, 0x48, 0x44, 0x44, 0x38, 0x00,  // b
};

// Quais traços cada algarismo acende, como num display de 7 segmentos.
const uint8_t NUMEROS[] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

void comando(uint8_t c) {
  Wire.beginTransmission(ENDERECO);
  Wire.write(0x00);  // o próximo byte é um comando
  Wire.write(c);
  Wire.endTransmission();
}

void ligaTela() {
  const uint8_t lista[] = {0xAE, 0xA8, 63, 0xD3, 0, 0x40, 0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF,
                           0xA4, 0xA6, 0xD5, 0x80, 0x8D, 0x14, 0x20, 0, 0xAF};
  for (uint8_t c : lista) comando(c);
}

void mostra() {  // manda a cópia para o display
  const uint8_t inteira[] = {0x21, 0, 127, 0x22, 0, 7};
  for (uint8_t c : inteira) comando(c);
  for (int i = 0; i < 1024; i += 64) {
    Wire.beginTransmission(ENDERECO);
    Wire.write(0x40);  // daqui em diante é desenho
    Wire.write(tela + i, 64);
    Wire.endTransmission();
  }
}

void retangulo(int x, int y, int largura, int altura) {
  for (int j = y; j < y + altura; j++)
    for (int i = x; i < x + largura; i++) tela[j / 8 * 128 + i] |= 1 << (j % 8);
}

void algarismo(int x, int n) {  // 18 pontos de largura, 40 de altura
  uint8_t s = NUMEROS[n];
  if (s & 0x01) retangulo(x + 2, 20, 14, 4);
  if (s & 0x02) retangulo(x + 14, 22, 4, 18);
  if (s & 0x04) retangulo(x + 14, 40, 4, 18);
  if (s & 0x08) retangulo(x + 2, 56, 14, 4);
  if (s & 0x10) retangulo(x, 40, 4, 18);
  if (s & 0x20) retangulo(x, 22, 4, 18);
  if (s & 0x40) retangulo(x + 2, 38, 14, 4);
}

void setup() {
  Wire.begin(21, 22);  // SDA, SCL
  Wire.setClock(400000);
  ligaTela();
}

void loop() {
  unsigned long segundos = millis() / 1000;
  memset(tela, 0, sizeof tela);
  for (int i = 0; i < (int)sizeof TITULO; i++) tela[16 + 2 * i] = tela[17 + 2 * i] = TITULO[i];
  for (int i = 3; i >= 0; i--) {
    algarismo(16 + 26 * i, segundos % 10);
    segundos /= 10;
  }
  mostra();
  delay(100);
}

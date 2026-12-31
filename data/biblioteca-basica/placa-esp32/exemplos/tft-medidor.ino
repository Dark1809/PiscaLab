// SPDX-License-Identifier: CC0-1.0
// Display colorido TFT 240x320 (ILI9341) em SPI, com um potenciômetro no GPIO34:
// a barra e o número mostram a tensão do pino.
//   SCK no GPIO18, MOSI no GPIO23, CS no GPIO5, DC no GPIO17, RST no GPIO16.
// Aqui os comandos vão direto para o display, para ver como ele funciona. As
// bibliotecas prontas (Adafruit_ILI9341, TFT_eSPI) mandam estes mesmos comandos.
#include <SPI.h>

const int CS = 5, DC = 17, RST = 16, POT = 34;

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

uint16_t cor(int r, int g, int b) {  // 5 bits de vermelho, 6 de verde e 5 de azul
  return r >> 3 << 11 | g >> 2 << 5 | b >> 3;
}

const uint16_t FUNDO = cor(16, 20, 32), BRANCO = 0xFFFF, CINZA = cor(48, 56, 72);

void comando(uint8_t c) {
  digitalWrite(DC, LOW);  // DC baixo: o byte é um comando
  SPI.transfer(c);
  digitalWrite(DC, HIGH);
}

void retangulo(int x, int y, int largura, int altura, uint16_t c) {
  if (largura <= 0 || altura <= 0) return;
  comando(0x2A);  // primeira e última coluna
  SPI.transfer16(x);
  SPI.transfer16(x + largura - 1);
  comando(0x2B);  // primeira e última linha
  SPI.transfer16(y);
  SPI.transfer16(y + altura - 1);
  comando(0x2C);  // e agora os pontos
  uint8_t dois[] = {uint8_t(c >> 8), uint8_t(c)};
  SPI.writePattern(dois, 2, largura * altura);
}

void algarismo(int x, int y, int n) {  // 40 pontos de largura, 80 de altura
  uint8_t s = NUMEROS[n];
  retangulo(x + 4, y, 32, 8, s & 0x01 ? BRANCO : FUNDO);
  retangulo(x + 32, y + 6, 8, 32, s & 0x02 ? BRANCO : FUNDO);
  retangulo(x + 32, y + 42, 8, 32, s & 0x04 ? BRANCO : FUNDO);
  retangulo(x + 4, y + 72, 32, 8, s & 0x08 ? BRANCO : FUNDO);
  retangulo(x, y + 42, 8, 32, s & 0x10 ? BRANCO : FUNDO);
  retangulo(x, y + 6, 8, 32, s & 0x20 ? BRANCO : FUNDO);
  retangulo(x + 9, y + 36, 22, 8, s & 0x40 ? BRANCO : FUNDO);
}

void setup() {
  pinMode(CS, OUTPUT);
  pinMode(DC, OUTPUT);
  pinMode(RST, OUTPUT);
  digitalWrite(CS, HIGH);
  digitalWrite(RST, LOW);
  delay(1);
  digitalWrite(RST, HIGH);
  delay(120);
  SPI.begin(18, -1, 23);  // SCK, MISO (não usado), MOSI
  SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  digitalWrite(CS, LOW);  // só há este display no SPI
  comando(0x11);          // acorda
  delay(120);
  comando(0x3A);
  SPI.transfer(0x55);  // 16 bits por ponto
  comando(0x36);
  SPI.transfer(0x48);  // pinos em cima, cores na ordem deste vidro
  retangulo(0, 0, 240, 320, FUNDO);
  for (int i = 0; i < (int)sizeof TITULO; i++)
    for (int j = 0; j < 8; j++)
      if (TITULO[i] >> j & 1) retangulo(24 + 4 * i, 24 + 4 * j, 4, 4, cor(255, 190, 60));
  retangulo(20, 230, 200, 40, CINZA);
  retangulo(77, 172, 8, 8, BRANCO);  // a vírgula
  comando(0x29);                     // mostra
}

void loop() {
  static int antes = 0;
  int milivolts = analogReadMilliVolts(POT);
  int barra = constrain(map(milivolts, 0, 3300, 0, 200), 0, 200);
  // Só o pedaço que mudou: é assim que a tela não pisca.
  for (int i = antes; i < barra; i++) retangulo(20 + i, 230, 1, 40, cor(40 + i, 220 - i, 60));
  retangulo(20 + barra, 230, antes - barra, 40, CINZA);
  antes = barra;
  int centesimos = (milivolts + 5) / 10;
  algarismo(28, 100, centesimos / 100 % 10);
  algarismo(94, 100, centesimos / 10 % 10);
  algarismo(146, 100, centesimos % 10);
  delay(50);
}

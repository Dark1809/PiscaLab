// SPDX-License-Identifier: CC0-1.0
// Registrador de temperatura no ESP32: lê o BMP280 pelo I²C (SDA no GPIO21, SCL
// no GPIO22) e grava uma linha por segundo no cartão SD (CS no GPIO5, SCK no 18,
// MISO no 19, MOSI no 23), no arquivo dados.csv. O LED do GPIO26 pisca a cada
// gravação, e tudo aparece também no Monitor serial (Ctrl+6).
// O BMP280 é lido direto pelos registradores, com a conta do datasheet.
#include <SD.h>
#include <SPI.h>
#include <Wire.h>

const int BMP280 = 0x76;
const int CS_CARTAO = 5;
const int LED = 26;

uint16_t t1;
int16_t t2, t3;
bool temCartao = false;

void escreve(byte registrador, byte valor) {
  Wire.beginTransmission(BMP280);
  Wire.write(registrador);
  Wire.write(valor);
  Wire.endTransmission();
}

bool le(byte registrador, byte *destino, int quantos) {
  Wire.beginTransmission(BMP280);
  Wire.write(registrador);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(BMP280, quantos) != quantos) return false;
  for (int i = 0; i < quantos; i++) destino[i] = Wire.read();
  return true;
}

float temperatura() {
  byte d[3];
  if (!le(0xFA, d, 3)) return NAN;
  double medida = (long(d[0]) << 12) | (long(d[1]) << 4) | (d[2] >> 4);
  double a = (medida / 16384.0 - t1 / 1024.0) * t2;
  double b = medida / 131072.0 - t1 / 8192.0;
  return (a + b * b * t3) / 5120.0;
}

void setup() {
  Serial.begin(115200);
  pinMode(LED, OUTPUT);
  Wire.begin();  // GPIO21 e GPIO22
  byte c[6];
  if (le(0x88, c, 6)) {  // os números de calibração do sensor
    t1 = c[0] | c[1] << 8;
    t2 = c[2] | c[3] << 8;
    t3 = c[4] | c[5] << 8;
    escreve(0xF4, 0x27);  // mede sem parar
  } else {
    Serial.println("Não achei o BMP280");
  }
  temCartao = SD.begin(CS_CARTAO);
  Serial.println(temCartao ? "Cartão pronto" : "Não achei o cartão");
  delay(100);
}

void loop() {
  float t = temperatura();
  Serial.printf("temperatura:%.2f\n", t);
  if (temCartao) {
    digitalWrite(LED, HIGH);
    File f = SD.open("/dados.csv", FILE_APPEND);
    f.printf("%lu;%.2f\n", millis() / 1000, t);
    f.close();
    digitalWrite(LED, LOW);
  }
  delay(1000);
}

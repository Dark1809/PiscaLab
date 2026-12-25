// SPDX-License-Identifier: CC0-1.0
// O potenciômetro no GPIO4 escolhe a cor do LED RGB da placa (GPIO48).
// Na placa versão 1.1 o LED RGB fica no GPIO38: troque o número abaixo.
const int POT = 4;
const int LED_RGB = 48;

void setup() {
  Serial.begin(115200);
}

void loop() {
  int leitura = analogRead(POT);     // 0 a 4095
  int cor = leitura / 16 * 3;        // 0 a 765: vermelho, verde, azul, vermelho
  int x = cor % 255;
  if (cor < 255) rgbLedWrite(LED_RGB, 255 - x, x, 0);
  else if (cor < 510) rgbLedWrite(LED_RGB, 0, 255 - x, x);
  else rgbLedWrite(LED_RGB, x, 0, 255 - x);
  Serial.println(leitura);
  delay(50);
}

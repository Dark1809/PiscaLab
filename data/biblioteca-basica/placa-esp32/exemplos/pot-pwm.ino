// SPDX-License-Identifier: CC0-1.0
// O potenciômetro no GPIO34 controla o brilho do LED do GPIO2 (PWM).
const int POT = 34;
const int LED = 2;

void setup() {
  Serial.begin(115200);
}

void loop() {
  int leitura = analogRead(POT);      // 0 a 4095
  analogWrite(LED, leitura / 16);     // 0 a 255
  Serial.println(leitura);
  delay(20);
}

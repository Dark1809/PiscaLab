// SPDX-License-Identifier: CC0-1.0
// Pisca o LED da placa mini, que fica no GPIO8. Ele acende em 0 (LOW),
// porque está ligado entre o pino e os 3,3 V.
const int LED = 8;

void setup() {
  pinMode(LED, OUTPUT);
}

void loop() {
  digitalWrite(LED, LOW);   // acende
  delay(250);
  digitalWrite(LED, HIGH);  // apaga
  delay(250);
}

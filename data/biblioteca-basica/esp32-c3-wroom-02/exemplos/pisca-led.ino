// SPDX-License-Identifier: CC0-1.0
// Pisca o LED do pino GPIO8: 250 ms aceso, 250 ms apagado.
const int LED = 8;

void setup() {
  pinMode(LED, OUTPUT);
  Serial.begin(115200);
  Serial.println("ESP32-C3 ligado");
}

void loop() {
  digitalWrite(LED, HIGH);
  Serial.println("aceso");
  delay(250);
  digitalWrite(LED, LOW);
  Serial.println("apagado");
  delay(250);
}

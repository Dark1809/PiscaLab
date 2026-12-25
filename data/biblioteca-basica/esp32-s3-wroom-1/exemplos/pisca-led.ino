// SPDX-License-Identifier: CC0-1.0
// Pisca o LED do pino GPIO2: 250 ms aceso, 250 ms apagado.
const int LED = 2;

void setup() {
  pinMode(LED, OUTPUT);
  Serial.begin(115200);
  Serial.println("ESP32-S3 ligado");
}

void loop() {
  digitalWrite(LED, HIGH);
  Serial.println("aceso");
  delay(250);
  digitalWrite(LED, LOW);
  Serial.println("apagado");
  delay(250);
}

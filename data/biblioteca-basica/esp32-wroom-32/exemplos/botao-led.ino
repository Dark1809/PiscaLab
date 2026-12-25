// SPDX-License-Identifier: CC0-1.0
// Acende o LED do GPIO2 enquanto o botão do GPIO4 está apertado.
// O botão liga o GPIO4 ao GND; o resistor de pull-up é o interno do chip.
const int BOTAO = 4;
const int LED = 2;

void setup() {
  pinMode(BOTAO, INPUT_PULLUP);
  pinMode(LED, OUTPUT);
}

void loop() {
  bool apertado = digitalRead(BOTAO) == LOW;
  digitalWrite(LED, apertado ? HIGH : LOW);
  delay(5);
}

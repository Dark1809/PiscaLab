// SPDX-License-Identifier: CC0-1.0
// Conta quantas vezes a placa foi ligada e guarda na flash com a biblioteca
// Preferences, que lembra sem energia. O LED do GPIO2 pisca esse número de
// vezes, espera e repete. O Monitor serial mostra a conta.
#include <Preferences.h>

const int LED = 2;
Preferences memoria;
int vezes;

void setup() {
  pinMode(LED, OUTPUT);
  Serial.begin(115200);
  memoria.begin("piscalab");
  vezes = memoria.getInt("vezes", 0) + 1;
  memoria.putInt("vezes", vezes);
  Serial.printf("Vezes que ligou: %d\n", vezes);
}

void loop() {
  for (int i = 0; i < vezes; i++) {
    digitalWrite(LED, HIGH);
    delay(200);
    digitalWrite(LED, LOW);
    delay(200);
  }
  delay(1000);
}

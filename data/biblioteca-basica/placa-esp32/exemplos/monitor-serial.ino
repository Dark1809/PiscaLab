// SPDX-License-Identifier: CC0-1.0
// Monitor serial: manda a leitura do potenciômetro (GPIO34) e o limite, dez
// vezes por segundo. Digite um número de 0 a 4095 no monitor para mudar o
// limite. O LED do GPIO2 acende quando a leitura passa dele.
const int POT = 34;
const int LED = 2;
int limite = 1500;

void setup() {
  pinMode(LED, OUTPUT);
  Serial.begin(115200);
  Serial.println("Digite um limite de 0 a 4095 e aperte Enter");
}

void loop() {
  if (Serial.available()) {
    String linha = Serial.readStringUntil('\n');
    linha.trim();
    if (linha.length()) limite = constrain(linha.toInt(), 0, 4095);
  }
  int leitura = analogRead(POT);
  digitalWrite(LED, leitura > limite);
  Serial.printf("pot:%d,limite:%d\n", leitura, limite);
  delay(100);
}

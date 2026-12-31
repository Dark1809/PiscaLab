// SPDX-License-Identifier: CC0-1.0
// Dois ESP32 conversando pela serial: o mesmo programa roda nos dois. Cada um
// manda o estado do próprio botão, e acende o LED conforme o botão do outro.
// Fios: o TX de um (GPIO17) vai no RX do outro (GPIO16), e os GND são ligados.
// O que chega aparece no Monitor serial (Ctrl+6).
const int RX_FIO = 16;
const int TX_FIO = 17;
const int BOTAO = 4;   // para o GND
const int LED = 26;

int anterior = -1;
unsigned long ultimoEnvio = 0;

void setup() {
  Serial.begin(115200);                               // o Monitor serial
  Serial2.begin(115200, SERIAL_8N1, RX_FIO, TX_FIO);  // o fio até o outro
  pinMode(BOTAO, INPUT_PULLUP);
  pinMode(LED, OUTPUT);
}

void loop() {
  int apertado = digitalRead(BOTAO) == LOW;
  // Manda quando muda, e também a cada meio segundo.
  if (apertado != anterior || millis() - ultimoEnvio >= 500) {
    anterior = apertado;
    ultimoEnvio = millis();
    Serial2.printf("botao:%d\n", apertado);
  }
  if (Serial2.available()) {
    String linha = Serial2.readStringUntil('\n');
    Serial.println("chegou " + linha);
    if (linha.startsWith("botao:")) digitalWrite(LED, linha.endsWith("1"));
  }
  delay(10);
}

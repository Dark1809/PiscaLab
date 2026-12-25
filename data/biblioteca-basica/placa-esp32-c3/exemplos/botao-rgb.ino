// SPDX-License-Identifier: CC0-1.0
// O botão no GPIO4 troca a cor do LED RGB da placa (GPIO8).
const int BOTAO = 4;
const int LED_RGB = 8;
const byte CORES[][3] = {{60, 0, 0}, {0, 60, 0}, {0, 0, 60}, {60, 40, 0}, {40, 0, 60}};
const char *NOMES[] = {"vermelho", "verde", "azul", "amarelo", "roxo"};
int cor = 0;

void mostrar() {
  rgbLedWrite(LED_RGB, CORES[cor][0], CORES[cor][1], CORES[cor][2]);
  Serial.println(NOMES[cor]);
}

void setup() {
  Serial.begin(115200);
  pinMode(BOTAO, INPUT_PULLUP);
  mostrar();
}

void loop() {
  if (digitalRead(BOTAO) == LOW) {        // apertado
    cor = (cor + 1) % 5;
    mostrar();
    delay(30);                            // espera o contato firmar
    while (digitalRead(BOTAO) == LOW) delay(5);
    delay(30);
  }
  delay(5);
}

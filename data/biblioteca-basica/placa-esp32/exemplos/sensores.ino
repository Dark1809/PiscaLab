// SPDX-License-Identifier: CC0-1.0
// Dois sensores no ESP32: o HC-SR04 (TRIG no GPIO5, ECHO no GPIO17) e o DHT11
// (DATA no GPIO4). Manda tudo pela serial, e o LED do GPIO26 acende quando
// tem alguma coisa a menos de 10 cm.
// O ECHO sai com 5 V, e o pino do ESP32 só aguenta 3,3 V: por isso o divisor
// com dois resistores no circuito.
const int TRIG = 5;
const int ECHO = 17;
const int DHT = 4;
const int LED = 26;

int temperatura = 0, umidade = 0;

// Distância em cm, ou -1 quando não tem nada na frente.
float medeDistancia() {
  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG, LOW);
  unsigned long tempo = pulseIn(ECHO, HIGH, 60000);
  if (tempo == 0 || tempo > 58 * 400) return -1;
  return tempo / 58.0;
}

// Lê os 5 bytes do DHT11: umidade, 0, temperatura, 0 e a soma dos quatro.
bool leDht11() {
  byte dados[5] = {0};
  pinMode(DHT, OUTPUT);
  digitalWrite(DHT, LOW);         // chama o sensor
  delay(20);
  pinMode(DHT, INPUT_PULLUP);     // solta o fio e escuta
  if (!pulseIn(DHT, HIGH, 1000)) return false;  // a resposta: 80 us em 1
  for (int i = 0; i < 40; i++) {
    unsigned long tempo = pulseIn(DHT, HIGH, 1000);
    if (!tempo) return false;
    dados[i / 8] = dados[i / 8] << 1 | (tempo > 48);  // comprido = 1
  }
  if (byte(dados[0] + dados[1] + dados[2] + dados[3]) != dados[4]) return false;
  umidade = dados[0];
  temperatura = dados[2];
  return true;
}

void setup() {
  pinMode(TRIG, OUTPUT);
  pinMode(ECHO, INPUT);
  pinMode(LED, OUTPUT);
  Serial.begin(115200);
  delay(1000);                    // o DHT11 demora 1 s para acordar
}

void loop() {
  static unsigned long ultima = 0;
  if (ultima == 0 || millis() - ultima > 1500) {
    ultima = millis();
    if (!leDht11()) Serial.println("DHT11 sem resposta");
  }
  float cm = medeDistancia();
  digitalWrite(LED, cm > 0 && cm < 10);
  if (cm < 0) Serial.println("nada na frente");
  else Serial.printf("distancia:%.1f,temperatura:%d,umidade:%d\n", cm, temperatura, umidade);
  delay(200);
}

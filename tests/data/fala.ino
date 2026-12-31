// SPDX-License-Identifier: CC0-1.0
// What an ESP32, ESP32-C3 or ESP32-S3 says to what is on its wires, for
// tests/test_esp32_buses.cpp. Every answer goes to the serial monitor; what is not
// wired is told as such.
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#if CONFIG_IDF_TARGET_ESP32
enum { SDA_ = 21, SCL_ = 22, RX_ = 16, TX_ = 17, SCK_ = 18, MISO_ = 19, MOSI_ = 23, CARD = 5, CHIP = 4 };
#elif CONFIG_IDF_TARGET_ESP32C3
enum { SDA_ = 4, SCL_ = 5, RX_ = 1, TX_ = 0, SCK_ = 6, MISO_ = 2, MOSI_ = 7, CARD = 10, CHIP = 3 };
#else
enum { SDA_ = 8, SCL_ = 9, RX_ = 18, TX_ = 17, SCK_ = 12, MISO_ = 13, MOSI_ = 11, CARD = 10, CHIP = 4 };
#endif

int ask(int address, int reg, uint8_t* to, int count) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    const int error = Wire.endTransmission(false);
    if (error) return error;
    Wire.requestFrom(address, count);
    for (int i = 0; i < count; i++) to[i] = Wire.read();
    return 0;
}

void setup() {
    pinMode(CHIP, OUTPUT);
    digitalWrite(CHIP, HIGH);
    pinMode(CARD, OUTPUT);
    digitalWrite(CARD, HIGH);
    Serial.begin(115200);
    Serial1.begin(38400, SERIAL_8E1, RX_, TX_);
    Serial.println("oi");

    // Serial: the other one gives back each byte plus 1.
    const unsigned long t = micros();
    Serial1.print("ABCDEFGHIJ");
    Serial1.flush();
    Serial.printf("flush %lu\n", micros() - t); // 110 bits: 2.86 ms
    delay(5);
    Serial.print("serial ");
    while (Serial1.available()) Serial.write(Serial1.read());
    Serial.println();

    Wire.begin(SDA_, SCL_);
    uint8_t b[40];
    int e = ask(0x76, 0xD0, b, 1);
    Serial.printf("bmp280 %d %02x\n", e, e ? 0 : b[0]);
    e = ask(0x68, 0x00, b, 3);
    Serial.printf("ds3231 %d %d\n", e, e ? 0 : b[2] >> 4 < 3);
    Wire.beginTransmission(0x57); // 24C32: a page, and then it is busy
    Wire.write(0);
    Wire.write(32);
    for (int i = 0; i < 32; i++) Wire.write(i * 7);
    e = Wire.endTransmission();
    int tries = 0;
    do {
        Wire.beginTransmission(0x57);
        Wire.write(0);
        Wire.write(32);
        tries++;
    } while (Wire.endTransmission() && tries < 1000);
    int good = 0;
    Wire.requestFrom(0x57, 32);
    for (int i = 0; i < 32; i++) good += Wire.read() == uint8_t(i * 7);
    Serial.printf("24c32 %d %d %d\n", e, tries > 3 && tries < 1000, good);
    Wire.beginTransmission(0x33);
    Serial.printf("ninguem %d\n", Wire.endTransmission());

    // A chip as an I2C slave at 0x11: gives back the last byte with a mark.
    Wire.beginTransmission(0x11);
    Wire.write(0x05);
    Wire.write(0x0A);
    e = Wire.endTransmission();
    int n = Wire.requestFrom(0x11, 3);
    Serial.printf("chip i2c %d %d", e, n);
    while (Wire.available()) Serial.printf(" %02x", Wire.read());
    Serial.println();

    // And as an SPI slave: each byte comes back in the next one, with the mark.
    SPI.begin(SCK_, MISO_, MOSI_);
    SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(CHIP, LOW);
    uint8_t out[4] = {0x21, 0x42, 0x83, 0x04}, in[4];
    for (int i = 0; i < 4; i++) {
        in[i] = SPI.transfer(out[i]);
        delayMicroseconds(10);
    }
    digitalWrite(CHIP, HIGH);
    SPI.endTransaction();
    Serial.printf("chip spi %02x %02x %02x\n", in[1], in[2], in[3]);

    if (!SD.begin(CARD)) {
        Serial.println("cartao nao");
    } else {
        File f = SD.open("/dados.csv", FILE_WRITE);
        for (int i = 0; i < 300; i++) f.printf("%d,%d\n", i, i * i);
        f.close();
        f = SD.open("/dados.csv");
        long sum = 0, size = f.size();
        while (f.available()) sum += f.read();
        Serial.printf("cartao %d %ld %ld\n", int(SD.cardSize() >> 20), size, sum);
        f.close();
    }
    Serial.println("fim");
}

void loop() {}

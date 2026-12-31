// SPDX-License-Identifier: CC0-1.0
// Teste das peças SPI: STM32F103 com uma matriz de LED 8x8 (MAX7219).
//   DIN em PA7, CLK em PA5 (SPI1), CS em PA4. Desenha uma seta.
// arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb -Os -ffreestanding -nostdlib
//   -Wl,--section-start=.isr=0x08000000,-Ttext=0x08000008,--no-warn-rwx-segments -o m.elf matriz-stm32.c
// arm-none-eabi-objcopy -O binary m.elf matriz-stm32.bin
#include <stdint.h>

#define REG(a) (*(volatile uint32_t*)(a))
#define RCC_APB2ENR REG(0x40021018)
#define GPIOA_CRL REG(0x40010800)
#define GPIOA_BSRR REG(0x40010810)
#define SPI1_CR1 REG(0x40013000)
#define SPI1_SR REG(0x40013008)
#define SPI1_DR REG(0x4001300C)

int main(void);
__attribute__((section(".isr"), used)) void* const vectors[] = {(void*)0x20005000, (void*)main};

static void send(uint8_t address, uint8_t value) {
    GPIOA_BSRR = 1u << 20;                               // CS baixo
    SPI1_DR = address;
    while (!(SPI1_SR & 2)) {}
    SPI1_DR = value;
    while (!(SPI1_SR & 2)) {}
    while (SPI1_SR & 0x80) {}                            // espera o último bit sair
    GPIOA_BSRR = 1u << 4;
}

int main(void) {
    RCC_APB2ENR |= 1 << 2 | 1 << 12;                     // porta A e SPI1
    GPIOA_BSRR = 1u << 4;
    GPIOA_CRL = 0xB4B34444;                              // PA5 e PA7 do SPI, PA4 comum
    SPI1_CR1 = 1 << 9 | 1 << 8 | 1 << 6 | 1 << 2;        // mestre, metade de 8 MHz
    send(0x0F, 0);
    send(0x09, 0);
    send(0x0B, 7);
    send(0x0A, 8);
    static const uint8_t arrow[] = {0x18, 0x3C, 0x7E, 0xFF, 0x18, 0x18, 0x18, 0x18};
    for (int i = 0; i < 8; ++i) send((uint8_t)(i + 1), arrow[i]);
    send(0x0C, 1);
    for (;;) {}
}

// SPDX-License-Identifier: CC0-1.0
// Teste da memória que fica: STM32F103 que conta quantas vezes ligou, na
// última página da flash.
// arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb -Os -ffreestanding -nostdlib
//   -Wl,--section-start=.isr=0x08000000,-Ttext=0x08000008,--no-warn-rwx-segments -o m.elf conta-stm32.c
// arm-none-eabi-objcopy -O binary m.elf conta-stm32.bin
#include <stdint.h>

#define REG(a) (*(volatile uint32_t*)(a))
#define FLASH_KEYR REG(0x40022004)
#define FLASH_SR REG(0x4002200C)
#define FLASH_CR REG(0x40022010)
#define FLASH_AR REG(0x40022014)
#define PAGINA 0x0800FC00
#define CONTA (*(volatile uint16_t*)PAGINA)

int main(void);
__attribute__((section(".isr"), used)) void* const vectors[] = {(void*)0x20005000, (void*)main};

int main(void) {
    uint16_t vezes = CONTA == 0xFFFF ? 0 : CONTA;
    FLASH_KEYR = 0x45670123;
    FLASH_KEYR = 0xCDEF89AB;
    FLASH_CR = 2;            // apaga a página
    FLASH_AR = PAGINA;
    FLASH_CR = 2 | 1 << 6;
    while (FLASH_SR & 1) {}
    FLASH_CR = 1;            // grava
    CONTA = (uint16_t)(vezes + 1);
    while (FLASH_SR & 1) {}
    FLASH_CR = 1 << 7;
    for (;;) {}
}

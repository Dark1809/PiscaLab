// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Display OLED 128x64 I2C: uma bola quicando embaixo do título.
//   SCL em PB6, SDA em PB7 (I2C1), endereço 0x3C.
// O programa desenha numa cópia da tela na memória (1024 bytes: cada byte são
// 8 pontos, um embaixo do outro) e manda a cópia inteira para o display.
// Feito com a biblioteca HAL da ST, a mesma do STM32CubeIDE: para mudar, crie um
// projeto para o STM32F103C8 e use este arquivo no lugar do main.c. O jeito de
// compilar está em docs/stm32.md.
#include "stm32f1xx_hal.h"
#include <string.h>

#define OLED (0x3C << 1)

static I2C_HandleTypeDef i2c;
static uint8_t screen[1024];

// Cristal de 8 MHz x 9 = 72 MHz, o máximo do chip.
static void clock72MHz(void) {
    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLMUL = RCC_PLL_MUL9;
    HAL_RCC_OscConfig(&osc);

    RCC_ClkInitTypeDef clk = {0};
    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;                  // esta parte do chip vai só até 36 MHz
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2);
}

void SysTick_Handler(void) { HAL_IncTick(); }            // a cada 1 ms, para o HAL_Delay

static const uint8_t title[] = {                         // 5 colunas por letra e um espaço
    0x7F, 0x09, 0x09, 0x09, 0x06, 0x00,  // P
    0x00, 0x44, 0x7D, 0x40, 0x00, 0x00,  // i
    0x48, 0x54, 0x54, 0x54, 0x20, 0x00,  // s
    0x38, 0x44, 0x44, 0x44, 0x20, 0x00,  // c
    0x20, 0x54, 0x54, 0x54, 0x78, 0x00,  // a
    0x7F, 0x40, 0x40, 0x40, 0x40, 0x00,  // L
    0x20, 0x54, 0x54, 0x54, 0x78, 0x00,  // a
    0x7F, 0x48, 0x44, 0x44, 0x38, 0x00,  // b
};

static const uint8_t setUp[] = {
    0xAE, 0xA8, 63, 0xD3, 0, 0x40, 0xA1, 0xC8, 0xDA, 0x12,
    0x81, 0xCF, 0xA4, 0xA6, 0xD5, 0x80,
    0x8D, 0x14,                                          // liga a fonte interna
    0x20, 0,                                             // escreve linha por linha
    0xAF,                                                // liga a tela
};

static void commands(const uint8_t *bytes, uint16_t count) { // 0x00 = comandos
    HAL_I2C_Mem_Write(&i2c, OLED, 0x00, I2C_MEMADD_SIZE_8BIT, (uint8_t *)bytes, count, 100);
}

static void show(void) {
    static const uint8_t whole[] = {0x21, 0, 127, 0x22, 0, 7}; // colunas 0 a 127, as 8 faixas
    commands(whole, sizeof whole);
    HAL_I2C_Mem_Write(&i2c, OLED, 0x40, I2C_MEMADD_SIZE_8BIT, screen, sizeof screen, 100); // 0x40 = desenho
}

static void dot(int x, int y) { screen[y / 8 * 128 + x] |= 1 << (y % 8); }

static void startI2c(void) {
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();
    GPIO_InitTypeDef pins = {0};
    pins.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    pins.Mode = GPIO_MODE_AF_OD;                         // dreno aberto: quem leva a 1 é o resistor
    pins.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &pins);
    i2c.Instance = I2C1;
    i2c.Init.ClockSpeed = 400000;
    i2c.Init.DutyCycle = I2C_DUTYCYCLE_2;
    i2c.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    HAL_I2C_Init(&i2c);
}

int main(void) {
    HAL_Init();
    clock72MHz();
    startI2c();
    HAL_Delay(20);
    commands(setUp, sizeof setUp);
    int x = 20, y = 30, dx = 3, dy = 2;
    for (;;) {
        memset(screen, 0, sizeof screen);
        for (uint32_t i = 0; i < sizeof title; ++i)       // título com o dobro da largura
            screen[16 + 2 * i] = screen[17 + 2 * i] = title[i];
        for (int i = 0; i < 128; ++i) { dot(i, 12); dot(i, 63); }
        for (int i = 12; i < 64; ++i) { dot(0, i); dot(127, i); }
        for (int j = -5; j <= 5; ++j)
            for (int i = -5; i <= 5; ++i)
                if (i * i + j * j <= 28) dot(x + i, y + j);
        show();
        x += dx;
        y += dy;
        if (x < 8 || x > 118) dx = -dx;
        if (y < 20 || y > 56) dy = -dy;
        HAL_Delay(30);
    }
}

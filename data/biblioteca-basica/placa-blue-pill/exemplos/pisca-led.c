// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// Pisca o LED da placa, no PC13. Ele acende quando o pino está em 0.
// Feito com a biblioteca HAL da ST, a mesma do STM32CubeIDE: para mudar, crie um
// projeto para o STM32F103C8 e use este arquivo no lugar do main.c. O jeito de
// compilar está em docs/stm32.md.
#include "stm32f1xx_hal.h"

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

int main(void) {
    HAL_Init();
    clock72MHz();

    __HAL_RCC_GPIOC_CLK_ENABLE();                        // sem isto o pino não obedece
    GPIO_InitTypeDef pin = {0};
    pin.Pin = GPIO_PIN_13;
    pin.Mode = GPIO_MODE_OUTPUT_PP;
    pin.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &pin);

    for (;;) {
        HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
        HAL_Delay(500);
    }
}

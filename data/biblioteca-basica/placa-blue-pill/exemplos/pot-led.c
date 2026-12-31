// SPDX-License-Identifier: CC0-1.0
// Exemplo da biblioteca básica do PiscaLab (domínio público).
// O potenciômetro no PA0 muda o brilho do LED no PA6, e o valor lido sai pela
// serial (PA9, 115200 bits por segundo) duas vezes por segundo.
// Feito com a biblioteca HAL da ST, a mesma do STM32CubeIDE: para mudar, crie um
// projeto para o STM32F103C8 e use este arquivo no lugar do main.c. O jeito de
// compilar está em docs/stm32.md.
#include "stm32f1xx_hal.h"

static ADC_HandleTypeDef adc;
static TIM_HandleTypeDef timer;
static UART_HandleTypeDef serial;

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

static void pin(GPIO_TypeDef *port, uint32_t number, uint32_t mode) {
    GPIO_InitTypeDef init = {0};
    init.Pin = number;
    init.Mode = mode;
    init.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port, &init);
}

static void startAdc(void) {
    __HAL_RCC_ADC1_CLK_ENABLE();
    __HAL_RCC_ADC_CONFIG(RCC_ADCPCLK2_DIV6);             // 12 MHz: o ADC aceita até 14
    adc.Instance = ADC1;
    adc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    adc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    adc.Init.NbrOfConversion = 1;
    HAL_ADC_Init(&adc);
    ADC_ChannelConfTypeDef channel = {0};
    channel.Channel = ADC_CHANNEL_0;                     // PA0
    channel.Rank = ADC_REGULAR_RANK_1;
    channel.SamplingTime = ADC_SAMPLETIME_55CYCLES_5;
    HAL_ADC_ConfigChannel(&adc, &channel);
    HAL_ADCEx_Calibration_Start(&adc);
}

static void startPwm(void) {
    __HAL_RCC_TIM3_CLK_ENABLE();
    timer.Instance = TIM3;
    timer.Init.Prescaler = 18 - 1;                       // 72 MHz / 18 = 4 MHz
    timer.Init.Period = 4095 - 1;                        // e de 0 a 4094: 977 Hz
    HAL_TIM_PWM_Init(&timer);
    TIM_OC_InitTypeDef output = {0};
    output.OCMode = TIM_OCMODE_PWM1;
    HAL_TIM_PWM_ConfigChannel(&timer, &output, TIM_CHANNEL_1); // PA6
    HAL_TIM_PWM_Start(&timer, TIM_CHANNEL_1);
}

static void startSerial(void) {
    __HAL_RCC_USART1_CLK_ENABLE();
    serial.Instance = USART1;
    serial.Init.BaudRate = 115200;
    serial.Init.WordLength = UART_WORDLENGTH_8B;
    serial.Init.StopBits = UART_STOPBITS_1;
    serial.Init.Parity = UART_PARITY_NONE;
    serial.Init.Mode = UART_MODE_TX;
    HAL_UART_Init(&serial);
}

static void show(uint32_t value) {
    char text[] = "PA0 = 0000\r\n";
    for (int i = 9; i > 5; --i, value /= 10) text[i] = (char)('0' + value % 10);
    HAL_UART_Transmit(&serial, (uint8_t *)text, sizeof text - 1, 100);
}

int main(void) {
    HAL_Init();
    clock72MHz();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    pin(GPIOA, GPIO_PIN_0, GPIO_MODE_ANALOG);
    pin(GPIOA, GPIO_PIN_6 | GPIO_PIN_9, GPIO_MODE_AF_PP); // quem comanda é o timer e a serial
    startAdc();
    startPwm();
    startSerial();

    for (uint32_t turn = 0;; ++turn) {
        HAL_ADC_Start(&adc);
        HAL_ADC_PollForConversion(&adc, 10);
        const uint32_t value = HAL_ADC_GetValue(&adc);   // 0 a 4095
        __HAL_TIM_SET_COMPARE(&timer, TIM_CHANNEL_1, value);
        if (turn % 25 == 0) show(value);
        HAL_Delay(20);
    }
}

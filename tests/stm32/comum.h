// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Clock, pins and serial port, for the test programs of the STM32.
#pragma once
#include "stm32f1xx_hal.h"
#include <string.h>
#include <stdio.h>
#ifndef HAS_TASKS
void SysTick_Handler(void) { HAL_IncTick(); }
#endif
static void clock72(void) {
    RCC_OscInitTypeDef o = {0};
    RCC_ClkInitTypeDef c = {0};
    o.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    o.HSEState = RCC_HSE_ON;
    o.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    o.PLL.PLLState = RCC_PLL_ON;
    o.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    o.PLL.PLLMUL = RCC_PLL_MUL9;
    if (HAL_RCC_OscConfig(&o) != HAL_OK)
        for (;;) {
        }
    c.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    c.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    c.AHBCLKDivider = RCC_SYSCLK_DIV1;
    c.APB1CLKDivider = RCC_HCLK_DIV2;
    c.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&c, FLASH_LATENCY_2) != HAL_OK)
        for (;;) {
        }
}
static void pin(GPIO_TypeDef *p, uint32_t n, uint32_t mode, uint32_t pull) {
    GPIO_InitTypeDef g = {0};
    g.Pin = n;
    g.Mode = mode;
    g.Pull = pull;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(p, &g);
}
static void clocks(void) {
    __HAL_RCC_AFIO_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
}
extern UART_HandleTypeDef hu;
UART_HandleTypeDef hu;
static void serial(void) {
    __HAL_RCC_USART1_CLK_ENABLE();
    pin(GPIOA, GPIO_PIN_9, GPIO_MODE_AF_PP, 0);
    pin(GPIOA, GPIO_PIN_10, GPIO_MODE_INPUT, GPIO_NOPULL);
    hu.Instance = USART1;
    hu.Init.BaudRate = 115200;
    hu.Init.WordLength = UART_WORDLENGTH_8B;
    hu.Init.StopBits = UART_STOPBITS_1;
    hu.Init.Parity = UART_PARITY_NONE;
    hu.Init.Mode = UART_MODE_TX_RX;
    HAL_UART_Init(&hu);
}
static char line_[96];
#define say(...)                                             \
    do {                                                     \
        int n_ = snprintf(line_, sizeof line_, __VA_ARGS__); \
        HAL_UART_Transmit(&hu, (uint8_t *)line_, n_, 1000);  \
    } while (0)

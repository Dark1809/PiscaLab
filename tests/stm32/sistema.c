// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// SPI, pin interrupts, encoder, flash, RTC, stop mode and watchdog through the HAL.
// With -DBAD=1, 2 or 3 it breaks at the end instead, in three ways.
#include "comum.h"
#ifndef BAD
#define BAD 0
#endif
SPI_HandleTypeDef hs;
TIM_HandleTypeDef te;
RTC_HandleTypeDef hr;
IWDG_HandleTypeDef hw;
volatile int ext, alarm;
void EXTI15_10_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_12); }
void EXTI0_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_0); }
void HAL_GPIO_EXTI_Callback(uint16_t p) {
    if (p == GPIO_PIN_12) ext++;
}
void RTC_Alarm_IRQHandler(void) { HAL_RTC_AlarmIRQHandler(&hr); }
void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *h) {
    (void)h;
    alarm++;
}
int main(void) {
    HAL_Init();
    clock72();
    clocks();
    serial();
    say("reset %lx\n", RCC->CSR >> 24);
    int wd = !!__HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST);
    __HAL_RCC_CLEAR_RESET_FLAGS();
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_RCC_BKP_CLK_ENABLE();
    say("bkp %lx wd %d\n", BKP->DR1, wd);
    if (wd) {
        say("fim\n");
        for (;;) __WFI();
    }
    /* SPI1 with MOSI tied to MISO by the test */
    __HAL_RCC_SPI1_CLK_ENABLE();
    pin(GPIOA, GPIO_PIN_5 | GPIO_PIN_7, GPIO_MODE_AF_PP, 0);
    pin(GPIOA, GPIO_PIN_6, GPIO_MODE_INPUT, 0);
    hs.Instance = SPI1;
    hs.Init.Mode = SPI_MODE_MASTER;
    hs.Init.Direction = SPI_DIRECTION_2LINES;
    hs.Init.DataSize = SPI_DATASIZE_8BIT;
    hs.Init.NSS = SPI_NSS_SOFT;
    hs.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_64;
    for (int mode = 0; mode < 4; mode++) {
        hs.Init.CLKPolarity = mode & 2 ? SPI_POLARITY_HIGH : 0;
        hs.Init.CLKPhase = mode & 1 ? SPI_PHASE_2EDGE : 0;
        HAL_SPI_Init(&hs);
        uint8_t tx[4] = {0xA5, 1, 0x80, 0x3C}, rx[4] = {0};
        int r = HAL_SPI_TransmitReceive(&hs, tx, rx, 4, 100);
        say("spi%d %d %x %x %x %x\n", mode, r, rx[0], rx[1], rx[2], rx[3]);
    }
    /* EXTI on PB12, made to move by software through its own output */
    pin(GPIOB, GPIO_PIN_12, GPIO_MODE_IT_RISING_FALLING, GPIO_PULLUP);
    HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
    HAL_Delay(1);
    __HAL_GPIO_EXTI_GENERATE_SWIT(GPIO_PIN_12);
    say("exti %d in %d\n", ext, HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_12));
    pin(GPIOB, GPIO_PIN_12, GPIO_MODE_IT_RISING_FALLING, GPIO_PULLDOWN);
    HAL_Delay(1);
    say("exti %d in %d\n", ext, HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_12));
    /* encoder on PB6 PB7, the test turns it */
    __HAL_RCC_TIM4_CLK_ENABLE();
    TIM_Encoder_InitTypeDef e = {0};
    te.Instance = TIM4;
    te.Init.Period = 65535;
    e.EncoderMode = TIM_ENCODERMODE_TI12;
    e.IC1Selection = e.IC2Selection = TIM_ICSELECTION_DIRECTTI;
    HAL_TIM_Encoder_Init(&te, &e);
    HAL_TIM_Encoder_Start(&te, TIM_CHANNEL_ALL);
    HAL_Delay(20);
    say("enc %d dir %d\n", (int16_t)TIM4->CNT, !!(TIM4->CR1 & 16));
    /* flash */
    HAL_FLASH_Unlock();
    FLASH_EraseInitTypeDef er = {FLASH_TYPEERASE_PAGES, 0, 0x0800FC00, 1};
    uint32_t bad;
    int r = HAL_FLASHEx_Erase(&er, &bad);
    int q = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, 0x0800FC00, 0xCAFE1234);
    HAL_FLASH_Lock();
    say("flash %d %d %lx locked %d\n", r, q, *(volatile uint32_t *)0x0800FC00,
        HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, 0x0800FC08, 1));
    /* RTC with the LSI */
    HAL_PWR_EnableBkUpAccess();
    BKP->DR1 = 0xBEEF;
    __HAL_RCC_LSI_ENABLE();
    while (!__HAL_RCC_GET_FLAG(RCC_FLAG_LSIRDY)) {
    }
    __HAL_RCC_RTC_CONFIG(RCC_RTCCLKSOURCE_LSI);
    __HAL_RCC_RTC_ENABLE();
    hr.Instance = RTC;
    hr.Init.AsynchPrediv = 399;
    r = HAL_RTC_Init(&hr); /* 100 ticks a second */
    RTC_TimeTypeDef tm = {1, 2, 3};
    HAL_RTC_SetTime(&hr, &tm, RTC_FORMAT_BIN);
    HAL_Delay(55);
    HAL_RTC_GetTime(&hr, &tm, RTC_FORMAT_BIN);
    say("rtc %d %d:%d:%d\n", r, tm.Hours, tm.Minutes, tm.Seconds);
    RTC_AlarmTypeDef al = {{1, 2, 12}, 0};
    HAL_RTC_SetAlarm_IT(&hr, &al, RTC_FORMAT_BIN);
    HAL_NVIC_EnableIRQ(RTC_Alarm_IRQn);
    /* stop mode, out of it by the alarm */
    HAL_SuspendTick();
    uint32_t t0 = HAL_GetTick();
    HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);
    HAL_ResumeTick();
    uint32_t sws = RCC->CFGR & RCC_CFGR_SWS;
    clock72();
    say("stop alarm %d tick %lu sws %lx\n", alarm, HAL_GetTick() - t0, sws);
    /* unaligned access and division by zero do not break */
    volatile uint8_t raw[8] = {1, 2, 3, 4, 5};
    volatile int z = 0;
    say("una %lx div %d\n", *(volatile uint32_t *)(raw + 1), 5 / z);
    DWT->CTRL;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= 1;
    uint32_t c0 = DWT->CYCCNT;
    HAL_Delay(1);
    say("cyc %lu\n", (DWT->CYCCNT - c0) / 72000);
#if BAD == 1
    *(volatile uint32_t *)0x30000000 = 1;
#elif BAD == 2
    ((void (*)(void))0x20004000)();
#elif BAD == 3
    for (;;) {
    }
#endif
    /* watchdog of 20 ms left alone */
    hw.Instance = IWDG;
    hw.Init.Prescaler = IWDG_PRESCALER_4;
    hw.Init.Reload = 200;
    HAL_IWDG_Init(&hw);
    say("iwdg\n");
    for (;;) {
    }
}

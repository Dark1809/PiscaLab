// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// ADC, PWM, capture, I2C and serial through the HAL: the calls that programs make.
// tests/test_stm32.cpp is the circuit around it, and checks what it says.
#include "comum.h"
/* blink, serial, ADC, PWM, I2C in three ways, input capture, DMA */
ADC_HandleTypeDef ha;
DMA_HandleTypeDef da, dtx, drx, dutx;
TIM_HandleTypeDef t2, t3, t4, t1;
I2C_HandleTypeDef hi;
volatile uint32_t cap[8], ncap, overs;
volatile int i2cdone, uartdone, rxn;
static uint16_t adcbuf[4];
uint8_t rxb;
void TIM4_IRQHandler(void) { HAL_TIM_IRQHandler(&t4); }
void TIM2_IRQHandler(void) { HAL_TIM_IRQHandler(&t2); }
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *h) {
    if (ncap < 8) cap[ncap] = HAL_TIM_ReadCapturedValue(h, TIM_CHANNEL_1);
    ncap++;
}
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) {
    (void)h;
    overs++;
}
void I2C1_EV_IRQHandler(void) { HAL_I2C_EV_IRQHandler(&hi); }
void I2C1_ER_IRQHandler(void) { HAL_I2C_ER_IRQHandler(&hi); }
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *h) {
    (void)h;
    i2cdone = 1;
}
void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *h) {
    (void)h;
    i2cdone = 2;
}
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *h) {
    (void)h;
    i2cdone = -1;
}
void DMA1_Channel6_IRQHandler(void) { HAL_DMA_IRQHandler(&dtx); }
void DMA1_Channel7_IRQHandler(void) { HAL_DMA_IRQHandler(&drx); }
void DMA1_Channel4_IRQHandler(void) { HAL_DMA_IRQHandler(&dutx); }
void USART1_IRQHandler(void) { HAL_UART_IRQHandler(&hu); }
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) {
    (void)h;
    uartdone = 1;
}
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) {
    rxn++;
    HAL_UART_Receive_IT(h, &rxb, 1);
}
static void dma(DMA_HandleTypeDef *d, DMA_Channel_TypeDef *c, uint32_t dir, uint32_t size, uint32_t mode) {
    d->Instance = c;
    d->Init.Direction = dir;
    d->Init.PeriphInc = DMA_PINC_DISABLE;
    d->Init.MemInc = DMA_MINC_ENABLE;
    d->Init.PeriphDataAlignment = size ? DMA_PDATAALIGN_HALFWORD : DMA_PDATAALIGN_BYTE;
    d->Init.MemDataAlignment = size ? DMA_MDATAALIGN_HALFWORD : DMA_MDATAALIGN_BYTE;
    d->Init.Mode = mode;
    HAL_DMA_Init(d);
}
int main(void) {
    HAL_Init();
    clock72();
    clocks();
    serial();
    __HAL_RCC_DMA1_CLK_ENABLE();
    say("clock %lu %lu %lu id %lx\n", HAL_RCC_GetHCLKFreq(), HAL_RCC_GetPCLK1Freq(), SystemCoreClock, HAL_GetDEVID());
    pin(GPIOC, GPIO_PIN_13, GPIO_MODE_OUTPUT_PP, 0);
    for (int i = 0; i < 3; i++) {
        HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
        HAL_Delay(10);
    }
    say("tick %lu\n", HAL_GetTick());
    /* ADC polling */
    __HAL_RCC_ADC1_CLK_ENABLE();
    RCC_PeriphCLKInitTypeDef pc = {0};
    pc.PeriphClockSelection = RCC_PERIPHCLK_ADC;
    pc.AdcClockSelection = RCC_ADCPCLK2_DIV6;
    HAL_RCCEx_PeriphCLKConfig(&pc);
    pin(GPIOA, GPIO_PIN_0 | GPIO_PIN_1, GPIO_MODE_ANALOG, 0);
    ha.Instance = ADC1;
    ha.Init.ScanConvMode = ADC_SCAN_DISABLE;
    ha.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    ha.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    ha.Init.NbrOfConversion = 1;
    HAL_ADC_Init(&ha);
    ADC_ChannelConfTypeDef ch = {ADC_CHANNEL_0, ADC_REGULAR_RANK_1, ADC_SAMPLETIME_55CYCLES_5};
    HAL_ADC_ConfigChannel(&ha, &ch);
    say("cal %d\n", HAL_ADCEx_Calibration_Start(&ha));
    HAL_ADC_Start(&ha);
    int r = HAL_ADC_PollForConversion(&ha, 10);
    say("adc %d %lu\n", r, HAL_ADC_GetValue(&ha));
    HAL_ADC_Stop(&ha);
    /* ADC scan with DMA */
    dma(&da, DMA1_Channel1, DMA_PERIPH_TO_MEMORY, 1, DMA_CIRCULAR);
    __HAL_LINKDMA(&ha, DMA_Handle, da);
    ha.Init.ScanConvMode = ADC_SCAN_ENABLE;
    ha.Init.ContinuousConvMode = ENABLE;
    ha.Init.NbrOfConversion = 4;
    HAL_ADC_Init(&ha);
    ch.Rank = 1;
    HAL_ADC_ConfigChannel(&ha, &ch);
    ch.Channel = ADC_CHANNEL_1;
    ch.Rank = 2;
    HAL_ADC_ConfigChannel(&ha, &ch);
    ch.Channel = ADC_CHANNEL_TEMPSENSOR;
    ch.Rank = 3;
    ch.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
    HAL_ADC_ConfigChannel(&ha, &ch);
    ch.Channel = ADC_CHANNEL_VREFINT;
    ch.Rank = 4;
    HAL_ADC_ConfigChannel(&ha, &ch);
    HAL_ADC_Start_DMA(&ha, (uint32_t *)adcbuf, 4);
    HAL_Delay(5);
    HAL_ADC_Stop_DMA(&ha);
    say("scan %u %u %u %u\n", adcbuf[0], adcbuf[1], adcbuf[2], adcbuf[3]);
    /* PWM 1 kHz 25% on PA6 (TIM3_CH1) */
    __HAL_RCC_TIM3_CLK_ENABLE();
    pin(GPIOA, GPIO_PIN_6, GPIO_MODE_AF_PP, 0);
    t3.Instance = TIM3;
    t3.Init.Prescaler = 71;
    t3.Init.Period = 999;
    HAL_TIM_PWM_Init(&t3);
    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode = TIM_OCMODE_PWM1;
    oc.Pulse = 250;
    HAL_TIM_PWM_ConfigChannel(&t3, &oc, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&t3, TIM_CHANNEL_1);
    /* complementary TIM1 on PA8/PB13 with dead time */
    __HAL_RCC_TIM1_CLK_ENABLE();
    pin(GPIOA, GPIO_PIN_8, GPIO_MODE_AF_PP, 0);
    pin(GPIOB, GPIO_PIN_13, GPIO_MODE_AF_PP, 0);
    t1.Instance = TIM1;
    t1.Init.Prescaler = 0;
    t1.Init.Period = 3599;
    t1.Init.CounterMode = TIM_COUNTERMODE_CENTERALIGNED1;
    HAL_TIM_PWM_Init(&t1);
    oc.Pulse = 900;
    HAL_TIM_PWM_ConfigChannel(&t1, &oc, TIM_CHANNEL_1);
    TIM_BreakDeadTimeConfigTypeDef bd = {0};
    bd.DeadTime = 72;
    HAL_TIMEx_ConfigBreakDeadTime(&t1, &bd);
    HAL_TIM_PWM_Start(&t1, TIM_CHANNEL_1);
    HAL_TIMEx_PWMN_Start(&t1, TIM_CHANNEL_1);
    /* TIM2 base interrupt every 1 ms */
    __HAL_RCC_TIM2_CLK_ENABLE();
    t2.Instance = TIM2;
    t2.Init.Prescaler = 7199;
    t2.Init.Period = 9;
    HAL_TIM_Base_Init(&t2);
    HAL_NVIC_EnableIRQ(TIM2_IRQn);
    HAL_TIM_Base_Start_IT(&t2);
    /* TIM4 captures PB6 */
    __HAL_RCC_TIM4_CLK_ENABLE();
    pin(GPIOB, GPIO_PIN_6, GPIO_MODE_INPUT, GPIO_NOPULL);
    t4.Instance = TIM4;
    t4.Init.Prescaler = 71;
    t4.Init.Period = 65535;
    HAL_TIM_IC_Init(&t4);
    TIM_IC_InitTypeDef ic = {TIM_ICPOLARITY_RISING, TIM_ICSELECTION_DIRECTTI, TIM_ICPSC_DIV1, 0};
    HAL_TIM_IC_ConfigChannel(&t4, &ic, TIM_CHANNEL_1);
    HAL_NVIC_EnableIRQ(TIM4_IRQn);
    HAL_TIM_IC_Start_IT(&t4, TIM_CHANNEL_1);
    HAL_Delay(20);
    say("overs %lu caps %lu dif %lu %lu\n", overs, ncap, cap[1] - cap[0], cap[2] - cap[1]);
    HAL_TIM_IC_Stop_IT(&t4, TIM_CHANNEL_1);
    HAL_TIM_Base_Stop_IT(&t2);
    /* I2C on PB8/PB9 (remapped) */
    __HAL_AFIO_REMAP_I2C1_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();
    pin(GPIOB, GPIO_PIN_8 | GPIO_PIN_9, GPIO_MODE_AF_OD, 0);
    hi.Instance = I2C1;
    hi.Init.ClockSpeed = 100000;
    hi.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    HAL_I2C_Init(&hi);
    uint8_t b[8] = {1, 2, 3, 4, 5};
    say("wr %d\n", HAL_I2C_Master_Transmit(&hi, 0x3C << 1, b, 5, 100));
    say("nobody %d %lx\n", HAL_I2C_Master_Transmit(&hi, 0x20 << 1, b, 1, 100), HAL_I2C_GetError(&hi));
    say("ready %d %d\n", HAL_I2C_IsDeviceReady(&hi, 0x3C << 1, 2, 10), HAL_I2C_IsDeviceReady(&hi, 0x21 << 1, 2, 10));
    for (int n = 1; n <= 5; n++) {
        memset(b, 0, 8);
        int s = HAL_I2C_Master_Receive(&hi, 0x3C << 1, b, n, 100);
        say("rd%d %d: %d %d %d %d %d %d\n", n, s, b[0], b[1], b[2], b[3], b[4], b[5]);
    }
    memset(b, 0, 8);
    r = HAL_I2C_Mem_Read(&hi, 0x3C << 1, 0x10, 1, b, 3, 100);
    say("mem %d: %d %d %d %d\n", r, b[0], b[1], b[2], b[3]);
    HAL_NVIC_EnableIRQ(I2C1_EV_IRQn);
    HAL_NVIC_EnableIRQ(I2C1_ER_IRQn);
    HAL_I2C_Master_Transmit_IT(&hi, 0x3C << 1, b, 4);
    while (!i2cdone) {
    }
    say("it %d\n", i2cdone);
    HAL_Delay(1);
    for (int n = 1; n <= 4; n++) {
        i2cdone = 0;
        memset(b, 0, 8);
        HAL_I2C_Master_Receive_IT(&hi, 0x3C << 1, b, n);
        uint32_t t = HAL_GetTick();
        while (!i2cdone && HAL_GetTick() - t < 20) {
        }
        say("itrx%d %d: %d %d %d %d %d\n", n, i2cdone, b[0], b[1], b[2], b[3], b[4]);
        HAL_Delay(1);
    }
    dma(&dtx, DMA1_Channel6, DMA_MEMORY_TO_PERIPH, 0, DMA_NORMAL);
    __HAL_LINKDMA(&hi, hdmatx, dtx);
    dma(&drx, DMA1_Channel7, DMA_PERIPH_TO_MEMORY, 0, DMA_NORMAL);
    __HAL_LINKDMA(&hi, hdmarx, drx);
    HAL_NVIC_EnableIRQ(DMA1_Channel6_IRQn);
    HAL_NVIC_EnableIRQ(DMA1_Channel7_IRQn);
    HAL_NVIC_EnableIRQ(DMA1_Channel4_IRQn);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    i2cdone = 0;
    r = HAL_I2C_Master_Transmit_DMA(&hi, 0x3C << 1, b, 6);
    uint32_t t = HAL_GetTick();
    while (!i2cdone && HAL_GetTick() - t < 20) {
    }
    say("dmatx %d %d\n", r, i2cdone);
    HAL_Delay(1);
    i2cdone = 0;
    memset(b, 0, 8);
    r = HAL_I2C_Master_Receive_DMA(&hi, 0x3C << 1, b, 6);
    t = HAL_GetTick();
    while (!i2cdone && HAL_GetTick() - t < 20) {
    }
    say("dmarx %d %d: %d %d %d %d %d %d %d\n", r, i2cdone, b[0], b[1], b[4], b[5], b[6], (int)hi.State,
        (int)hi.ErrorCode);
    /* serial with DMA and with interrupts */
    dma(&dutx, DMA1_Channel4, DMA_MEMORY_TO_PERIPH, 0, DMA_NORMAL);
    __HAL_LINKDMA(&hu, hdmatx, dutx);
    HAL_UART_Transmit_DMA(&hu, (uint8_t *)"via dma\n", 8);
    while (!uartdone) {
    }
    HAL_UART_Receive_IT(&hu, &rxb, 1);
    HAL_Delay(10);
    say("rx %d last %c\n", rxn, rxb);
    float f = 0;
    for (int i = 1; i < 100; i++) f += 1.0f / (i * i);
    say("soma %d\n", (int)(f * 10000));
    say("fim\n");
    for (;;) {
        __WFI();
    }
}

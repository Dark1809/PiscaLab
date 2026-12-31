// SPDX-License-Identifier: GPL-3.0-or-later
// This file is part of PiscaLab.
// Copyright (C) 2026 The PiscaLab contributors
//
// PiscaLab is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version. It is distributed WITHOUT ANY WARRANTY; see the LICENSE
// file for details.

// Three tasks, a queue, a mutex and a timer of FreeRTOS.
#define HAS_TASKS
#include "comum.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "timers.h"
uint32_t HAL_GetTick(void) { return 0; }
HAL_StatusTypeDef HAL_InitTick(uint32_t p) {
    (void)p;
    return HAL_OK;
}
QueueHandle_t q;
SemaphoreHandle_t mu;
volatile int timers;
void producer(void *a) {
    int id = (int)a;
    for (int i = 0;; i++) {
        int v = id * 100 + i;
        xQueueSend(q, &v, portMAX_DELAY);
        vTaskDelay(id * 7);
    }
}
void consumer(void *a) {
    (void)a;
    int v;
    for (int n = 0; n < 14; n++) {
        xQueueReceive(q, &v, portMAX_DELAY);
        xSemaphoreTake(mu, portMAX_DELAY);
        say("%lu:%d ", xTaskGetTickCount(), v);
        xSemaphoreGive(mu);
    }
    say("\ntimers %d heap %u\nfim\n", timers, (unsigned)xPortGetFreeHeapSize());
    vTaskSuspend(0);
}
void busy(void *a) {
    (void)a;
    for (;;) {
        __NOP();
    }
}
void tick(TimerHandle_t t) {
    (void)t;
    timers++;
}
int main(void) {
    HAL_Init();
    clock72();
    clocks();
    serial();
    NVIC_SetPriorityGrouping(3);
    q = xQueueCreate(4, 4);
    mu = xSemaphoreCreateMutex();
    xTaskCreate(producer, "p1", 128, (void *)1, 2, 0);
    xTaskCreate(producer, "p2", 128, (void *)2, 2, 0);
    xTaskCreate(consumer, "c", 256, 0, 1, 0);
#ifdef BUSY
    xTaskCreate(busy, "b1", 128, 0, 1, 0);
#endif
    xTimerStart(xTimerCreate("t", 5, pdTRUE, 0, tick), 0);
    vTaskStartScheduler();
    for (;;) {
    }
}

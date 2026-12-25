// SPDX-License-Identifier: CC0-1.0
// Test program: blinks GPIO17 once per second. Built with ESP-IDF 5.5 for the esp32 target.
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"

#define LED_PIN GPIO_NUM_17

void app_main(void)
{
    // Configure GPIO as output
    gpio_reset_pin(LED_PIN);
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);

    while (1)
    {
        // Turn LED ON
        gpio_set_level(LED_PIN, 1);
        printf("LED ON\n");

        vTaskDelay(pdMS_TO_TICKS(1000));

        // Turn LED OFF
        gpio_set_level(LED_PIN, 0);
        printf("LED OFF\n");

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

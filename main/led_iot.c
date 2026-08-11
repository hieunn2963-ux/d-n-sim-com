#include "led_iot.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "LED_IOT";

void led_init(void) {
  gpio_reset_pin(GPIO_NUM);
  gpio_set_direction(GPIO_NUM, GPIO_MODE_OUTPUT);
}

void led_on(void) { gpio_set_level(GPIO_NUM, 1); }

void led_off(void) { gpio_set_level(GPIO_NUM, 0); }

void led_tonggle(void) {
  int level = gpio_get_level(GPIO_NUM);
  if (level == 1) {
    led_off();
  } else {
    led_on();
  }
}

void led_blink(uint8_t times, uint32_t delay_ms) {
  for (uint8_t i = 0; i < times; i++) {
    led_on();
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
    led_off();
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
  }
}

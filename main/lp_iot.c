/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#include "lp_iot.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "pluse.h"
#include "string.h"
#include "ulp_iot.h"
#include "ulp_lp_core.h"
#include <inttypes.h>
#include <stdio.h>

extern uint32_t ulp_debounce_counter;
extern uint32_t ulp_debounce_max;
extern uint32_t ulp_io_number;
extern uint32_t ulp_edge_count;
extern uint32_t ulp_wake_up_counter;
extern uint32_t ulp_edge_count_to_wake_up;
extern uint32_t ulp_timer_ticks_20ms;
extern uint32_t ulp_timer_target_sec;

extern const uint8_t ulp_iot_bin_start[] asm("_binary_ulp_iot_bin_start");
extern const uint8_t ulp_iot_bin_end[] asm("_binary_ulp_iot_bin_end");

static const char *TAG = "ULP_COUNT";
static const bool digitalin_enabled = true;
static const float digitalin_resolution = 1.0f;

static float digitalinValue = 0;

void init_ulp_program(void) { ulp_enter_sleep_mode(); }

void start_ulp_program(void) { ulp_enter_sleep_mode(); }

void ulp_enter_sleep_mode(void) {
  if (!digitalin_enabled) {
    return;
  }

  gpio_num_t gpio_num = JST_PULSE_GPIO;
  assert(rtc_gpio_is_valid_gpio(gpio_num) &&
         "GPIO used for pulse counting must be an RTC IO");

  ulp_io_number = (uint32_t)gpio_num;
  ulp_wake_up_counter = 0;
  ulp_edge_count_to_wake_up = 0; // Đếm ngầm, ULP làm Master thời gian đếm 60s
  ulp_timer_ticks_20ms = 0;      // Reset bộ đếm 60s về 0 khi bắt đầu ngủ
  ulp_timer_target_sec = 60;     // Hẹn 60 giây ULP tự đánh thức CPU chính

  // 1. Chuyển chân GPIO3 sang RTC/LP IO
  rtc_gpio_init(gpio_num);
  rtc_gpio_set_direction(gpio_num, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pulldown_en(gpio_num); // Bật Pull-Down (Luôn ở mức thấp 0V)
  rtc_gpio_pullup_dis(gpio_num);  // Tắt Pull-Up

  // 2. Nạp binary ULP (chỉ nạp 1 lần)
  static bool s_loaded = false;
  if (!s_loaded) {
    esp_err_t err = ulp_lp_core_load_binary(
        ulp_iot_bin_start, (size_t)(ulp_iot_bin_end - ulp_iot_bin_start));
    ESP_ERROR_CHECK(err);
    s_loaded = true;
  }

  // 3. Khởi chạy ULP LP-Core (chỉ chạy 1 lần, tránh crash khi gọi lại)
  static bool s_ulp_running = false;
  if (!s_ulp_running) {
    ulp_lp_core_cfg_t cfg = {
        .wakeup_source = ULP_LP_CORE_WAKEUP_SOURCE_LP_TIMER,
        .lp_timer_sleep_duration_us = 20000,
    };
    esp_err_t err = ulp_lp_core_run(&cfg);
    if (err == ESP_OK) {
      s_ulp_running = true;
    } else {
      ESP_LOGW(TAG, "ulp_lp_core_run non-zero result: %d", err);
    }
  }
}

uint32_t ulp_exit_sleep_mode(void) {
  // 1. Lấy toàn bộ số xung ULP đã đếm trong lúc ngủ
  uint32_t pulses = ulp_take_edge_count();

  // 2. Trả quyền điều khiển GPIO3 về lại cho Digital IO của Main CPU
  rtc_gpio_hold_dis(JST_PULSE_GPIO);
  rtc_gpio_deinit(JST_PULSE_GPIO);
  jst_hardware_init();
  return pulses;
}

uint32_t ulp_get_edge_count(void) { return ulp_edge_count; }

uint32_t ulp_take_edge_count(void) {
  uint32_t pulses = ulp_edge_count;
  ulp_edge_count -=
      pulses; // Tru so xung da doc, tránh mat xung neu ULP dang dem
  return pulses;
}

void ulp_set_wakeup_threshold(uint32_t threshold) {
  ulp_wake_up_counter = 0;
  ulp_edge_count_to_wake_up = threshold;
}

void update_digitalin_value(void) {
  ulp_rain_cnt_process();
  ESP_LOGI(TAG, "digitalin_resolution: %0.2f ", digitalin_resolution);
  ESP_LOGI(TAG, "digitalinValue: %0.2f ", digitalinValue);
}

void ulp_rain_cnt_init(void) {}

uint32_t ulp_rain_cnt_process(void) {
  uint32_t pulse_count_from_ulp = ulp_take_edge_count();
  digitalinValue += (float)(pulse_count_from_ulp * digitalin_resolution);
  if (pulse_count_from_ulp > 0) {
    ESP_LOGI(TAG, "ULP rain count: %" PRIu32, pulse_count_from_ulp);
  }
  return pulse_count_from_ulp;
}

float digitalin_get_value(void) { return digitalinValue; }

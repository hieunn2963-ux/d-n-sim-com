/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
/* ULP Example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include <stdio.h>
#include <inttypes.h>
#include "esp_sleep.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "ulp_lp_core.h"
#include "ulp_ulp_iot.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "string.h"
#include "esp_log.h"

extern uint32_t ulp_debounce_counter;
extern uint32_t ulp_debounce_max;
extern uint32_t ulp_io_number;
extern uint32_t ulp_edge_count;

extern const uint8_t ulp_ulp_iot_bin_start[] asm("_binary_ulp_ulp_iot_bin_start");
extern const uint8_t ulp_ulp_iot_bin_end[]   asm("_binary_ulp_ulp_iot_bin_end");

static const char* TAG = "ULP_COUNT";
static const bool digitalin_enabled = true;
static const float digitalin_resolution = 1.0f;

static float digitalinValue = 0;

void init_ulp_program(void)
{
	// Allocate memory for digitalin config
	if (!digitalin_enabled) {
		ESP_LOGW(TAG, "digital config is not enabled");
		return;
	}

        esp_err_t err = ulp_lp_core_load_binary(ulp_ulp_iot_bin_start,
            (size_t)(ulp_ulp_iot_bin_end - ulp_ulp_iot_bin_start));
        ESP_ERROR_CHECK(err);

    /* GPIO used for pulse counting. */
    gpio_num_t gpio_num = GPIO_NUM_3;
    int rtcio_num = rtc_io_number_get(gpio_num);
    assert(rtc_gpio_is_valid_gpio(gpio_num) && "GPIO used for pulse counting must be an RTC IO");

    /* Initialize some variables used by ULP program.
     * Each 'ulp_xyz' variable corresponds to 'xyz' variable in the ULP program.
     * These variables are declared in an auto generated header file,
     * 'ulp_main.h', name of this file is defined in component.mk as ULP_APP_NAME.
     * These variables are located in RTC_SLOW_MEM and can be accessed both by the
     * ULP and the main CPUs.
     *
     * Note that the ULP reads only the lower 16 bits of these variables.
     
    ulp_debounce_counter = 3;
    ulp_debounce_max = 3;*/
    ulp_io_number = rtcio_num; /* map from GPIO# to RTC_IO# */
//    ulp_edge_count_to_wake_up = 10;

    /* Initialize selected GPIO as RTC IO, enable input, disable pullup and pulldown */
    rtc_gpio_init(gpio_num);
    rtc_gpio_set_direction(gpio_num, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pulldown_dis(gpio_num);
    rtc_gpio_pullup_dis(gpio_num);
    rtc_gpio_hold_en(gpio_num);

#if CONFIG_IDF_TARGET_ESP32
    /* Disconnect GPIO12 and GPIO15 to remove current drain through
     * pullup/pulldown resistors on modules which have these (e.g. ESP32-WROVER)
     * GPIO12 may be pulled high to select flash voltage.
     */
    // rtc_gpio_isolate(GPIO_NUM_12);
    // rtc_gpio_isolate(GPIO_NUM_15);
#endif // CONFIG_IDF_TARGET_ESP32

    esp_deep_sleep_disable_rom_logging(); // suppress boot messages

    /* Configure LP-core: wake on LP timer (20ms) and LP IO events */
    ulp_lp_core_cfg_t cfg = {
        .wakeup_source = ULP_LP_CORE_WAKEUP_SOURCE_LP_TIMER | ULP_LP_CORE_WAKEUP_SOURCE_LP_IO,
        .lp_timer_sleep_duration_us = 20000,
    };

    err = ulp_lp_core_run(&cfg);
    ESP_ERROR_CHECK(err);
}

void update_digitalin_value(void)
{
//    const char* nvs_namespace = "plusecnt";
//    const char* count_key = "count";

//    ESP_ERROR_CHECK( nvs_flash_init() );
//    nvs_handle_t handle;
//    ESP_ERROR_CHECK( nvs_open(nvs_namespace, NVS_READWRITE, &handle));
    uint32_t pulse_count = 0;
//    esp_err_t err = nvs_get_u32(handle, count_key, &pulse_count);
//    assert(err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND);
//    printf("Read pulse count from NVS: %5" PRIu32"\n", pulse_count);

    /* ULP program counts signal edges, convert that to the number of pulses */
    uint32_t pulse_count_from_ulp = (ulp_edge_count & UINT16_MAX) / 2;
    
    /* In case of an odd number of edges, keep one until next time */
    ulp_edge_count = ulp_edge_count % 2;
    ESP_LOGI(TAG, "Pulse count from ULP: %5" PRIu32"\n", pulse_count_from_ulp);

	/* Save the new pulse count to NVS */
//    pulse_count += pulse_count_from_ulp;
//    ESP_ERROR_CHECK(nvs_set_u32(handle, count_key, pulse_count));
//    ESP_ERROR_CHECK(nvs_commit(handle));
//    nvs_close(handle);
//    printf("Wrote updated pulse count to NVS: %5" PRIu32"\n", pulse_count);

	pulse_count = pulse_count_from_ulp;
	digitalinValue = (float)(pulse_count * digitalin_resolution);
	ESP_LOGI(TAG, "digitalin_resolution: %0.2f ", digitalin_resolution);
	ESP_LOGI(TAG, "digitalinValue: %0.2f ", digitalinValue);
}

void ulp_rain_cnt_init(void)
{
	// No separate initialization required for this ULP app.
}

uint32_t ulp_rain_cnt_process(void)
{
	uint32_t pulse_count_from_ulp = (ulp_edge_count & UINT16_MAX) / 2;
	ulp_edge_count = ulp_edge_count % 2;
	digitalinValue = (float)(pulse_count_from_ulp * digitalin_resolution);
	ESP_LOGI(TAG, "ULP rain count: %5" PRIu32"\n", pulse_count_from_ulp);
	return pulse_count_from_ulp;
}

void start_ulp_program(void)
{
	init_ulp_program();
}

uint32_t ulp_get_edge_count(void)
{
	return ulp_edge_count;
}

uint32_t ulp_take_edge_count(void)
{
	uint32_t count = ulp_edge_count;
	ulp_edge_count = 0;
	return count;
}

float digitalin_get_value(void)
{
	return digitalinValue;
} 
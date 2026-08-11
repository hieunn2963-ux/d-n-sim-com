#include <stdio.h>
#include <string.h>
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "rtc_driver.h"
#include <stdbool.h>

static const char *TAG = "RTC";
static i2c_master_bus_handle_t s_bus_handle = NULL;
static i2c_master_dev_handle_t s_rtc_dev_handle = NULL;

static uint8_t bcd2dec(uint8_t val) {
    return (uint8_t)((val / 16 * 10) + (val % 16));
}

static uint8_t dec2bcd(uint8_t val) {
    return (uint8_t)((val / 10 * 16) + (val % 10));
}

esp_err_t rtc_init(void) {
    if (s_rtc_dev_handle != NULL) {
        return ESP_OK;
    }

    if (s_bus_handle == NULL) {
        i2c_master_bus_config_t bus_config = {
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .i2c_port = I2C_NUM_0,
            .scl_io_num = I2C_MASTER_SCL_IO,
            .sda_io_num = I2C_MASTER_SDA_IO,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };

        esp_err_t err = i2c_new_master_bus(&bus_config, &s_bus_handle);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            ESP_LOGE(TAG, "i2c_new_master_bus failed: %s", esp_err_to_name(err));
            return err;
        }
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = RTC_I2C_ADDR,
        .scl_speed_hz = I2C_MASTER_FREQ_HZ,
    };

    esp_err_t err = i2c_master_bus_add_device(s_bus_handle, &dev_cfg, &s_rtc_dev_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_master_bus_add_device failed: %s", esp_err_to_name(err));
        return err;
    }

    return ESP_OK;
}

esp_err_t rtc_get_time(struct tm *timeinfo) {
    if (timeinfo == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_rtc_dev_handle == NULL) {
        esp_err_t init_err = rtc_init();
        if (init_err != ESP_OK) return init_err;
    }

    uint8_t reg_addr = 0x00;
    uint8_t data[7] = {0};

    esp_err_t ret = i2c_master_transmit_receive(s_rtc_dev_handle, &reg_addr, 1, data, 7, pdMS_TO_TICKS(1000));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Read RTC failed: %s", esp_err_to_name(ret));
        return ret;
    }

    memset(timeinfo, 0, sizeof(*timeinfo));
    timeinfo->tm_sec  = bcd2dec(data[0] & 0x7F);
    timeinfo->tm_min  = bcd2dec(data[1]);
    timeinfo->tm_hour = bcd2dec(data[2] & 0x3F);
    uint8_t wday      = bcd2dec(data[3] & 0x07);
    timeinfo->tm_wday = (wday == 7) ? 0 : wday;
    timeinfo->tm_mday = bcd2dec(data[4]);
    timeinfo->tm_mon  = bcd2dec(data[5] & 0x7F) - 1;
    timeinfo->tm_year = bcd2dec(data[6]) + 100;
    return ESP_OK;
}

esp_err_t rtc_set_time(struct tm *timeinfo) {
    if (timeinfo == NULL) return ESP_ERR_INVALID_ARG;
    if (s_rtc_dev_handle == NULL) {
        esp_err_t init_err = rtc_init();
        if (init_err != ESP_OK) return init_err;
    }

    uint8_t buf[8];
    buf[0] = 0x00;
    buf[1] = dec2bcd((uint8_t)timeinfo->tm_sec) & 0x7F;
    buf[2] = dec2bcd((uint8_t)timeinfo->tm_min);
    buf[3] = dec2bcd((uint8_t)timeinfo->tm_hour);
    uint8_t weekday = (timeinfo->tm_wday == 0) ? 7 : (uint8_t)timeinfo->tm_wday;
    buf[4] = dec2bcd(weekday);
    buf[5] = dec2bcd((uint8_t)timeinfo->tm_mday);
    buf[6] = dec2bcd((uint8_t)(timeinfo->tm_mon + 1));
    buf[7] = dec2bcd((uint8_t)(timeinfo->tm_year - 100));

    esp_err_t ret = i2c_master_transmit(s_rtc_dev_handle, buf, sizeof(buf), pdMS_TO_TICKS(1000));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Write RTC failed: %s", esp_err_to_name(ret));
        return ret;
    }
    return ESP_OK;
}
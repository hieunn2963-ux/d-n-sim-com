#include <stdio.h>
#include <string.h>
#include "driver/i2c.h"
#include "esp_log.h"
#include "rtc_driver.h"
#include <stdbool.h>

static const char *TAG = "RTC";
static const i2c_port_t I2C_MASTER_PORT = I2C_NUM_0;
static bool s_i2c_initialized = false;

static uint8_t bcd2dec(uint8_t val) {
    return (uint8_t)((val / 16 * 10) + (val % 16));
}

static uint8_t dec2bcd(uint8_t val) {
    return (uint8_t)((val / 10 * 16) + (val % 10));
}

#include <stdbool.h>
esp_err_t rtc_init(void) {
    if (s_i2c_initialized) {
        return ESP_OK;
    }

    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_MASTER_FREQ_HZ,
    };

    esp_err_t err = i2c_param_config(I2C_MASTER_PORT, &conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_param_config failed: %s", esp_err_to_name(err));
        return err;
    }

    err = i2c_driver_install(I2C_MASTER_PORT, conf.mode, 0, 0, 0);
    if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "I2C driver already installed");
        s_i2c_initialized = true;
        return ESP_OK;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_driver_install failed: %s", esp_err_to_name(err));
        return err;
    }

    s_i2c_initialized = true;
    return ESP_OK;
}

esp_err_t rtc_get_time(struct tm *timeinfo) {
    if (timeinfo == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t data[7] = {0};

    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    if (!cmd) {
        return ESP_ERR_NO_MEM;
    }

    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (RTC_I2C_ADDR << 1) | I2C_MASTER_WRITE, true);
    i2c_master_write_byte(cmd, 0x00, true);

    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (RTC_I2C_ADDR << 1) | I2C_MASTER_READ, true);
    i2c_master_read(cmd, data, 6, I2C_MASTER_ACK);
    i2c_master_read_byte(cmd, data + 6, I2C_MASTER_NACK);
    i2c_master_stop(cmd);

    esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_PORT, cmd, pdMS_TO_TICKS(1000));
    i2c_cmd_link_delete(cmd);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Read RTC failed: %s", esp_err_to_name(ret));
        return ret;
    }

    memset(timeinfo, 0, sizeof(*timeinfo));
    timeinfo->tm_sec  = bcd2dec(data[0] & 0x7F);
    timeinfo->tm_min  = bcd2dec(data[1]);
    timeinfo->tm_hour = bcd2dec(data[2] & 0x3F);
    timeinfo->tm_mday = bcd2dec(data[4]);
    timeinfo->tm_mon  = bcd2dec(data[5] & 0x7F) - 1;
    timeinfo->tm_year = bcd2dec(data[6]) + 100;
    return ESP_OK;
}

esp_err_t rtc_set_time(struct tm *timeinfo) {
    if (timeinfo == NULL) return ESP_ERR_INVALID_ARG;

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

    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    if (!cmd) return ESP_ERR_NO_MEM;

    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (RTC_I2C_ADDR << 1) | I2C_MASTER_WRITE, true);
    i2c_master_write(cmd, buf, sizeof(buf), true);
    i2c_master_stop(cmd);

    esp_err_t ret = i2c_master_cmd_begin(I2C_MASTER_PORT, cmd, pdMS_TO_TICKS(1000));
    i2c_cmd_link_delete(cmd);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Write RTC failed: %s", esp_err_to_name(ret));
        return ret;
    }
    return ESP_OK;
}
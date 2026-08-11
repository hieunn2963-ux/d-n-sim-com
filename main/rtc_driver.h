#ifndef RTC_DRIVER_H
#define RTC_DRIVER_H

#include "esp_err.h"
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include <time.h>

// Định nghĩa chân I2C theo yêu cầu của bạn
#define I2C_MASTER_SCL_IO           0 // Chân SCL
#define I2C_MASTER_SDA_IO           1 // Chân SDA
#define I2C_MASTER_FREQ_HZ          100000 // Tần số 100kHz     
#define RTC_I2C_ADDR                0x68 

// Khai báo các hàm
esp_err_t rtc_init(void);
esp_err_t rtc_get_time(struct tm *timeinfo);
esp_err_t rtc_set_time(struct tm *timeinfo);

#endif
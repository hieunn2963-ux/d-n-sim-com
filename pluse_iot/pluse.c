#include <stdio.h>
#include "esp_log.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "pluse.h"

static const char *PLUSE_TAG = "PLUSE";

// Hàm cấu hình chân GPIO để đọc xung từ cảm biến
void jst_hardware_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << JST_PULSE_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
}

// Cấu hình Wakeup từ Sleep
void jst_enable_deep_sleep_wakeup(void)
{
    gpio_wakeup_enable(JST_PULSE_GPIO, GPIO_INTR_HIGH_LEVEL);
    esp_sleep_enable_ulp_wakeup();

#ifdef ESP_PD_DOMAIN_RTC_PERIPH
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
#endif

    ESP_LOGI(PLUSE_TAG, "Da cau hinh IO%d cho wakeup sleep", JST_PULSE_GPIO);
}

// Hàm đọc trạng thái chân GPIO (Trả về 0 hoặc 1)
int jst_check_pulse_status(void)
{
    return gpio_get_level(JST_PULSE_GPIO);
}
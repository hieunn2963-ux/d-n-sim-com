#include "pluse.h"
#include "driver/gpio.h"

void jst_hardware_init(void) {
  gpio_reset_pin(JST_PULSE_GPIO);
  gpio_set_direction(JST_PULSE_GPIO, GPIO_MODE_INPUT);
  gpio_pulldown_en(JST_PULSE_GPIO); // Bật Pull-Down (Mặc định ở mức thấp 0V)
  gpio_pullup_dis(JST_PULSE_GPIO);  // Tắt Pull-Up
}

int jst_check_pulse_status(void) { return gpio_get_level(JST_PULSE_GPIO); }

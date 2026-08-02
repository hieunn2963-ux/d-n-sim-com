#ifndef PLUSE_H
#define PLUSE_H

#include "driver/gpio.h"

// Khai báo chân GPIO 3 dùng đếm xung
#define JST_PULSE_GPIO GPIO_NUM_3

void jst_hardware_init(void);
void jst_enable_deep_sleep_wakeup(void);
int jst_check_pulse_status(void);

#endif // PLUSE_H
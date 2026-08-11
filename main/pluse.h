#ifndef PLUSE_H
#define PLUSE_H

#include "driver/gpio.h"
#define JST_PULSE_GPIO GPIO_NUM_3

void jst_hardware_init(void);
int jst_check_pulse_status(void);

#endif // PLUSE_H
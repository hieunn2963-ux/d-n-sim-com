#ifndef LED_IOT_H
#define LED_IOT_H

#include "driver/gpio.h"

#define GPIO_NUM 15

void led_init(void);
void led_on(void);
void led_off(void);
void led_tonggle(void);
void led_blink(uint8_t times, uint32_t delay_ms);

#endif
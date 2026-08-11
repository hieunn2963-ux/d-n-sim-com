/*
 * lp_iot.h
 */
#ifndef LP_IOT_H
#define LP_IOT_H

#include "driver/gpio.h"
#include <inttypes.h>
#include <stdbool.h>


#define JST_PULSE_GPIO GPIO_NUM_3

void init_ulp_program(void);
void start_ulp_program(void);

void ulp_enter_sleep_mode(void);
uint32_t ulp_exit_sleep_mode(void);

uint32_t ulp_get_edge_count(void);
uint32_t ulp_take_edge_count(void);
void ulp_set_wakeup_threshold(uint32_t threshold);

uint32_t ulp_rain_cnt_process(void);
void update_digitalin_value(void);
float digitalin_get_value(void);

#endif

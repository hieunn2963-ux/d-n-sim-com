#ifndef MAIN_ULP_COUNT_H_
#define MAIN_ULP_COUNT_H_
#include <stdbool.h>
#include <inttypes.h>
#include <stdint.h>

void update_digitalin_value(void);

void init_ulp_program(void);

float digitalin_get_value(void);

void ulp_rain_cnt_init(void);

uint32_t ulp_rain_cnt_process(void);

uint32_t ulp_get_edge_count(void);

uint32_t ulp_take_edge_count(void);



#endif /* MAIN_ULP_COUNT_H_ */
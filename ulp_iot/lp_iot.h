/*
 * ulp_count.h
 *
 *  Created on: Apr 25, 2025
 *      Author: Admin
 */
#ifndef LP_IOT_H
#define LP_IOT_H
#include <stdbool.h>
#include <inttypes.h>

void update_digitalin_value(void);

void init_ulp_program(void);

float digitalin_get_value (void);


#endif /* LP_IOT_H */

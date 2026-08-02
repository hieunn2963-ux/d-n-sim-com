/*
 * File: ulp_main.c
 * Target: ESP32-C6 LP-Core (RISC-V)
 * Description: Quét trạng thái chân IO liên tục, lọc nhiễu, đếm xung và đánh thức CPU chính.
 */

#include <stdint.h>
#include <stdbool.h>
#include "ulp_lp_core.h"
#include "ulp_lp_core_gpio.h"
#include "ulp_lp_core_utils.h"
              // Chân LP_IO_NUM_3
volatile uint32_t edge_count = 0;             // Thay thế cho g_total_pulses

int main(void) {
    uint32_t last_stable_state = ulp_lp_core_gpio_get_level();
    uint32_t current_count = 0;

    while (1) {
        uint32_t current_state = ulp_lp_core_gpio_get_level();

        if (last_stable_state == 0 && current_state == 1) {
            edge_count++;
            current_count = edge_count;
        }

        last_stable_state = current_state;
        ulp_lp_core_delay_us(2000);
    }

    return 0;
}
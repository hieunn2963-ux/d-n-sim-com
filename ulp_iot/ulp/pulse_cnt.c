/*
 * ULP RISC-V: pulse_cnt.c
 */

#include <stdint.h>
#include "ulp_lp_core.h"
#include "ulp_lp_core_gpio.h"

// Khai báo hàm wake_up nằm ở file wake_up.c
extern void wake_up_main_processor(void);

/* Biến chia sẻ với CPU chính */
volatile uint32_t next_edge = 0;
volatile uint32_t debounce_counter = 0;
volatile uint32_t debounce_max_count = 0;
volatile uint32_t edge_count = 0;
volatile uint32_t edge_count_to_wake_up = 0;
volatile uint32_t io_number = 0;

int main(void)
{
    // Đọc mức logic của chân GPIO
    uint32_t current_level = ulp_lp_core_gpio_get_level((gpio_num_t)io_number);

    // Kiểm tra đảo cạnh
    if (current_level == next_edge) {
        if (debounce_counter == 0) {
            debounce_counter = debounce_max_count;
            next_edge = !next_edge;
            edge_count++;

            // Nếu đạt đủ số xung thì gọi hàm đánh thức CPU chính
            if (edge_count_to_wake_up > 0 && edge_count >= edge_count_to_wake_up) {
                wake_up_main_processor();
            }
        } else {
            debounce_counter--;
        }
    } else {
        debounce_counter = debounce_max_count;
    }

    return 0;
}
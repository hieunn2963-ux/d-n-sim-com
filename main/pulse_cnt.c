/*
 * ULP RISC-V: pulse_cnt.c
 * ULP đếm xung cảm biến khi CPU ngủ (Light Sleep)
 * Pull-down nội bật -> Mặc định: LOW (0V), khi có xung: HIGH (3.3V) -> Rising Edge (0 -> 1)
 */

#include "ulp_lp_core.h"
#include "ulp_lp_core_gpio.h"
#include <stdbool.h>
#include <stdint.h>

extern void wake_up_main_processor(void);

/* Biến chia sẻ với CPU chính qua RTC Slow Memory */
volatile uint32_t debounce_counter = 0;
volatile uint32_t debounce_max = 1; // ~20ms debounce
volatile uint32_t edge_count = 0;
volatile uint32_t wake_up_counter = 0;
volatile uint32_t edge_count_to_wake_up = 0;
volatile uint32_t io_number = 3; // Chân GPIO3 (LP_IO_NUM_3)

// Trạng thái trước đó của GPIO (Mặc định 0V)
volatile uint32_t prev_level = 0;
static bool s_initialized = false;

volatile uint32_t timer_ticks_20ms = 0;
volatile uint32_t timer_target_sec = 60; // Mặc định 60 giây ULP tự đánh thức CPU

int main(void) {

  // 1. Đếm thời gian hẹn giờ 60s từ ULP LP-Core (20ms mỗi chu kỳ)
  if (timer_target_sec > 0) {
    timer_ticks_20ms++;
    if (timer_ticks_20ms >= (timer_target_sec * 50)) { // 50 * 20ms = 1000ms (3000 ticks = 60s)
      timer_ticks_20ms = 0;
      wake_up_main_processor();
    }
  }

  // Đọc mức logic hiện tại của chân GPIO từ ULP LP-Core
  uint32_t current_level = ulp_lp_core_gpio_get_level((lp_io_num_t)io_number);

  if (!s_initialized) {
    prev_level = current_level;
    s_initialized = true;
    return 0;
  }

  if (debounce_counter > 0) {
    debounce_counter--;
  }

  // Phát hiện sườn lên (Mặc định LOW 0V -> khi có xung: HIGH 3.3V)
  if (prev_level == 0 && current_level == 1) {
    if (debounce_counter == 0) {
      edge_count++;
      wake_up_counter++;
      debounce_counter = debounce_max;

      // Đánh thức CPU chính nếu cấu hình edge_count_to_wake_up > 0
      if (edge_count_to_wake_up > 0 &&
          wake_up_counter >= edge_count_to_wake_up) {
        wake_up_counter = 0;
        wake_up_main_processor();
      }
    }
  }

  // Cập nhật trạng thái cho chu kỳ tiếp theo
  prev_level = current_level;

  return 0;
}
/*
 * ULP RISC-V: wake_up.c
 */
#include "ulp_lp_core_utils.h"

void wake_up_main_processor(void)
{
    ulp_lp_core_wakeup_main_processor();
}
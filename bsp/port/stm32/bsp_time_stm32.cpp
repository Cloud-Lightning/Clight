#include "bsp_time.h"

extern "C" {
#include "main.h"
}

uint32_t bsp_time_millis(void)
{
    return HAL_GetTick();
}

void bsp_time_delay_ms(uint32_t delay_ms)
{
    HAL_Delay(delay_ms);
}

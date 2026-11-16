#ifndef BSP_TIME_H
#define BSP_TIME_H

#include "bsp_common.h"

#ifdef __cplusplus
extern "C" {
#endif

uint32_t bsp_time_millis(void);
void bsp_time_delay_ms(uint32_t delay_ms);

#ifdef __cplusplus
}
#endif

#endif /* BSP_TIME_H */

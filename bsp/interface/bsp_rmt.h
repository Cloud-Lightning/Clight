#ifndef BSP_RMT_H
#define BSP_RMT_H

#include "bsp_common.h"
#include "board_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef BSP_RMT_LIST
#define BSP_RMT_LIST(X) \
    X(BSP_RMT_MAIN, 0U, 0U)
#endif

typedef enum {
#define BSP_RMT_ENUM_ITEM(name, channel, has_pinmux) name,
    BSP_RMT_LIST(BSP_RMT_ENUM_ITEM)
#undef BSP_RMT_ENUM_ITEM
    BSP_RMT_MAX
} bsp_rmt_instance_t;

int32_t bsp_rmt_init(bsp_rmt_instance_t instance);
int32_t bsp_rmt_ws2812_write(bsp_rmt_instance_t instance, const uint8_t *grb_data, uint16_t len);
int32_t bsp_rmt_wait_done(bsp_rmt_instance_t instance, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif

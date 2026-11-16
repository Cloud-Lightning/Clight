/**
 * @file bsp_reset.h
 * @brief BSP system reset interface
 */

#ifndef BSP_RESET_H
#define BSP_RESET_H

#include "bsp_common.h"

#define BSP_RESET_FEATURE_SYSTEM (1U << 0)

#include "board_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef BSP_RESET_LIST
#define BSP_RESET_LIST(X) \
    X(BSP_RESET_MAIN, BSP_RESET_FEATURE_SYSTEM)
#endif

typedef enum {
#define BSP_RESET_ENUM_ITEM(name, features) name,
    BSP_RESET_LIST(BSP_RESET_ENUM_ITEM)
#undef BSP_RESET_ENUM_ITEM
    BSP_RESET_MAX
} bsp_reset_instance_t;

int32_t bsp_reset_system(bsp_reset_instance_t instance);

#ifdef __cplusplus
}
#endif

#endif /* BSP_RESET_H */

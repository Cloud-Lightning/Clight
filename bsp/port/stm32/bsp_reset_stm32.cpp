#include "bsp_reset.h"

typedef struct {
    uint32_t features;
} reset_map_t;

#define BSP_RESET_MAP_ITEM(name, features) { features },
static const reset_map_t s_reset_map[BSP_RESET_MAX] = {
    BSP_RESET_LIST(BSP_RESET_MAP_ITEM)
};
#undef BSP_RESET_MAP_ITEM

int32_t bsp_reset_system(bsp_reset_instance_t instance)
{
    if (instance >= BSP_RESET_MAX) {
        return BSP_ERROR_PARAM;
    }
    if ((s_reset_map[instance].features & BSP_RESET_FEATURE_SYSTEM) == 0U) {
        return BSP_ERROR_UNSUPPORTED;
    }

    NVIC_SystemReset();
    return BSP_OK;
}

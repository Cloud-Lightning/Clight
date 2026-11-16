#include "bsp_ewdg.h"

/*
 * A board with no watchdog has an empty BSP_EWDG_LIST, i.e. BSP_EWDG_HAS_PORT == 0.
 * The map array below would then be a zero-length array, so compile the real
 * backend only when the board actually has a port and fall back to
 * "unsupported" stubs otherwise. This keeps every board linkable without
 * forcing it to carry a watchdog.
 *
 * NOTE: use the BSP_EWDG_HAS_PORT macro (a #define derived in bsp_ewdg.h),
 * NOT the BSP_EWDG_MAX enum, which the preprocessor always treats as 0 inside
 * an #if -- that bug silently compiled this whole backend into the stub.
 */
#if BSP_EWDG_HAS_PORT

typedef struct {
    IWDG_TypeDef *base;
    uint32_t clock_name;
    uint32_t features;
    bool initialized;
} ewdg_map_t;

#define BSP_EWDG_MAP_ITEM(name, base, clk, features) { base, clk, features, false },
static ewdg_map_t s_ewdg_map[BSP_EWDG_MAX] = {
    BSP_EWDG_LIST(BSP_EWDG_MAP_ITEM)
};
#undef BSP_EWDG_MAP_ITEM

static uint32_t iwdg_update_flags(void)
{
    uint32_t flags = IWDG_SR_PVU | IWDG_SR_RVU;
#ifdef IWDG_SR_WVU
    flags |= IWDG_SR_WVU;
#endif
    return flags;
}

static int32_t iwdg_wait_ready(IWDG_TypeDef *base)
{
#ifdef HAL_MODULE_ENABLED
    const uint32_t start = HAL_GetTick();
    const uint32_t flags = iwdg_update_flags();
    for (;;) {
        if ((base->SR & flags) == 0U) {
            return BSP_OK;
        }
        base->KR = 0xAAAAU;
        if ((HAL_GetTick() - start) >= 100U) {
            return BSP_ERROR_TIMEOUT;
        }
    }
#else
    const uint32_t flags = iwdg_update_flags();
    for (uint32_t timeout = 0U; timeout < 1000000UL; ++timeout) {
        if ((base->SR & flags) == 0U) {
            return BSP_OK;
        }
        base->KR = 0xAAAAU;
    }
    return BSP_ERROR_TIMEOUT;
#endif
}

static int32_t iwdg_wait_lsi_ready(void)
{
    for (uint32_t timeout = 0U; timeout < 1000000UL; ++timeout) {
        if ((RCC->CSR & RCC_CSR_LSIRDY) != 0U) {
            return BSP_OK;
        }
    }
    return BSP_ERROR_TIMEOUT;
}

static int32_t iwdg_enable_lsi_clock(void)
{
#ifdef __HAL_RCC_LSI_ENABLE
    __HAL_RCC_LSI_ENABLE();
#else
    RCC->CSR |= RCC_CSR_LSION;
#endif
    return iwdg_wait_lsi_ready();
}

static int32_t iwdg_pick_timing(uint32_t timeout_ms, uint32_t *prescaler_code, uint32_t *reload)
{
    static const uint16_t prescalers[] = {4U, 8U, 16U, 32U, 64U, 128U, 256U};
    constexpr uint32_t lsi_hz = 32000U;

    for (uint32_t i = 0U; i < (sizeof(prescalers) / sizeof(prescalers[0])); ++i) {
        const uint64_t ticks = (static_cast<uint64_t>(timeout_ms) * lsi_hz) / (1000ULL * prescalers[i]);
        if ((ticks > 0ULL) && (ticks <= 4096ULL)) {
            *prescaler_code = i;
            *reload = static_cast<uint32_t>(ticks - 1ULL);
            return BSP_OK;
        }
    }
    return BSP_ERROR_PARAM;
}

int32_t bsp_ewdg_init(bsp_ewdg_instance_t instance, uint32_t timeout_ms)
{
    if ((instance >= BSP_EWDG_MAX) || (timeout_ms == 0U)) {
        return BSP_ERROR_PARAM;
    }
    ewdg_map_t *map = &s_ewdg_map[instance];
    if (((map->features & BSP_EWDG_FEATURE_INIT) == 0U) || (map->base == nullptr)) {
        return BSP_ERROR_UNSUPPORTED;
    }

    const int32_t clock_status = iwdg_enable_lsi_clock();
    if (clock_status != BSP_OK) {
        return clock_status;
    }

    uint32_t prescaler_code = 0U;
    uint32_t reload = 0U;
    const int32_t timing_status = iwdg_pick_timing(timeout_ms, &prescaler_code, &reload);
    if (timing_status != BSP_OK) {
        return timing_status;
    }

    IWDG_TypeDef *base = map->base;
    base->KR = 0xCCCCU;
    base->KR = 0x5555U;
    base->PR = prescaler_code & IWDG_PR_PR;
    base->RLR = reload & IWDG_RLR_RL;
    if (iwdg_wait_ready(base) != BSP_OK) {
        return BSP_ERROR_TIMEOUT;
    }
    base->KR = 0xAAAAU;
    map->initialized = true;
    return BSP_OK;
}

int32_t bsp_ewdg_refresh(bsp_ewdg_instance_t instance)
{
    if (instance >= BSP_EWDG_MAX) {
        return BSP_ERROR_PARAM;
    }
    ewdg_map_t *map = &s_ewdg_map[instance];
    if (((map->features & BSP_EWDG_FEATURE_REFRESH) == 0U) || (map->base == nullptr)) {
        return BSP_ERROR_UNSUPPORTED;
    }
    if (!map->initialized) {
        return BSP_ERROR;
    }
    map->base->KR = 0xAAAAU;
    return BSP_OK;
}

int32_t bsp_ewdg_deinit(bsp_ewdg_instance_t instance)
{
    if (instance >= BSP_EWDG_MAX) {
        return BSP_ERROR_PARAM;
    }
    return BSP_ERROR_UNSUPPORTED;
}

#else /* !BSP_EWDG_HAS_PORT -- this board has no watchdog port */

int32_t bsp_ewdg_init(bsp_ewdg_instance_t instance, uint32_t timeout_ms)
{
    (void) instance;
    (void) timeout_ms;
    return BSP_ERROR_UNSUPPORTED;
}

int32_t bsp_ewdg_refresh(bsp_ewdg_instance_t instance)
{
    (void) instance;
    return BSP_ERROR_UNSUPPORTED;
}

int32_t bsp_ewdg_deinit(bsp_ewdg_instance_t instance)
{
    (void) instance;
    return BSP_ERROR_UNSUPPORTED;
}

#endif /* BSP_EWDG_MAX */

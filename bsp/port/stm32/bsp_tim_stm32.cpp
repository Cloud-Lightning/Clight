#include "bsp_tim.h"

#include <cstdint>

extern "C" {
#include "tim.h"
}

#ifndef BSP_STM32_FRAMEWORK_OWNS_TIM_IRQ_HANDLERS
#define BSP_STM32_FRAMEWORK_OWNS_TIM_IRQ_HANDLERS 0
#endif

extern "C" void Default_Handler(void);
extern "C" void bsp_stm32_pwm_period_callback(TIM_HandleTypeDef *htim) __attribute__((weak));

typedef struct {
    TIM_TypeDef *base;
    IRQn_Type irq;
    uint32_t features;
    bool has_pinmux;
    TIM_HandleTypeDef *handle;
    void (*init_fn)(void);
    bool internal_handle;
    bool initialized;
    bool oneshot;
    bsp_tim_event_callback_t callback;
    void *callback_arg;
} tim_map_t;

/*
 * Binding guards must come from the BOARD, not from the chip.
 *
 * CMSIS defines TIM1/TIM2/TIM3/... for every instance the *silicon* has, but
 * htimN / MX_TIMN_Init only exist for the instances *this project* generated in
 * CubeMX. A bare `#if defined(TIM3)` therefore references htim3 on boards that
 * never generated it -- a hard link error, and the core of the "one framework,
 * many boards" conflict.
 *
 * `BSP_STM32_ENABLE_<PERIPH>_BINDING` is the framework's existing switch for
 * exactly this (it was already used for USART1 / SPI2 / SPI6 / TIM12). The board
 * must define it in board_config.h for every peripheral whose CubeMX handle it
 * owns. Without it the peripheral is simply not bound, instead of not building.
 */
#if defined(TIM1) && defined(BSP_STM32_ENABLE_TIM1_BINDING)
static void tim_init_fn_tim1()
{
    MX_TIM1_Init();
}
#endif

#if defined(TIM2) && defined(BSP_STM32_ENABLE_TIM2_BINDING)
static void tim_init_fn_tim2()
{
    MX_TIM2_Init();
}
#endif

#if defined(TIM3) && defined(BSP_STM32_ENABLE_TIM3_BINDING)
static void tim_init_fn_tim3()
{
    MX_TIM3_Init();
}
#endif

#if defined(TIM12) && defined(BSP_STM32_ENABLE_TIM12_BINDING)
static void tim_init_fn_tim12()
{
    MX_TIM12_Init();
}
#endif

#define BSP_TIM_MAP_ITEM(name, base, irq, features, has_pinmux) { base, irq, features, (has_pinmux) != 0U, nullptr, nullptr, false, false, false, nullptr, nullptr },
static tim_map_t s_tim_map[BSP_TIM_MAX] = {
    BSP_TIM_LIST(BSP_TIM_MAP_ITEM)
};
#undef BSP_TIM_MAP_ITEM

static void attach_tim_bindings()
{
    static bool attached = false;
    if (attached) {
        return;
    }

    for (std::uint32_t index = 0; index < BSP_TIM_MAX; ++index) {
        auto &map = s_tim_map[index];
#if defined(TIM1) && defined(BSP_STM32_ENABLE_TIM1_BINDING)
        if (map.base == TIM1) {
            map.handle = &htim1;
            map.init_fn = tim_init_fn_tim1;
            continue;
        }
#endif
#if defined(TIM2) && defined(BSP_STM32_ENABLE_TIM2_BINDING)
        if (map.base == TIM2) {
            map.handle = &htim2;
            map.init_fn = tim_init_fn_tim2;
            continue;
        }
#endif
#if defined(TIM3) && defined(BSP_STM32_ENABLE_TIM3_BINDING)
        if (map.base == TIM3) {
            map.handle = &htim3;
            map.init_fn = tim_init_fn_tim3;
            continue;
        }
#endif
#if defined(TIM12) && defined(BSP_STM32_ENABLE_TIM12_BINDING)
        if (map.base == TIM12) {
            map.handle = &htim12;
            map.init_fn = tim_init_fn_tim12;
            continue;
        }
#endif
    }
    attached = true;
}

static int32_t ensure_tim_initialized(bsp_tim_instance_t timer)
{
    if (timer >= BSP_TIM_MAX) {
        return BSP_ERROR_PARAM;
    }

    attach_tim_bindings();
    auto &map = s_tim_map[timer];
    if (!map.has_pinmux) {
        return BSP_ERROR_UNSUPPORTED;
    }
    if (map.handle == nullptr) {
        return BSP_ERROR_PARAM;
    }
    if (!map.initialized) {
        if ((map.handle->Instance != map.base) && (map.init_fn != nullptr)) {
            map.init_fn();
        }
        if (map.handle->Instance != map.base) {
            return BSP_ERROR_PARAM;
        }
        map.initialized = true;
    }
    return BSP_OK;
}

static bool tim_supports_mode(const tim_map_t &map, bsp_tim_mode_t mode)
{
    switch (mode) {
    case BSP_TIM_MODE_PERIODIC:
        return (map.features & BSP_TIM_FEATURE_PERIODIC) != 0U;
    case BSP_TIM_MODE_ONESHOT:
        return (map.features & BSP_TIM_FEATURE_ONESHOT) != 0U;
    case BSP_TIM_MODE_CAPTURE_RISING:
        return (map.features & BSP_TIM_FEATURE_CAPTURE) != 0U;
    case BSP_TIM_MODE_COMPARE:
        return (map.features & BSP_TIM_FEATURE_COMPARE) != 0U;
    default:
        return false;
    }
}

static bool irq_has_real_handler(IRQn_Type irq)
{
    if (irq < 0) {
        return false;
    }

    const auto vector_index = static_cast<std::uint32_t>(irq) + 16U;
    const auto *vector_table = reinterpret_cast<const std::uintptr_t *>(SCB->VTOR);
    const auto handler = vector_table[vector_index] & ~static_cast<std::uintptr_t>(1U);
    const auto default_handler = reinterpret_cast<std::uintptr_t>(&Default_Handler) & ~static_cast<std::uintptr_t>(1U);
    return (handler != 0U) && (handler != default_handler);
}

int32_t bsp_tim_init(bsp_tim_instance_t timer, bsp_tim_mode_t mode, uint32_t period_ticks)
{
    const auto init_status = ensure_tim_initialized(timer);
    if (init_status != BSP_OK) {
        return init_status;
    }

    auto &map = s_tim_map[timer];
    if (!tim_supports_mode(map, mode)) {
        return BSP_ERROR_UNSUPPORTED;
    }
    if ((mode == BSP_TIM_MODE_CAPTURE_RISING) || (mode == BSP_TIM_MODE_COMPARE)) {
        return BSP_ERROR_UNSUPPORTED;
    }

    map.oneshot = (mode == BSP_TIM_MODE_ONESHOT);
    if (period_ticks > 0U) {
        map.handle->Init.Prescaler = BSP_TIM_MAIN_DEFAULT_PRESCALER;
        map.handle->Init.Period = period_ticks - 1U;
        if (HAL_TIM_Base_Init(map.handle) != HAL_OK) {
            return BSP_ERROR;
        }
    }

    __HAL_TIM_SET_COUNTER(map.handle, 0U);
    return BSP_OK;
}

static uint32_t trigger_output_to_hal(bsp_tim_trigger_output_t output)
{
    switch (output) {
    case BSP_TIM_TRIGGER_OUTPUT_UPDATE:
        return TIM_TRGO_UPDATE;
    case BSP_TIM_TRIGGER_OUTPUT_OC1:
        return TIM_TRGO_OC1;
    case BSP_TIM_TRIGGER_OUTPUT_OC2:
        return TIM_TRGO_OC2REF;
    case BSP_TIM_TRIGGER_OUTPUT_OC3:
        return TIM_TRGO_OC3REF;
    case BSP_TIM_TRIGGER_OUTPUT_OC4:
        return TIM_TRGO_OC4REF;
    case BSP_TIM_TRIGGER_OUTPUT_DISABLE:
    default:
        return TIM_TRGO_RESET;
    }
}

static uint32_t timer_source_clock_hz(TIM_TypeDef *timer)
{
    RCC_ClkInitTypeDef clk_config = {};
    uint32_t flash_latency = 0U;
    HAL_RCC_GetClockConfig(&clk_config, &flash_latency);

#if defined(TIM1) || defined(TIM8) || defined(TIM15) || defined(TIM16) || defined(TIM17)
    const bool apb2_timer =
#if defined(TIM1)
        (timer == TIM1) ||
#endif
#if defined(TIM8)
        (timer == TIM8) ||
#endif
#if defined(TIM15)
        (timer == TIM15) ||
#endif
#if defined(TIM16)
        (timer == TIM16) ||
#endif
#if defined(TIM17)
        (timer == TIM17) ||
#endif
        false;
    if (apb2_timer) {
        const uint32_t pclk = HAL_RCC_GetPCLK2Freq();
        return (clk_config.APB2CLKDivider == RCC_HCLK_DIV1) ? pclk : (pclk * 2U);
    }
#else
    (void) timer;
#endif

    const uint32_t pclk = HAL_RCC_GetPCLK1Freq();
    return (clk_config.APB1CLKDivider == RCC_HCLK_DIV1) ? pclk : (pclk * 2U);
}

static bool timer_counter_active(const TIM_HandleTypeDef *handle)
{
    return (handle != nullptr) && ((handle->Instance->CR1 & TIM_CR1_CEN) != 0U);
}

int32_t bsp_tim_start(bsp_tim_instance_t timer)
{
    const auto init_status = ensure_tim_initialized(timer);
    if (init_status != BSP_OK) {
        return init_status;
    }

    auto &map = s_tim_map[timer];
    const bool use_interrupt = map.oneshot || (map.callback != nullptr);
    if (use_interrupt) {
        if (!irq_has_real_handler(map.irq)) {
            return BSP_ERROR_UNSUPPORTED;
        }
        HAL_NVIC_SetPriority(map.irq, BSP_IRQ_PRIORITY_DEFAULT, 0U);
        HAL_NVIC_EnableIRQ(map.irq);
    }
    const auto status = use_interrupt ? HAL_TIM_Base_Start_IT(map.handle) : HAL_TIM_Base_Start(map.handle);
    if (status == HAL_OK) {
        return BSP_OK;
    }
    return timer_counter_active(map.handle) ? BSP_OK : BSP_ERROR_BUSY;
}

int32_t bsp_tim_stop(bsp_tim_instance_t timer)
{
    const auto init_status = ensure_tim_initialized(timer);
    if (init_status != BSP_OK) {
        return init_status;
    }

    auto &map = s_tim_map[timer];
    HAL_TIM_Base_Stop_IT(map.handle);
    HAL_TIM_Base_Stop(map.handle);
    return BSP_OK;
}

int32_t bsp_tim_get_counter(bsp_tim_instance_t timer, uint32_t *value)
{
    if ((timer >= BSP_TIM_MAX) || (value == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_tim_initialized(timer);
    if (init_status != BSP_OK) {
        return init_status;
    }

    *value = __HAL_TIM_GET_COUNTER(s_tim_map[timer].handle);
    return BSP_OK;
}

int32_t bsp_tim_get_capture(bsp_tim_instance_t timer, uint32_t *value)
{
    (void) timer;
    (void) value;
    return BSP_ERROR_UNSUPPORTED;
}

int32_t bsp_tim_set_compare(bsp_tim_instance_t timer, uint32_t compare_ticks)
{
    (void) timer;
    (void) compare_ticks;
    return BSP_ERROR_UNSUPPORTED;
}

int32_t bsp_tim_get_clock(bsp_tim_instance_t timer, uint32_t *freq_hz)
{
    if ((timer >= BSP_TIM_MAX) || (freq_hz == nullptr)) {
        return BSP_ERROR_PARAM;
    }

    const auto init_status = ensure_tim_initialized(timer);
    if (init_status != BSP_OK) {
        return init_status;
    }

    *freq_hz = timer_source_clock_hz(s_tim_map[timer].base);
    return BSP_OK;
}

int32_t bsp_tim_config_trigger_output(bsp_tim_instance_t timer, bsp_tim_trigger_output_t output)
{
    if (timer >= BSP_TIM_MAX) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_tim_initialized(timer);
    if (init_status != BSP_OK) {
        return init_status;
    }

    auto &map = s_tim_map[timer];
    if ((map.features & BSP_TIM_FEATURE_TRIGGER_OUTPUT) == 0U) {
        return BSP_ERROR_UNSUPPORTED;
    }

    TIM_MasterConfigTypeDef master = {};
    master.MasterOutputTrigger = trigger_output_to_hal(output);
    master.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    return (HAL_TIMEx_MasterConfigSynchronization(map.handle, &master) == HAL_OK) ? BSP_OK : BSP_ERROR;
}

int32_t bsp_tim_register_event_callback(bsp_tim_instance_t timer, bsp_tim_event_callback_t callback, void *arg)
{
    if (timer >= BSP_TIM_MAX) {
        return BSP_ERROR_PARAM;
    }

    attach_tim_bindings();
    s_tim_map[timer].callback = callback;
    s_tim_map[timer].callback_arg = arg;
    return BSP_OK;
}

static void dispatch_period_elapsed(TIM_HandleTypeDef *htim)
{
#if defined(TIM4)
    if (htim->Instance == TIM4) {
        HAL_IncTick();
        return;
    }
#endif

    attach_tim_bindings();
    for (std::uint32_t index = 0; index < BSP_TIM_MAX; ++index) {
        auto &map = s_tim_map[index];
        if (map.handle == htim) {
            if (map.callback != nullptr) {
                map.callback(BSP_TIMER_EVENT_ELAPSED,
                             static_cast<uint32_t>(__HAL_TIM_GET_AUTORELOAD(htim) + 1U),
                             map.callback_arg);
            }
            if (map.oneshot) {
                HAL_TIM_Base_Stop_IT(htim);
            }
        }
    }
    if (bsp_stm32_pwm_period_callback != nullptr) {
        bsp_stm32_pwm_period_callback(htim);
    }
}

extern "C" void bsp_stm32_tim_period_elapsed_bridge(TIM_HandleTypeDef *htim)
{
    dispatch_period_elapsed(htim);
}

extern "C" void bsp_stm32_tim_handle_period_elapsed(TIM_HandleTypeDef *htim)
{
    bsp_stm32_tim_period_elapsed_bridge(htim);
}

extern "C" __attribute__((weak)) void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    bsp_stm32_tim_period_elapsed_bridge(htim);
}

#if BSP_STM32_FRAMEWORK_OWNS_TIM_IRQ_HANDLERS
/*
 * The framework enables timer NVIC lines when Timer::start() needs interrupt
 * mode. If CubeMX owns these handlers, set
 * BSP_STM32_FRAMEWORK_OWNS_TIM_IRQ_HANDLERS=0 and forward the IRQs from
 * stm32h7xx_it.c to HAL_TIM_IRQHandler().
 */
extern "C" void TIM2_IRQHandler(void)
{
    attach_tim_bindings();
    HAL_TIM_IRQHandler(s_tim_map[BSP_TIM_ADC_TRIGGER].handle);
}

extern "C" void TIM8_BRK_TIM12_IRQHandler(void)
{
    attach_tim_bindings();
    HAL_TIM_IRQHandler(s_tim_map[BSP_TIM_MAIN].handle);
}
#endif

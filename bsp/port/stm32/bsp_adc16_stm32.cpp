#include "bsp_adc16.h"

#include <cstdint>

extern "C" {
#include "adc.h"
}

#if defined(HAL_ADC_MODULE_ENABLED)

namespace {

constexpr std::uint8_t kMaxSequenceChannels = 16U;
constexpr std::uint8_t kMaxInjectedChannels = 4U;

typedef struct {
    ADC_TypeDef *base;
    IRQn_Type irq;
    uint8_t default_channel;
    bool has_pinmux;
    uint32_t features;
    ADC_HandleTypeDef *handle;
    bool initialized;
    uint8_t active_channel;
    uint8_t sequence_count;
    uint8_t sequence_index;
    uint8_t sequence_channels[kMaxSequenceChannels];
    bsp_adc16_sample_t sequence_samples[kMaxSequenceChannels];
    uint32_t preemption_external_trigger;
    uint32_t preemption_external_trigger_edge;
    uint8_t preemption_trigger_channel;
    uint8_t preemption_count;
    uint8_t preemption_channels[kMaxInjectedChannels];
    bsp_adc16_sample_t preemption_samples[kMaxInjectedChannels];
    bool calibrated;
    bsp_adc16_callback_t callback;
    void *callback_arg;
    bsp_adc16_sequence_callback_t sequence_callback;
    void *sequence_callback_arg;
    bsp_adc16_preemption_callback_t preemption_callback;
    void *preemption_callback_arg;
} adc16_map_t;

#define BSP_ADC16_MAP_ITEM(name, base, irq, clk, ch, clk_src_bus, has_pinmux, features) \
    { base, irq, static_cast<uint8_t>(ch), (has_pinmux) != 0U, static_cast<uint32_t>(features), nullptr, false, static_cast<uint8_t>(ch), 0U, 0U, {}, {}, ADC_INJECTED_SOFTWARE_START, ADC_EXTERNALTRIGINJECCONV_EDGE_NONE, 0U, 0U, {}, {}, false, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr },
static adc16_map_t s_adc16_map[BSP_ADC16_MAX] = {
    BSP_ADC16_LIST(BSP_ADC16_MAP_ITEM)
};
#undef BSP_ADC16_MAP_ITEM

static void attach_adc_bindings()
{
    static bool attached = false;
    if (attached) {
        return;
    }

    for (std::uint32_t index = 0; index < BSP_ADC16_MAX; ++index) {
        auto &map = s_adc16_map[index];
#if defined(ADC1)
        if (map.base == ADC1) {
            map.handle = &hadc1;
            continue;
        }
#endif
#if defined(ADC2)
        if (map.base == ADC2) {
            map.handle = &hadc2;
            continue;
        }
#endif
    }
    attached = true;
}

static uint32_t channel_to_hal(uint8_t channel)
{
    switch (channel) {
    case 0U: return ADC_CHANNEL_0;
    case 1U: return ADC_CHANNEL_1;
    case 2U: return ADC_CHANNEL_2;
    case 3U: return ADC_CHANNEL_3;
    case 4U: return ADC_CHANNEL_4;
    case 5U: return ADC_CHANNEL_5;
    case 6U: return ADC_CHANNEL_6;
    case 7U: return ADC_CHANNEL_7;
    case 8U: return ADC_CHANNEL_8;
    case 9U: return ADC_CHANNEL_9;
    case 10U: return ADC_CHANNEL_10;
    case 11U: return ADC_CHANNEL_11;
    case 12U: return ADC_CHANNEL_12;
    case 13U: return ADC_CHANNEL_13;
    case 14U: return ADC_CHANNEL_14;
    case 15U: return ADC_CHANNEL_15;
    case 16U: return ADC_CHANNEL_16;
    case 17U: return ADC_CHANNEL_17;
    case 18U: return ADC_CHANNEL_18;
    default: return 0U;
    }
}

static uint32_t regular_rank_to_hal(uint8_t index)
{
    switch (index) {
    case 0U: return ADC_REGULAR_RANK_1;
    case 1U: return ADC_REGULAR_RANK_2;
    case 2U: return ADC_REGULAR_RANK_3;
    case 3U: return ADC_REGULAR_RANK_4;
    case 4U: return ADC_REGULAR_RANK_5;
    case 5U: return ADC_REGULAR_RANK_6;
    case 6U: return ADC_REGULAR_RANK_7;
    case 7U: return ADC_REGULAR_RANK_8;
    case 8U: return ADC_REGULAR_RANK_9;
    case 9U: return ADC_REGULAR_RANK_10;
    case 10U: return ADC_REGULAR_RANK_11;
    case 11U: return ADC_REGULAR_RANK_12;
    case 12U: return ADC_REGULAR_RANK_13;
    case 13U: return ADC_REGULAR_RANK_14;
    case 14U: return ADC_REGULAR_RANK_15;
    default: return ADC_REGULAR_RANK_16;
    }
}

static uint32_t injected_rank_to_hal(uint8_t index)
{
    switch (index) {
    case 0U: return ADC_INJECTED_RANK_1;
    case 1U: return ADC_INJECTED_RANK_2;
    case 2U: return ADC_INJECTED_RANK_3;
    default: return ADC_INJECTED_RANK_4;
    }
}

static int32_t ensure_initialized(bsp_adc16_instance_t adc)
{
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }

    attach_adc_bindings();
    auto &map = s_adc16_map[adc];
    if (!map.has_pinmux) {
        return BSP_ERROR_UNSUPPORTED;
    }
    if (map.handle == nullptr) {
        return BSP_ERROR_PARAM;
    }
    if (map.handle->Instance != map.base) {
#if defined(ADC1)
        if (map.base == ADC1) {
            MX_ADC1_Init();
        }
#endif
#if defined(ADC2)
        if (map.base == ADC2) {
            MX_ADC2_Init();
        }
#endif
    }
    if (map.handle->Instance != map.base) {
        return BSP_ERROR_PARAM;
    }

    map.initialized = true;
    HAL_NVIC_SetPriority(map.irq, BSP_IRQ_PRIORITY_DEFAULT, 0U);
    HAL_NVIC_EnableIRQ(map.irq);
    return BSP_OK;
}

static int32_t ensure_calibrated(adc16_map_t &map)
{
    if (map.calibrated) {
        return BSP_OK;
    }
    if (map.handle == nullptr) {
        return BSP_ERROR_PARAM;
    }
    if ((map.handle->Instance->CR & ADC_CR_ADEN) != 0U) {
        return BSP_OK;
    }
    return (HAL_ADCEx_Calibration_Start(map.handle, ADC_SINGLE_ENDED) == HAL_OK)
               ? (map.calibrated = true, BSP_OK)
               : BSP_ERROR_BUSY;
}

static int32_t configure_regular_channel(adc16_map_t &map, uint8_t channel, uint8_t rank)
{
    const auto hal_channel = channel_to_hal(channel);
    if ((hal_channel == 0U) && (channel != 0U)) {
        return BSP_ERROR_PARAM;
    }

    ADC_ChannelConfTypeDef cfg = {};
    cfg.Channel = hal_channel;
    cfg.Rank = regular_rank_to_hal(rank);
    cfg.SamplingTime = ADC_SAMPLETIME_47CYCLES_5;
    cfg.SingleDiff = ADC_SINGLE_ENDED;
    cfg.OffsetNumber = ADC_OFFSET_NONE;
    cfg.Offset = 0;

    return (HAL_ADC_ConfigChannel(map.handle, &cfg) == HAL_OK) ? BSP_OK : BSP_ERROR;
}

static int32_t configure_injected_channel(adc16_map_t &map,
                                          uint8_t channel,
                                          uint8_t rank,
                                          uint8_t count,
                                          bool hardware_trigger)
{
    const auto hal_channel = channel_to_hal(channel);
    if ((hal_channel == 0U) && (channel != 0U)) {
        return BSP_ERROR_PARAM;
    }

    ADC_InjectionConfTypeDef cfg = {};
    cfg.InjectedChannel = hal_channel;
    cfg.InjectedRank = injected_rank_to_hal(rank);
    cfg.InjectedSamplingTime = ADC_SAMPLETIME_6CYCLES_5;
    cfg.InjectedSingleDiff = ADC_SINGLE_ENDED;
    cfg.InjectedOffsetNumber = ADC_OFFSET_NONE;
    cfg.InjectedOffset = 0U;
    cfg.InjectedOffsetSign = ADC_OFFSET_SIGN_NEGATIVE;
    cfg.InjectedOffsetSaturation = DISABLE;
    cfg.InjectedNbrOfConversion = count;
    cfg.InjectedDiscontinuousConvMode = DISABLE;
    cfg.AutoInjectedConv = DISABLE;
    cfg.QueueInjectedContext = DISABLE;
    cfg.ExternalTrigInjecConv = hardware_trigger ? map.preemption_external_trigger : ADC_INJECTED_SOFTWARE_START;
    cfg.ExternalTrigInjecConvEdge = hardware_trigger ? map.preemption_external_trigger_edge : ADC_EXTERNALTRIGINJECCONV_EDGE_NONE;
    cfg.InjecOversamplingMode = DISABLE;

    return (HAL_ADCEx_InjectedConfigChannel(map.handle, &cfg) == HAL_OK) ? BSP_OK : BSP_ERROR;
}

} // namespace

void bsp_adc16_get_default_init_config(bsp_adc16_init_config_t *config)
{
    if (config == nullptr) {
        return;
    }
    config->resolution = BSP_ADC16_RESOLUTION_12_BITS;
    config->clock_divider = BSP_ADC16_CLOCK_DIVIDER_DEFAULT;
}

int32_t bsp_adc16_init(bsp_adc16_instance_t adc)
{
    return ensure_initialized(adc);
}

int32_t bsp_adc16_init_ex(bsp_adc16_instance_t adc, const bsp_adc16_init_config_t *config)
{
    (void) config;
    return ensure_initialized(adc);
}

int32_t bsp_adc16_get_clock(bsp_adc16_instance_t adc, uint32_t *freq_hz)
{
    if ((adc >= BSP_ADC16_MAX) || (freq_hz == nullptr)) {
        return BSP_ERROR_PARAM;
    }
#if defined(RCC_PERIPHCLK_ADC12)
    *freq_hz = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_ADC12);
#else
    *freq_hz = HAL_RCC_GetPCLK2Freq();
#endif
    return (*freq_hz != 0U) ? BSP_OK : BSP_ERROR;
}

int32_t bsp_adc16_read_channel(bsp_adc16_instance_t adc, uint8_t channel, uint16_t *value)
{
    if ((adc >= BSP_ADC16_MAX) || (value == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(adc);
    if (init_status != BSP_OK) {
        return init_status;
    }

    auto &map = s_adc16_map[adc];
    const auto cfg_status = configure_regular_channel(map, channel, 0U);
    if (cfg_status != BSP_OK) {
        return cfg_status;
    }
    const auto calibration_status = ensure_calibrated(map);
    if (calibration_status != BSP_OK) {
        return calibration_status;
    }
    if (HAL_ADC_Start(map.handle) != HAL_OK) {
        return BSP_ERROR_BUSY;
    }
    if (HAL_ADC_PollForConversion(map.handle, HAL_MAX_DELAY) != HAL_OK) {
        (void) HAL_ADC_Stop(map.handle);
        return BSP_ERROR_TIMEOUT;
    }
    *value = static_cast<uint16_t>(HAL_ADC_GetValue(map.handle) & 0xFFFFU);
    (void) HAL_ADC_Stop(map.handle);
    return BSP_OK;
}

int32_t bsp_adc16_read_default(bsp_adc16_instance_t adc, uint16_t *value)
{
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }
    return bsp_adc16_read_channel(adc, s_adc16_map[adc].default_channel, value);
}

int32_t bsp_adc16_get_default_channel(bsp_adc16_instance_t adc, uint8_t *channel)
{
    if ((adc >= BSP_ADC16_MAX) || (channel == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    *channel = s_adc16_map[adc].default_channel;
    return BSP_OK;
}

int32_t bsp_adc16_configure_period(bsp_adc16_instance_t adc, uint8_t channel, uint8_t prescale, uint8_t period_count)
{
    (void) adc;
    (void) channel;
    (void) prescale;
    (void) period_count;
    return BSP_ERROR_UNSUPPORTED;
}

int32_t bsp_adc16_read_period(bsp_adc16_instance_t adc, uint8_t channel, uint16_t *value)
{
    return bsp_adc16_read_channel(adc, channel, value);
}

int32_t bsp_adc16_read_channel_async(bsp_adc16_instance_t adc, uint8_t channel)
{
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(adc);
    if (init_status != BSP_OK) {
        return init_status;
    }
    auto &map = s_adc16_map[adc];
    const auto cfg_status = configure_regular_channel(map, channel, 0U);
    if (cfg_status != BSP_OK) {
        return cfg_status;
    }
    const auto calibration_status = ensure_calibrated(map);
    if (calibration_status != BSP_OK) {
        return calibration_status;
    }
    map.active_channel = channel;
    return (HAL_ADC_Start_IT(map.handle) == HAL_OK) ? BSP_OK : BSP_ERROR_BUSY;
}

int32_t bsp_adc16_read_default_async(bsp_adc16_instance_t adc)
{
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }
    return bsp_adc16_read_channel_async(adc, s_adc16_map[adc].default_channel);
}

int32_t bsp_adc16_register_callback(bsp_adc16_instance_t adc, bsp_adc16_callback_t callback, void *arg)
{
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }
    s_adc16_map[adc].callback = callback;
    s_adc16_map[adc].callback_arg = arg;
    return BSP_OK;
}

int32_t bsp_adc16_set_sequence_trigger_route(bsp_adc16_instance_t adc, const bsp_adc16_trigger_route_t *route)
{
    (void) route;
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }
    return BSP_OK;
}

int32_t bsp_adc16_configure_sequence(bsp_adc16_instance_t adc,
                                     const uint8_t *channels,
                                     uint8_t count,
                                     bsp_state_t continuous,
                                     bsp_state_t hardware_trigger)
{
    (void) continuous;
    (void) hardware_trigger;
    if ((adc >= BSP_ADC16_MAX) || (channels == nullptr) || (count == 0U) || (count > kMaxSequenceChannels)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(adc);
    if (init_status != BSP_OK) {
        return init_status;
    }

    auto &map = s_adc16_map[adc];
    for (uint8_t index = 0U; index < count; ++index) {
        const auto status = configure_regular_channel(map, channels[index], index);
        if (status != BSP_OK) {
            return status;
        }
        map.sequence_channels[index] = channels[index];
    }
    map.sequence_count = count;
    map.sequence_index = 0U;
    return BSP_OK;
}

int32_t bsp_adc16_start_sequence(bsp_adc16_instance_t adc)
{
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(adc);
    if (init_status != BSP_OK) {
        return init_status;
    }
    auto &map = s_adc16_map[adc];
    const auto calibration_status = ensure_calibrated(map);
    if (calibration_status != BSP_OK) {
        return calibration_status;
    }
    return (HAL_ADC_Start_IT(map.handle) == HAL_OK) ? BSP_OK : BSP_ERROR_BUSY;
}

int32_t bsp_adc16_start_sequence_dma(bsp_adc16_instance_t adc, const bsp_adc16_dma_sequence_config_t *config)
{
    (void) adc;
    (void) config;
    return BSP_ERROR_UNSUPPORTED;
}

int32_t bsp_adc16_register_sequence_callback(bsp_adc16_instance_t adc, bsp_adc16_sequence_callback_t callback, void *arg)
{
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }
    s_adc16_map[adc].sequence_callback = callback;
    s_adc16_map[adc].sequence_callback_arg = arg;
    return BSP_OK;
}

int32_t bsp_adc16_set_preemption_trigger_route(bsp_adc16_instance_t adc, const bsp_adc16_trigger_route_t *route)
{
    if ((adc >= BSP_ADC16_MAX) || (route == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    s_adc16_map[adc].preemption_external_trigger = route->input;
    s_adc16_map[adc].preemption_external_trigger_edge = route->output;
    return BSP_OK;
}

int32_t bsp_adc16_configure_preemption(bsp_adc16_instance_t adc,
                                       uint8_t trigger_channel,
                                       const uint8_t *channels,
                                       uint8_t count,
                                       bsp_state_t hardware_trigger)
{
    if ((adc >= BSP_ADC16_MAX) || (channels == nullptr) || (count == 0U) || (count > kMaxInjectedChannels)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(adc);
    if (init_status != BSP_OK) {
        return init_status;
    }

    auto &map = s_adc16_map[adc];
    const bool use_hw_trigger = (hardware_trigger == BSP_ENABLE);
    for (uint8_t index = 0U; index < count; ++index) {
        const auto status = configure_injected_channel(map, channels[index], index, count, use_hw_trigger);
        if (status != BSP_OK) {
            return status;
        }
        map.preemption_channels[index] = channels[index];
    }
    map.preemption_trigger_channel = trigger_channel;
    map.preemption_count = count;
    return BSP_OK;
}

int32_t bsp_adc16_start_preemption(bsp_adc16_instance_t adc)
{
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(adc);
    if (init_status != BSP_OK) {
        return init_status;
    }
    auto &map = s_adc16_map[adc];
    const auto calibration_status = ensure_calibrated(map);
    if (calibration_status != BSP_OK) {
        return calibration_status;
    }
    return (HAL_ADCEx_InjectedStart_IT(map.handle) == HAL_OK) ? BSP_OK : BSP_ERROR_BUSY;
}

int32_t bsp_adc16_read_preemption(bsp_adc16_instance_t adc, uint8_t rank, uint16_t *value)
{
    if ((adc >= BSP_ADC16_MAX) || (rank >= kMaxInjectedChannels) || (value == nullptr)) {
        return BSP_ERROR_PARAM;
    }

    const auto init_status = ensure_initialized(adc);
    if (init_status != BSP_OK) {
        return init_status;
    }

    auto &map = s_adc16_map[adc];
    if (rank >= map.preemption_count) {
        return BSP_ERROR_PARAM;
    }
    *value = static_cast<uint16_t>(HAL_ADCEx_InjectedGetValue(map.handle, injected_rank_to_hal(rank)) & 0xFFFFU);
    return BSP_OK;
}

int32_t bsp_adc16_read_preemption3(bsp_adc16_instance_t adc, uint16_t *value0, uint16_t *value1, uint16_t *value2)
{
    if ((value0 == nullptr) || (value1 == nullptr) || (value2 == nullptr)) {
        return BSP_ERROR_PARAM;
    }

    const auto status0 = bsp_adc16_read_preemption(adc, 0U, value0);
    if (status0 != BSP_OK) {
        return status0;
    }
    const auto status1 = bsp_adc16_read_preemption(adc, 1U, value1);
    if (status1 != BSP_OK) {
        return status1;
    }
    return bsp_adc16_read_preemption(adc, 2U, value2);
}

int32_t bsp_adc16_register_preemption_callback(bsp_adc16_instance_t adc, bsp_adc16_preemption_callback_t callback, void *arg)
{
    if (adc >= BSP_ADC16_MAX) {
        return BSP_ERROR_PARAM;
    }
    s_adc16_map[adc].preemption_callback = callback;
    s_adc16_map[adc].preemption_callback_arg = arg;
    return BSP_OK;
}

extern "C" void bsp_stm32_adc16_handle_regular_callback(ADC_HandleTypeDef *hadc)
{
    attach_adc_bindings();
    for (std::uint32_t index = 0U; index < BSP_ADC16_MAX; ++index) {
        auto &map = s_adc16_map[index];
        if (map.handle != hadc) {
            continue;
        }
        const auto value = static_cast<uint16_t>(HAL_ADC_GetValue(hadc) & 0xFFFFU);
        if ((map.sequence_count > 0U) && (map.sequence_callback != nullptr)) {
            const auto sample_index = map.sequence_index;
            if (sample_index < map.sequence_count) {
                map.sequence_samples[sample_index].channel = map.sequence_channels[sample_index];
                map.sequence_samples[sample_index].index = sample_index;
                map.sequence_samples[sample_index].trigger_channel = 0U;
                map.sequence_samples[sample_index].value = value;
                map.sequence_index = static_cast<uint8_t>(map.sequence_index + 1U);
            }
            if (map.sequence_index >= map.sequence_count) {
                map.sequence_callback(map.sequence_samples, map.sequence_count, map.sequence_callback_arg);
                map.sequence_index = 0U;
            }
        } else if (map.callback != nullptr) {
            map.callback(map.active_channel, value, map.callback_arg);
        }
        break;
    }
}

extern "C" void bsp_stm32_adc_regular_conversion_bridge(ADC_HandleTypeDef *hadc)
{
    bsp_stm32_adc16_handle_regular_callback(hadc);
}

extern "C" void bsp_stm32_adc16_handle_injected_callback(ADC_HandleTypeDef *hadc)
{
    attach_adc_bindings();
    for (std::uint32_t index = 0U; index < BSP_ADC16_MAX; ++index) {
        auto &map = s_adc16_map[index];
        if (map.handle != hadc) {
            continue;
        }
        if ((map.preemption_count == 0U) || (map.preemption_callback == nullptr)) {
            break;
        }
        for (uint8_t sample_index = 0U; sample_index < map.preemption_count; ++sample_index) {
            map.preemption_samples[sample_index].channel = map.preemption_channels[sample_index];
            map.preemption_samples[sample_index].index = sample_index;
            map.preemption_samples[sample_index].trigger_channel = map.preemption_trigger_channel;
            map.preemption_samples[sample_index].value =
                static_cast<uint16_t>(HAL_ADCEx_InjectedGetValue(hadc, injected_rank_to_hal(sample_index)) & 0xFFFFU);
        }
        map.preemption_callback(map.preemption_trigger_channel,
                                map.preemption_samples,
                                map.preemption_count,
                                map.preemption_callback_arg);
        break;
    }
}

extern "C" void bsp_stm32_adc_injected_conversion_bridge(ADC_HandleTypeDef *hadc)
{
    bsp_stm32_adc16_handle_injected_callback(hadc);
}

extern "C" __attribute__((weak)) void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    bsp_stm32_adc_regular_conversion_bridge(hadc);
}

extern "C" __attribute__((weak)) void HAL_ADCEx_InjectedConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    bsp_stm32_adc_injected_conversion_bridge(hadc);
}

#else

void bsp_adc16_get_default_init_config(bsp_adc16_init_config_t *config)
{
    if (config != nullptr) {
        config->resolution = BSP_ADC16_RESOLUTION_12_BITS;
        config->clock_divider = BSP_ADC16_CLOCK_DIVIDER_DEFAULT;
    }
}

int32_t bsp_adc16_init(bsp_adc16_instance_t adc) { return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_init_ex(bsp_adc16_instance_t adc, const bsp_adc16_init_config_t *config) { (void) config; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_get_clock(bsp_adc16_instance_t adc, uint32_t *freq_hz) { if ((adc >= BSP_ADC16_MAX) || (freq_hz == nullptr)) return BSP_ERROR_PARAM; *freq_hz = 0U; return BSP_ERROR_UNSUPPORTED; }
int32_t bsp_adc16_read_channel(bsp_adc16_instance_t adc, uint8_t channel, uint16_t *value) { (void) channel; if ((adc >= BSP_ADC16_MAX) || (value == nullptr)) return BSP_ERROR_PARAM; *value = 0U; return BSP_ERROR_UNSUPPORTED; }
int32_t bsp_adc16_read_default(bsp_adc16_instance_t adc, uint16_t *value) { if ((adc >= BSP_ADC16_MAX) || (value == nullptr)) return BSP_ERROR_PARAM; *value = 0U; return BSP_ERROR_UNSUPPORTED; }
int32_t bsp_adc16_get_default_channel(bsp_adc16_instance_t adc, uint8_t *channel) { if ((adc >= BSP_ADC16_MAX) || (channel == nullptr)) return BSP_ERROR_PARAM; *channel = 0U; return BSP_ERROR_UNSUPPORTED; }
int32_t bsp_adc16_configure_period(bsp_adc16_instance_t adc, uint8_t channel, uint8_t prescale, uint8_t period_count) { (void) channel; (void) prescale; (void) period_count; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_read_period(bsp_adc16_instance_t adc, uint8_t channel, uint16_t *value) { (void) channel; if ((adc >= BSP_ADC16_MAX) || (value == nullptr)) return BSP_ERROR_PARAM; *value = 0U; return BSP_ERROR_UNSUPPORTED; }
int32_t bsp_adc16_read_channel_async(bsp_adc16_instance_t adc, uint8_t channel) { (void) channel; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_read_default_async(bsp_adc16_instance_t adc) { return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_register_callback(bsp_adc16_instance_t adc, bsp_adc16_callback_t callback, void *arg) { (void) callback; (void) arg; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_set_sequence_trigger_route(bsp_adc16_instance_t adc, const bsp_adc16_trigger_route_t *route) { (void) route; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_configure_sequence(bsp_adc16_instance_t adc, const uint8_t *channels, uint8_t count, bsp_state_t continuous, bsp_state_t hardware_trigger) { (void) channels; (void) count; (void) continuous; (void) hardware_trigger; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_start_sequence(bsp_adc16_instance_t adc) { return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_start_sequence_dma(bsp_adc16_instance_t adc, const bsp_adc16_dma_sequence_config_t *config) { (void) config; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_register_sequence_callback(bsp_adc16_instance_t adc, bsp_adc16_sequence_callback_t callback, void *arg) { (void) callback; (void) arg; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_set_preemption_trigger_route(bsp_adc16_instance_t adc, const bsp_adc16_trigger_route_t *route) { (void) route; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_configure_preemption(bsp_adc16_instance_t adc, uint8_t trigger_channel, const uint8_t *channels, uint8_t count, bsp_state_t hardware_trigger) { (void) trigger_channel; (void) channels; (void) count; (void) hardware_trigger; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_start_preemption(bsp_adc16_instance_t adc) { return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_read_preemption(bsp_adc16_instance_t adc, uint8_t rank, uint16_t *value) { (void) rank; if ((adc >= BSP_ADC16_MAX) || (value == nullptr)) return BSP_ERROR_PARAM; *value = 0U; return BSP_ERROR_UNSUPPORTED; }
int32_t bsp_adc16_read_preemption3(bsp_adc16_instance_t adc, uint16_t *value0, uint16_t *value1, uint16_t *value2) { if ((value0 == nullptr) || (value1 == nullptr) || (value2 == nullptr)) return BSP_ERROR_PARAM; *value0 = 0U; *value1 = 0U; *value2 = 0U; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
int32_t bsp_adc16_register_preemption_callback(bsp_adc16_instance_t adc, bsp_adc16_preemption_callback_t callback, void *arg) { (void) callback; (void) arg; return (adc < BSP_ADC16_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM; }
extern "C" void bsp_stm32_adc16_handle_regular_callback(ADC_HandleTypeDef *hadc) { (void) hadc; }
extern "C" void bsp_stm32_adc16_handle_injected_callback(ADC_HandleTypeDef *hadc) { (void) hadc; }
extern "C" void bsp_stm32_adc_regular_conversion_bridge(ADC_HandleTypeDef *hadc) { (void) hadc; }
extern "C" void bsp_stm32_adc_injected_conversion_bridge(ADC_HandleTypeDef *hadc) { (void) hadc; }

#endif

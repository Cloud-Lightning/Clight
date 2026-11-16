#include "bsp_fdcan.h"

#include <cstdint>
#include <cstring>

extern "C" {
#include "fdcan.h"
}

namespace {

typedef struct {
    FDCAN_GlobalTypeDef *base;
    IRQn_Type irq;
    bool has_pinmux;
    uint32_t features;
    FDCAN_HandleTypeDef *handle;
    void (*init_fn)(void);
    bool initialized;
    bsp_fdcan_rx_callback_t rx_callback;
    void *rx_callback_arg;
    bsp_fdcan_tx_callback_t tx_callback;
    void *tx_callback_arg;
} fdcan_map_t;

static void fdcan_init_fn_fdcan1()
{
    MX_FDCAN1_Init();
}

#define BSP_FDCAN_MAP_ITEM(name, base, irq, has_pinmux, ram_offset, features) \
    { base, irq, (has_pinmux) != 0U, static_cast<uint32_t>(features), nullptr, nullptr, false, nullptr, nullptr, nullptr, nullptr },
static fdcan_map_t s_fdcan_map[BSP_FDCAN_MAX] = {
    BSP_FDCAN_LIST(BSP_FDCAN_MAP_ITEM)
};
#undef BSP_FDCAN_MAP_ITEM

static void attach_fdcan_bindings()
{
    static bool attached = false;
    if (attached) {
        return;
    }

    for (std::uint32_t index = 0; index < BSP_FDCAN_MAX; ++index) {
        auto &map = s_fdcan_map[index];
#if defined(FDCAN1)
        if (map.base == FDCAN1) {
            map.handle = &hfdcan1;
            map.init_fn = fdcan_init_fn_fdcan1;
            continue;
        }
#endif
    }
    attached = true;
}

static bool fdcan_has_feature(const fdcan_map_t &map, uint32_t feature)
{
    return (map.features & feature) != 0U;
}

static uint32_t bytes_to_dlc(std::uint8_t bytes)
{
    switch (bytes) {
    case 0U: return FDCAN_DLC_BYTES_0;
    case 1U: return FDCAN_DLC_BYTES_1;
    case 2U: return FDCAN_DLC_BYTES_2;
    case 3U: return FDCAN_DLC_BYTES_3;
    case 4U: return FDCAN_DLC_BYTES_4;
    case 5U: return FDCAN_DLC_BYTES_5;
    case 6U: return FDCAN_DLC_BYTES_6;
    case 7U: return FDCAN_DLC_BYTES_7;
    case 8U: return FDCAN_DLC_BYTES_8;
    case 12U: return FDCAN_DLC_BYTES_12;
    case 16U: return FDCAN_DLC_BYTES_16;
    case 20U: return FDCAN_DLC_BYTES_20;
    case 24U: return FDCAN_DLC_BYTES_24;
    case 32U: return FDCAN_DLC_BYTES_32;
    case 48U: return FDCAN_DLC_BYTES_48;
    case 64U: return FDCAN_DLC_BYTES_64;
    default: return FDCAN_DLC_BYTES_8;
    }
}

static std::uint8_t dlc_to_bytes(uint32_t dlc)
{
    switch (dlc) {
    case FDCAN_DLC_BYTES_0: return 0U;
    case FDCAN_DLC_BYTES_1: return 1U;
    case FDCAN_DLC_BYTES_2: return 2U;
    case FDCAN_DLC_BYTES_3: return 3U;
    case FDCAN_DLC_BYTES_4: return 4U;
    case FDCAN_DLC_BYTES_5: return 5U;
    case FDCAN_DLC_BYTES_6: return 6U;
    case FDCAN_DLC_BYTES_7: return 7U;
    case FDCAN_DLC_BYTES_8: return 8U;
    case FDCAN_DLC_BYTES_12: return 12U;
    case FDCAN_DLC_BYTES_16: return 16U;
    case FDCAN_DLC_BYTES_20: return 20U;
    case FDCAN_DLC_BYTES_24: return 24U;
    case FDCAN_DLC_BYTES_32: return 32U;
    case FDCAN_DLC_BYTES_48: return 48U;
    default: return 64U;
    }
}

static int32_t configure_accept_all(FDCAN_HandleTypeDef *handle)
{
    FDCAN_FilterTypeDef filter = {};
    filter.IdType = FDCAN_STANDARD_ID;
    filter.FilterIndex = 0U;
    filter.FilterType = FDCAN_FILTER_MASK;
    filter.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
    filter.FilterID1 = 0U;
    filter.FilterID2 = 0U;
    if (HAL_FDCAN_ConfigFilter(handle, &filter) != HAL_OK) {
        return BSP_ERROR;
    }
    return (HAL_FDCAN_ConfigGlobalFilter(handle,
                                         FDCAN_ACCEPT_IN_RX_FIFO0,
                                         FDCAN_ACCEPT_IN_RX_FIFO0,
                                         FDCAN_REJECT_REMOTE,
                                         FDCAN_REJECT_REMOTE) == HAL_OK)
               ? BSP_OK
               : BSP_ERROR;
}

static int32_t ensure_initialized(bsp_fdcan_instance_t instance, bool loopback)
{
    if (instance >= BSP_FDCAN_MAX) {
        return BSP_ERROR_PARAM;
    }
    attach_fdcan_bindings();
    auto &map = s_fdcan_map[instance];
    if (!map.has_pinmux || (map.handle == nullptr) || (map.init_fn == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    if (!map.initialized) {
        map.init_fn();
        if (loopback) {
            map.handle->Init.Mode = FDCAN_MODE_INTERNAL_LOOPBACK;
            if (HAL_FDCAN_Init(map.handle) != HAL_OK) {
                return BSP_ERROR;
            }
        }
        if (configure_accept_all(map.handle) != BSP_OK) {
            return BSP_ERROR;
        }
        if (HAL_FDCAN_Start(map.handle) != HAL_OK) {
            return BSP_ERROR_BUSY;
        }
        map.initialized = true;
    }
    return BSP_OK;
}

} // namespace

int32_t bsp_fdcan_get_default_config(bsp_fdcan_instance_t can_instance, bsp_fdcan_config_t *config, bool enable_can_fd)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (config == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    std::memset(config, 0, sizeof(*config));
    config->enable_can_fd = enable_can_fd;
    config->bitrate_switch = enable_can_fd;
    config->std_filter_count = 1U;
    config->ext_filter_count = 0U;
    config->rx_fifo0_elements = 3U;
    config->tx_fifo_elements = 3U;
    return BSP_OK;
}

int32_t bsp_fdcan_get_clock(bsp_fdcan_instance_t can_instance, uint32_t *freq_hz)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (freq_hz == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    *freq_hz = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_FDCAN);
    return (*freq_hz != 0U) ? BSP_OK : BSP_ERROR;
}

int32_t bsp_fdcan_config_bitrate(bsp_fdcan_instance_t can_instance,
                                 bsp_fdcan_config_t *config,
                                 uint32_t nominal_bitrate,
                                 uint32_t data_bitrate)
{
    (void) can_instance;
    (void) data_bitrate;
    if ((config == nullptr) || (nominal_bitrate == 0U)) {
        return BSP_ERROR_PARAM;
    }
    config->nominal_bitrate = nominal_bitrate;
    return BSP_ERROR_UNSUPPORTED;
}

int32_t bsp_fdcan_init(bsp_fdcan_instance_t can_instance, bool internal_loopback)
{
    return ensure_initialized(can_instance, internal_loopback);
}

int32_t bsp_fdcan_init_ex(bsp_fdcan_instance_t can_instance, const bsp_fdcan_config_t *config)
{
    if (config == nullptr) {
        return BSP_ERROR_PARAM;
    }
    return ensure_initialized(can_instance, config->internal_loopback);
}

int32_t bsp_fdcan_transmit(bsp_fdcan_instance_t can_instance, const bsp_fdcan_frame_t *frame)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (frame == nullptr) || (frame->dlc > 64U)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(can_instance, false);
    if (init_status != BSP_OK) {
        return init_status;
    }
    const auto &map = s_fdcan_map[can_instance];
    if (frame->fd_frame && !fdcan_has_feature(map, BSP_FDCAN_FEATURE_CAN_FD)) {
        return BSP_ERROR_UNSUPPORTED;
    }

    FDCAN_TxHeaderTypeDef header = {};
    header.Identifier = frame->id;
    header.IdType = frame->extended_id ? FDCAN_EXTENDED_ID : FDCAN_STANDARD_ID;
    header.TxFrameType = frame->remote_frame ? FDCAN_REMOTE_FRAME : FDCAN_DATA_FRAME;
    header.DataLength = bytes_to_dlc(frame->dlc);
    header.ErrorStateIndicator = frame->error_state_indicator ? FDCAN_ESI_PASSIVE : FDCAN_ESI_ACTIVE;
    header.BitRateSwitch = frame->bitrate_switch ? FDCAN_BRS_ON : FDCAN_BRS_OFF;
    header.FDFormat = frame->fd_frame ? FDCAN_FD_CAN : FDCAN_CLASSIC_CAN;
    header.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
    header.MessageMarker = 0U;

    return (HAL_FDCAN_AddMessageToTxFifoQ(map.handle, &header, const_cast<uint8_t *>(frame->data)) == HAL_OK)
               ? BSP_OK
               : BSP_ERROR_BUSY;
}

int32_t bsp_fdcan_receive(bsp_fdcan_instance_t can_instance, bsp_fdcan_frame_t *frame)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (frame == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(can_instance, false);
    if (init_status != BSP_OK) {
        return init_status;
    }
    auto *handle = s_fdcan_map[can_instance].handle;
    if (HAL_FDCAN_GetRxFifoFillLevel(handle, FDCAN_RX_FIFO0) == 0U) {
        return BSP_ERROR_TIMEOUT;
    }

    FDCAN_RxHeaderTypeDef header = {};
    std::memset(frame, 0, sizeof(*frame));
    if (HAL_FDCAN_GetRxMessage(handle, FDCAN_RX_FIFO0, &header, frame->data) != HAL_OK) {
        return BSP_ERROR;
    }
    frame->id = header.Identifier;
    frame->dlc = dlc_to_bytes(header.DataLength);
    frame->extended_id = (header.IdType == FDCAN_EXTENDED_ID);
    frame->remote_frame = (header.RxFrameType == FDCAN_REMOTE_FRAME);
    frame->fd_frame = (header.FDFormat == FDCAN_FD_CAN);
    frame->bitrate_switch = (header.BitRateSwitch == FDCAN_BRS_ON);
    frame->error_state_indicator = (header.ErrorStateIndicator == FDCAN_ESI_PASSIVE);
    return BSP_OK;
}

int32_t bsp_fdcan_loopback(bsp_fdcan_instance_t can_instance, const bsp_fdcan_frame_t *tx_frame, bsp_fdcan_frame_t *rx_frame)
{
    if ((tx_frame == nullptr) || (rx_frame == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(can_instance, true);
    if (init_status != BSP_OK) {
        return init_status;
    }
    const auto tx_status = bsp_fdcan_transmit(can_instance, tx_frame);
    if (tx_status != BSP_OK) {
        return tx_status;
    }
    const uint32_t start = HAL_GetTick();
    while ((HAL_GetTick() - start) < 100U) {
        const auto rx_status = bsp_fdcan_receive(can_instance, rx_frame);
        if (rx_status == BSP_OK) {
            return BSP_OK;
        }
    }
    return BSP_ERROR_TIMEOUT;
}

int32_t bsp_fdcan_config_filter_mask(bsp_fdcan_instance_t can_instance, const bsp_fdcan_filter_t *filter)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (filter == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(can_instance, false);
    if (init_status != BSP_OK) {
        return init_status;
    }
    FDCAN_FilterTypeDef hal_filter = {};
    hal_filter.IdType = filter->extended_id ? FDCAN_EXTENDED_ID : FDCAN_STANDARD_ID;
    hal_filter.FilterIndex = filter->filter_index;
    hal_filter.FilterType = FDCAN_FILTER_MASK;
    hal_filter.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
    hal_filter.FilterID1 = filter->id;
    hal_filter.FilterID2 = filter->mask;
    return (HAL_FDCAN_ConfigFilter(s_fdcan_map[can_instance].handle, &hal_filter) == HAL_OK) ? BSP_OK : BSP_ERROR;
}

int32_t bsp_fdcan_set_global_filter(bsp_fdcan_instance_t can_instance, const bsp_fdcan_global_filter_t *filter)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (filter == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(can_instance, false);
    if (init_status != BSP_OK) {
        return init_status;
    }
    const auto std_action = (filter->non_matching_std == BSP_FDCAN_GLOBAL_FILTER_REJECT) ? FDCAN_REJECT : FDCAN_ACCEPT_IN_RX_FIFO0;
    const auto ext_action = (filter->non_matching_ext == BSP_FDCAN_GLOBAL_FILTER_REJECT) ? FDCAN_REJECT : FDCAN_ACCEPT_IN_RX_FIFO0;
    return (HAL_FDCAN_ConfigGlobalFilter(s_fdcan_map[can_instance].handle,
                                         std_action,
                                         ext_action,
                                         filter->reject_remote_std ? FDCAN_REJECT_REMOTE : FDCAN_FILTER_REMOTE,
                                         filter->reject_remote_ext ? FDCAN_REJECT_REMOTE : FDCAN_FILTER_REMOTE) == HAL_OK)
               ? BSP_OK
               : BSP_ERROR;
}

int32_t bsp_fdcan_get_protocol_status(bsp_fdcan_instance_t can_instance, bsp_fdcan_protocol_status_t *status)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (status == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(can_instance, false);
    if (init_status != BSP_OK) {
        return init_status;
    }
    FDCAN_ProtocolStatusTypeDef hal_status = {};
    if (HAL_FDCAN_GetProtocolStatus(s_fdcan_map[can_instance].handle, &hal_status) != HAL_OK) {
        return BSP_ERROR;
    }
    status->last_error_code = hal_status.LastErrorCode;
    status->data_last_error_code = hal_status.DataLastErrorCode;
    status->activity = hal_status.Activity;
    status->error_warning = (hal_status.Warning != 0U);
    status->error_passive = (hal_status.ErrorPassive != 0U);
    status->bus_off = (hal_status.BusOff != 0U);
    status->received_fd = false;
    status->received_brs = false;
    return BSP_OK;
}

int32_t bsp_fdcan_get_error_count(bsp_fdcan_instance_t can_instance, bsp_fdcan_error_count_t *count)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (count == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    const auto init_status = ensure_initialized(can_instance, false);
    if (init_status != BSP_OK) {
        return init_status;
    }
    FDCAN_ErrorCountersTypeDef hal_count = {};
    if (HAL_FDCAN_GetErrorCounters(s_fdcan_map[can_instance].handle, &hal_count) != HAL_OK) {
        return BSP_ERROR;
    }
    count->tx_error_count = hal_count.TxErrorCnt;
    count->rx_error_count = hal_count.RxErrorCnt;
    count->rx_error_passive = (hal_count.RxErrorPassive != 0U);
    count->error_logging_count = hal_count.ErrorLogging;
    return BSP_OK;
}

int32_t bsp_fdcan_enable_timestamp(bsp_fdcan_instance_t can_instance, uint32_t prescaler)
{
    (void) prescaler;
    return (can_instance < BSP_FDCAN_MAX) ? BSP_ERROR_UNSUPPORTED : BSP_ERROR_PARAM;
}

int32_t bsp_fdcan_get_timestamp(bsp_fdcan_instance_t can_instance, uint16_t *timestamp)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (timestamp == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    *timestamp = 0U;
    return BSP_ERROR_UNSUPPORTED;
}

int32_t bsp_fdcan_read_tx_event(bsp_fdcan_instance_t can_instance, bsp_fdcan_tx_event_t *event)
{
    if ((can_instance >= BSP_FDCAN_MAX) || (event == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    std::memset(event, 0, sizeof(*event));
    return BSP_ERROR_UNSUPPORTED;
}

int32_t bsp_fdcan_register_rx_callback(bsp_fdcan_instance_t can_instance, bsp_fdcan_rx_callback_t callback, void *arg)
{
    if (can_instance >= BSP_FDCAN_MAX) {
        return BSP_ERROR_PARAM;
    }
    attach_fdcan_bindings();
    s_fdcan_map[can_instance].rx_callback = callback;
    s_fdcan_map[can_instance].rx_callback_arg = arg;
    return BSP_OK;
}

int32_t bsp_fdcan_register_tx_callback(bsp_fdcan_instance_t can_instance, bsp_fdcan_tx_callback_t callback, void *arg)
{
    if (can_instance >= BSP_FDCAN_MAX) {
        return BSP_ERROR_PARAM;
    }
    attach_fdcan_bindings();
    s_fdcan_map[can_instance].tx_callback = callback;
    s_fdcan_map[can_instance].tx_callback_arg = arg;
    return BSP_OK;
}

extern "C" __attribute__((weak)) void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *hfdcan, uint32_t rxFifo0ITs)
{
    if ((rxFifo0ITs & FDCAN_IT_RX_FIFO0_NEW_MESSAGE) == 0U) {
        return;
    }
    for (std::uint32_t index = 0; index < BSP_FDCAN_MAX; ++index) {
        auto &map = s_fdcan_map[index];
        if ((map.handle == hfdcan) && (map.rx_callback != nullptr)) {
            bsp_fdcan_frame_t frame{};
            while (bsp_fdcan_receive(static_cast<bsp_fdcan_instance_t>(index), &frame) == BSP_OK) {
                map.rx_callback(&frame, map.rx_callback_arg);
            }
            return;
        }
    }
}

extern "C" __attribute__((weak)) void HAL_FDCAN_TxBufferCompleteCallback(FDCAN_HandleTypeDef *hfdcan, uint32_t bufferIndexes)
{
    (void) bufferIndexes;
    for (std::uint32_t index = 0; index < BSP_FDCAN_MAX; ++index) {
        auto &map = s_fdcan_map[index];
        if ((map.handle == hfdcan) && (map.tx_callback != nullptr)) {
            map.tx_callback(map.tx_callback_arg);
            return;
        }
    }
}

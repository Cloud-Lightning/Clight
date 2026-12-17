#include "bsp_can.h"

#include <algorithm>
#include <atomic>
#include <cstring>

#include "esp_err.h"
#include "esp_idf_version.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "soc/soc_caps.h"

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
#include "esp_heap_caps.h"
#include "esp_twai.h"
#include "esp_twai_onchip.h"
#define CLIGHT_ESP32_NEW_TWAI 1
#else
#include "driver/twai.h"
#include "hal/twai_types.h"
#define CLIGHT_ESP32_NEW_TWAI 0
#endif

#ifndef SOC_TWAI_SUPPORTED
#define SOC_TWAI_SUPPORTED 0
#endif

namespace {

#if CLIGHT_ESP32_NEW_TWAI
struct can_tx_slot_t {
    twai_frame_t message;
    uint8_t payload[TWAIFD_FRAME_MAX_LEN];
};
#endif

struct can_instance_map_t {
    int controller_id;
    int tx_pin;
    int rx_pin;
    uint32_t features;
    bool installed;
    bool started;
#if CLIGHT_ESP32_NEW_TWAI
    twai_node_handle_t node;
    QueueHandle_t rx_queue;
    QueueHandle_t free_tx;
    can_tx_slot_t *tx_slots;
    std::atomic<uint32_t> tx_enqueued;
    std::atomic<uint32_t> tx_hw_done;
    std::atomic<uint32_t> tx_hw_errors;
    std::atomic<uint32_t> bus_errors;
    std::atomic<uint32_t> rx_overruns;
    std::atomic<uint8_t> bus_state;
#endif
};

#define BSP_CAN_MAP_ITEM(name, controller, tx_pin, rx_pin, features) \
    { controller, static_cast<int>(tx_pin), static_cast<int>(rx_pin), features, false, false \
      CLIGHT_NEW_TWAI_MAP_FIELDS },

#if CLIGHT_ESP32_NEW_TWAI
#define CLIGHT_NEW_TWAI_MAP_FIELDS , nullptr, nullptr, nullptr, nullptr, {0}, {0}, {0}, {0}, {0}, {0}
#else
#define CLIGHT_NEW_TWAI_MAP_FIELDS
#endif

can_instance_map_t s_can_map[BSP_CAN_MAX] = {
    BSP_CAN_LIST(BSP_CAN_MAP_ITEM)
};

#undef BSP_CAN_MAP_ITEM
#undef CLIGHT_NEW_TWAI_MAP_FIELDS

bool valid_instance(bsp_can_instance_t can_instance)
{
    return can_instance < BSP_CAN_MAX;
}

int32_t esp_to_bsp(esp_err_t err)
{
    switch (err) {
    case ESP_OK:
        return BSP_OK;
    case ESP_ERR_INVALID_ARG:
        return BSP_ERROR_PARAM;
    case ESP_ERR_TIMEOUT:
        return BSP_ERROR_TIMEOUT;
    case ESP_ERR_INVALID_STATE:
        return BSP_ERROR_BUSY;
    case ESP_ERR_NOT_SUPPORTED:
        return BSP_ERROR_UNSUPPORTED;
    default:
        return BSP_ERROR;
    }
}

#if CLIGHT_ESP32_NEW_TWAI && SOC_TWAI_SUPPORTED
uint8_t map_twai_bus_state(twai_error_state_t state)
{
    switch (state) {
    case TWAI_ERROR_ACTIVE:
        return static_cast<uint8_t>(BSP_CAN_BUS_ACTIVE);
    case TWAI_ERROR_WARNING:
        return static_cast<uint8_t>(BSP_CAN_BUS_WARNING);
    case TWAI_ERROR_PASSIVE:
        return static_cast<uint8_t>(BSP_CAN_BUS_PASSIVE);
    case TWAI_ERROR_BUS_OFF:
        return static_cast<uint8_t>(BSP_CAN_BUS_OFF);
    default:
        return static_cast<uint8_t>(BSP_CAN_BUS_ACTIVE);
    }
}

bool IRAM_ATTR on_twai_tx_done(twai_node_handle_t, const twai_tx_done_event_data_t *event, void *user_ctx)
{
    auto *map = static_cast<can_instance_map_t *>(user_ctx);
    if (event != nullptr) {
        if (event->is_tx_success) {
            map->tx_hw_done.fetch_add(1U, std::memory_order_relaxed);
        } else {
            map->tx_hw_errors.fetch_add(1U, std::memory_order_relaxed);
        }
    }
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(map->free_tx, &event->done_tx_frame, &woken);
    return woken == pdTRUE;
}

bool IRAM_ATTR on_twai_state_change(twai_node_handle_t, const twai_state_change_event_data_t *event, void *user_ctx)
{
    auto *map = static_cast<can_instance_map_t *>(user_ctx);
    if ((map != nullptr) && (event != nullptr)) {
        map->bus_state.store(map_twai_bus_state(event->new_sta), std::memory_order_relaxed);
    }
    return false;
}

bool IRAM_ATTR on_twai_error(twai_node_handle_t, const twai_error_event_data_t *, void *user_ctx)
{
    auto *map = static_cast<can_instance_map_t *>(user_ctx);
    if (map != nullptr) {
        map->bus_errors.fetch_add(1U, std::memory_order_relaxed);
    }
    return false;
}

bool IRAM_ATTR on_twai_rx_done(twai_node_handle_t handle, const twai_rx_done_event_data_t *event, void *user_ctx)
{
    (void) event;
    auto *map = static_cast<can_instance_map_t *>(user_ctx);
    if ((map == nullptr) || (map->rx_queue == nullptr)) {
        return false;
    }

    uint8_t data[TWAIFD_FRAME_MAX_LEN]{};
    twai_frame_t rx_frame{};
    rx_frame.buffer = data;
    rx_frame.buffer_len = sizeof(data);
    if (twai_node_receive_from_isr(handle, &rx_frame) != ESP_OK) {
        return false;
    }

    bsp_can_frame_t out{};
    out.id = rx_frame.header.id;
    out.dlc = static_cast<uint8_t>(std::min<uint16_t>(twaifd_dlc2len(rx_frame.header.dlc), sizeof(out.data)));
    out.extended_id = rx_frame.header.ide != 0U;
    out.remote_frame = rx_frame.header.rtr != 0U;
    out.fd_frame = rx_frame.header.fdf != 0U;
    out.bitrate_switch = rx_frame.header.brs != 0U;
    if (!out.remote_frame && out.dlc > 0U) {
        std::memcpy(out.data, rx_frame.buffer, out.dlc);
    }

    BaseType_t higher_priority_task_woken = pdFALSE;
    if (xQueueSendFromISR(map->rx_queue, &out, &higher_priority_task_woken) != pdTRUE) {
        map->rx_overruns.fetch_add(1U, std::memory_order_relaxed);
    }
    return higher_priority_task_woken == pdTRUE;
}
#endif

#if SOC_TWAI_SUPPORTED
#if !CLIGHT_ESP32_NEW_TWAI
twai_timing_config_t timing_from_bitrate(uint32_t bitrate)
{
    if (bitrate == 1000000U) {
        return TWAI_TIMING_CONFIG_1MBITS();
    }
    if (bitrate == 800000U) {
        return TWAI_TIMING_CONFIG_800KBITS();
    }
    if (bitrate == 500000U) {
        return TWAI_TIMING_CONFIG_500KBITS();
    }
    if (bitrate == 250000U) {
        return TWAI_TIMING_CONFIG_250KBITS();
    }
    if (bitrate == 125000U) {
        return TWAI_TIMING_CONFIG_125KBITS();
    }
    if (bitrate == 100000U) {
        return TWAI_TIMING_CONFIG_100KBITS();
    }
    return TWAI_TIMING_CONFIG_500KBITS();
}
#endif
#endif

} // namespace

extern "C" int32_t bsp_can_get_default_config(bsp_can_instance_t can_instance, bsp_can_config_t *config, bool enable_can_fd)
{
    if (!valid_instance(can_instance) || (config == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    const auto &map = s_can_map[can_instance];
    if (enable_can_fd && ((map.features & BSP_CAN_FEATURE_CAN_FD) == 0U)) {
        return BSP_ERROR_UNSUPPORTED;
    }
    *config = {};
    config->nominal_bitrate = 500000U;
    config->data_bitrate = enable_can_fd ? 2000000U : 0U;
    config->enable_can_fd = enable_can_fd;
    config->bitrate_switch = enable_can_fd;
    config->internal_loopback = false;
    config->listen_only = false;
    config->tx_queue_len = 16U;
    config->rx_queue_len = 64U;
    config->filter_enabled = false;
    config->filter_ext = false;
    config->filter_start = 0U;
    config->filter_end = 0x7FFU;
    return BSP_OK;
}

extern "C" int32_t bsp_can_init(bsp_can_instance_t can_instance, bool internal_loopback)
{
    bsp_can_config_t config{};
    const int32_t status = bsp_can_get_default_config(can_instance, &config, false);
    if (status != BSP_OK) {
        return status;
    }
    config.internal_loopback = internal_loopback;
    return bsp_can_init_ex(can_instance, &config);
}

extern "C" int32_t bsp_can_init_ex(bsp_can_instance_t can_instance, const bsp_can_config_t *config)
{
    if (!valid_instance(can_instance) || (config == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    auto &map = s_can_map[can_instance];
#if SOC_TWAI_SUPPORTED
#if CLIGHT_ESP32_NEW_TWAI
    if (config->enable_can_fd && ((map.features & BSP_CAN_FEATURE_CAN_FD) == 0U)) {
        return BSP_ERROR_UNSUPPORTED;
    }
    if (config->bitrate_switch && ((map.features & BSP_CAN_FEATURE_BITRATE_SWITCH) == 0U)) {
        return BSP_ERROR_UNSUPPORTED;
    }
    if (map.started || map.installed || (map.node != nullptr)) {
        const auto result = bsp_can_deinit(can_instance);
        if (result != BSP_OK) {
            return result;
        }
    }

    map.rx_queue = xQueueCreate(config->rx_queue_len > 0U ? config->rx_queue_len : 1U, sizeof(bsp_can_frame_t));
    if (map.rx_queue == nullptr) {
        return BSP_ERROR;
    }

    twai_onchip_node_config_t node_config{};
    node_config.io_cfg.tx = static_cast<gpio_num_t>(map.tx_pin);
    node_config.io_cfg.rx = static_cast<gpio_num_t>(map.rx_pin);
    node_config.io_cfg.quanta_clk_out = GPIO_NUM_NC;
    node_config.io_cfg.bus_off_indicator = GPIO_NUM_NC;
    node_config.bit_timing.bitrate = config->nominal_bitrate;
    if (config->enable_can_fd || config->bitrate_switch) {
        node_config.data_timing.bitrate = config->data_bitrate != 0U ? config->data_bitrate : config->nominal_bitrate;
        node_config.data_timing.ssp_permill = 700U;
    }
    node_config.fail_retry_cnt = -1;
    node_config.tx_queue_depth = config->tx_queue_len;
    node_config.flags.enable_self_test = config->internal_loopback ? 1U : 0U;
    node_config.flags.enable_loopback = config->internal_loopback ? 1U : 0U;
    node_config.flags.enable_listen_only = config->listen_only ? 1U : 0U;

    esp_err_t err = twai_new_node_onchip(&node_config, &map.node);
    if (err != ESP_OK) {
        vQueueDelete(map.rx_queue);
        map.rx_queue = nullptr;
        return esp_to_bsp(err);
    }
    map.installed = true;

    // The driver retains both pointers, including when the hardware is busy.
    // Reserve one in-flight frame in addition to the configured software queue.
    const size_t count = static_cast<size_t>(config->tx_queue_len) + 1U;
    map.free_tx = xQueueCreate(count, sizeof(twai_frame_t *));
    map.tx_slots = static_cast<can_tx_slot_t *>(heap_caps_calloc(
        count, sizeof(can_tx_slot_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!map.free_tx || !map.tx_slots) {
        (void) bsp_can_deinit(can_instance);
        return BSP_ERROR;
    }
    for (size_t i = 0; i < count; ++i) {
        auto *message = &map.tx_slots[i].message;
        message->buffer = map.tx_slots[i].payload;
        xQueueSend(map.free_tx, &message, 0);
    }
    twai_event_callbacks_t callbacks{};
    callbacks.on_rx_done = on_twai_rx_done;
    callbacks.on_tx_done = on_twai_tx_done;
    callbacks.on_state_change = on_twai_state_change;
    callbacks.on_error = on_twai_error;
    map.bus_state.store(static_cast<uint8_t>(BSP_CAN_BUS_ACTIVE), std::memory_order_relaxed);
    err = twai_node_register_event_callbacks(map.node, &callbacks, &map);
    if (err != ESP_OK) {
        (void) bsp_can_deinit(can_instance);
        return esp_to_bsp(err);
    }

    if (config->filter_enabled) {
#if SOC_TWAI_RANGE_FILTER_NUM > 0
        twai_mask_filter_config_t close_mask{};
        close_mask.id = UINT32_MAX;
        close_mask.mask = UINT32_MAX;
        for (uint8_t fid = 0U; fid < SOC_TWAI_MASK_FILTER_NUM; ++fid) {
            (void) twai_node_config_mask_filter(map.node, fid, &close_mask);
        }
        twai_range_filter_config_t range_filter{};
        const uint32_t max_id = config->filter_ext ? 0x1FFFFFFFU : 0x7FFU;
        uint32_t lo = (config->filter_start <= max_id) ? config->filter_start : max_id;
        uint32_t hi = (config->filter_end <= max_id) ? config->filter_end : max_id;
        if (lo > hi) {
            const uint32_t tmp = lo;
            lo = hi;
            hi = tmp;
        }
        range_filter.range_low = lo;
        range_filter.range_high = hi;
        range_filter.is_ext = config->filter_ext;
        range_filter.no_classic = false;
        range_filter.no_fd = false;
        err = twai_node_config_range_filter(map.node, 0, &range_filter);
        if (err != ESP_OK) {
            (void) bsp_can_deinit(can_instance);
            return esp_to_bsp(err);
        }
#else
        (void) bsp_can_deinit(can_instance);
        return BSP_ERROR_UNSUPPORTED;
#endif
    } else {
#if SOC_TWAI_RANGE_FILTER_NUM > 0
        twai_range_filter_config_t close_range{};
        close_range.range_low = 1U;
        close_range.range_high = 0U;
        close_range.no_classic = true;
        close_range.no_fd = true;
        (void) twai_node_config_range_filter(map.node, 0, &close_range);
#endif
        twai_mask_filter_config_t std_filter{};
        std_filter.id = 0U;
        std_filter.mask = 0U;
        std_filter.is_ext = false;
        std_filter.no_classic = false;
        std_filter.no_fd = false;
        err = twai_node_config_mask_filter(map.node, 0, &std_filter);
        if (err != ESP_OK) {
            (void) bsp_can_deinit(can_instance);
            return esp_to_bsp(err);
        }

#if SOC_TWAI_MASK_FILTER_NUM > 1
        twai_mask_filter_config_t ext_filter{};
        ext_filter.id = 0U;
        ext_filter.mask = 0U;
        ext_filter.is_ext = true;
        ext_filter.no_classic = false;
        ext_filter.no_fd = false;
        err = twai_node_config_mask_filter(map.node, 1, &ext_filter);
        if (err != ESP_OK) {
            (void) bsp_can_deinit(can_instance);
            return esp_to_bsp(err);
        }
#endif
    }

    err = twai_node_enable(map.node);
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
        (void) bsp_can_deinit(can_instance);
        return esp_to_bsp(err);
    }
    map.started = true;
    return BSP_OK;
#else
    twai_mode_t mode = TWAI_MODE_NORMAL;
    if (config->listen_only) {
        mode = TWAI_MODE_LISTEN_ONLY;
    } else if (config->internal_loopback) {
        mode = TWAI_MODE_NO_ACK;
    }

    twai_general_config_t general = TWAI_GENERAL_CONFIG_DEFAULT(
        static_cast<gpio_num_t>(map.tx_pin),
        static_cast<gpio_num_t>(map.rx_pin),
        mode);
    general.controller_id = map.controller_id;
    general.tx_queue_len = config->tx_queue_len;
    general.rx_queue_len = config->rx_queue_len;

    const twai_timing_config_t timing = timing_from_bitrate(config->nominal_bitrate);
    const twai_filter_config_t filter = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    esp_err_t err = twai_driver_install(&general, &timing, &filter);
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
        return esp_to_bsp(err);
    }
    map.installed = true;
    err = twai_start();
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
        return esp_to_bsp(err);
    }
    map.started = true;
    return BSP_OK;
#endif
#else
    return BSP_ERROR_UNSUPPORTED;
#endif
}

extern "C" int32_t bsp_can_deinit(bsp_can_instance_t can_instance)
{
    if (!valid_instance(can_instance)) {
        return BSP_ERROR_PARAM;
    }
#if SOC_TWAI_SUPPORTED
    auto &map = s_can_map[can_instance];
#if CLIGHT_ESP32_NEW_TWAI
    if (map.started && (map.node != nullptr)) {
        const esp_err_t disable_status = twai_node_disable(map.node);
        if ((disable_status != ESP_OK) && (disable_status != ESP_ERR_INVALID_STATE)) {
            return esp_to_bsp(disable_status);
        }
        map.started = false;
    }
    if (map.node != nullptr) {
        const esp_err_t delete_status = twai_node_delete(map.node);
        if (delete_status != ESP_OK) {
            return esp_to_bsp(delete_status);
        }
        map.node = nullptr;
        map.installed = false;
    }
    if (map.rx_queue != nullptr) {
        vQueueDelete(map.rx_queue);
        map.rx_queue = nullptr;
    }
    if (map.free_tx != nullptr) {
        vQueueDelete(map.free_tx);
        map.free_tx = nullptr;
    }
    heap_caps_free(map.tx_slots);
    map.tx_slots = nullptr;
    return BSP_OK;
#else
    if (map.started) {
        const esp_err_t stop_status = twai_stop();
        if ((stop_status != ESP_OK) && (stop_status != ESP_ERR_INVALID_STATE)) {
            return esp_to_bsp(stop_status);
        }
        map.started = false;
    }
    if (map.installed) {
        const esp_err_t uninstall_status = twai_driver_uninstall();
        if ((uninstall_status != ESP_OK) && (uninstall_status != ESP_ERR_INVALID_STATE)) {
            return esp_to_bsp(uninstall_status);
        }
        map.installed = false;
    }
    return BSP_OK;
#endif
#else
    return BSP_ERROR_UNSUPPORTED;
#endif
}

extern "C" int32_t bsp_can_transmit(bsp_can_instance_t can_instance, const bsp_can_frame_t *frame, uint32_t timeout_ms)
{
    if (!valid_instance(can_instance) || (frame == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    if ((frame->dlc > 8U) && !frame->fd_frame) {
        return BSP_ERROR_PARAM;
    }
    if (frame->dlc > TWAIFD_FRAME_MAX_LEN) {
        return BSP_ERROR_PARAM;
    }
#if SOC_TWAI_SUPPORTED
#if CLIGHT_ESP32_NEW_TWAI
    auto &map = s_can_map[can_instance];
    if (!map.started || (map.node == nullptr)) {
        return BSP_ERROR_BUSY;
    }
    if (map.bus_state.load(std::memory_order_relaxed) == static_cast<uint8_t>(BSP_CAN_BUS_OFF)) {
        return BSP_ERROR_BUSY;
    }
    if (frame->fd_frame && ((map.features & BSP_CAN_FEATURE_CAN_FD) == 0U)) {
        return BSP_ERROR_UNSUPPORTED;
    }
    if (frame->bitrate_switch && ((map.features & BSP_CAN_FEATURE_BITRATE_SWITCH) == 0U)) {
        return BSP_ERROR_UNSUPPORTED;
    }

    twai_frame_t *slot = nullptr;
    const TickType_t wait = timeout_ms == UINT32_MAX ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    if (xQueueReceive(map.free_tx, &slot, wait) != pdTRUE) {
        return BSP_ERROR_TIMEOUT;
    }
    auto &message = *slot;
    message.header = {};
    message.header.id = frame->id;
    message.header.dlc = frame->fd_frame ? twaifd_len2dlc(frame->dlc) : frame->dlc;
    message.header.ide = frame->extended_id ? 1U : 0U;
    message.header.rtr = frame->remote_frame ? 1U : 0U;
    message.header.fdf = frame->fd_frame ? 1U : 0U;
    message.header.brs = frame->bitrate_switch ? 1U : 0U;
    message.buffer_len = frame->remote_frame ? 0U : twaifd_dlc2len(message.header.dlc);
    if (message.buffer_len) {
        std::memcpy(message.buffer, frame->data, frame->dlc);
        std::memset(message.buffer + frame->dlc, 0, message.buffer_len - frame->dlc);
    }
    const esp_err_t result = twai_node_transmit(map.node, slot, 0);
    if (result == ESP_OK) {
        map.tx_enqueued.fetch_add(1U, std::memory_order_relaxed);
    } else {
        xQueueSend(map.free_tx, &slot, 0);
    }
    return esp_to_bsp(result);
#else
    if (frame->fd_frame || frame->bitrate_switch || (frame->dlc > TWAI_FRAME_MAX_LEN)) {
        return BSP_ERROR_UNSUPPORTED;
    }
    twai_message_t message{};
    message.identifier = frame->id;
    message.data_length_code = frame->dlc;
    message.extd = frame->extended_id ? 1U : 0U;
    message.rtr = frame->remote_frame ? 1U : 0U;
    if (!frame->remote_frame && frame->dlc > 0U) {
        std::memcpy(message.data, frame->data, frame->dlc);
    }
    return esp_to_bsp(twai_transmit(&message, pdMS_TO_TICKS(timeout_ms)));
#endif
#else
    return BSP_ERROR_UNSUPPORTED;
#endif
}

extern "C" int32_t bsp_can_receive(bsp_can_instance_t can_instance, bsp_can_frame_t *frame, uint32_t timeout_ms)
{
    if (!valid_instance(can_instance) || (frame == nullptr)) {
        return BSP_ERROR_PARAM;
    }
#if SOC_TWAI_SUPPORTED
#if CLIGHT_ESP32_NEW_TWAI
    auto &map = s_can_map[can_instance];
    if ((map.rx_queue == nullptr) || !map.started) {
        return BSP_ERROR_BUSY;
    }
    if (xQueueReceive(map.rx_queue, frame, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        return BSP_ERROR_TIMEOUT;
    }
    return BSP_OK;
#else
    twai_message_t message{};
    const esp_err_t err = twai_receive(&message, pdMS_TO_TICKS(timeout_ms));
    if (err != ESP_OK) {
        return esp_to_bsp(err);
    }
    *frame = {};
    frame->id = message.identifier;
    frame->dlc = message.data_length_code;
    frame->extended_id = message.extd != 0U;
    frame->remote_frame = message.rtr != 0U;
    if (!frame->remote_frame && frame->dlc > 0U) {
        std::memcpy(frame->data, message.data, frame->dlc);
    }
    return BSP_OK;
#endif
#else
    return BSP_ERROR_UNSUPPORTED;
#endif
}

extern "C" uint32_t bsp_can_get_features(bsp_can_instance_t can_instance)
{
    if (!valid_instance(can_instance)) {
        return 0U;
    }
    return s_can_map[can_instance].features;
}

extern "C" int32_t bsp_can_get_stats(bsp_can_instance_t can_instance, bsp_can_stats_t *stats)
{
    if (!valid_instance(can_instance) || (stats == nullptr)) {
        return BSP_ERROR_PARAM;
    }
    *stats = {};
#if SOC_TWAI_SUPPORTED && CLIGHT_ESP32_NEW_TWAI
    const auto &map = s_can_map[can_instance];
    stats->tx_enqueued = map.tx_enqueued.load(std::memory_order_relaxed);
    stats->tx_hw_done = map.tx_hw_done.load(std::memory_order_relaxed);
    stats->tx_hw_errors = map.tx_hw_errors.load(std::memory_order_relaxed);
    stats->bus_errors = map.bus_errors.load(std::memory_order_relaxed);
    stats->rx_overruns = map.rx_overruns.load(std::memory_order_relaxed);
    stats->bus_state = static_cast<bsp_can_bus_state_t>(map.bus_state.load(std::memory_order_relaxed));
    return BSP_OK;
#else
    return BSP_ERROR_UNSUPPORTED;
#endif
}

extern "C" int32_t bsp_can_recover(bsp_can_instance_t can_instance)
{
    if (!valid_instance(can_instance)) {
        return BSP_ERROR_PARAM;
    }
#if SOC_TWAI_SUPPORTED && CLIGHT_ESP32_NEW_TWAI
    auto &map = s_can_map[can_instance];
    if (!map.started || (map.node == nullptr)) {
        return BSP_ERROR_BUSY;
    }
    return esp_to_bsp(twai_node_recover(map.node));
#else
    return BSP_ERROR_UNSUPPORTED;
#endif
}

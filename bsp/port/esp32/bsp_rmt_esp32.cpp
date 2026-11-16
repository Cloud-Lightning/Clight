#include "bsp_rmt.h"

#include <cstdlib>
#include <cstring>
#include <cstdint>

extern "C" {
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "freertos/FreeRTOS.h"
}

namespace {

constexpr std::uint32_t kRmtResolutionHz = 10000000U;

struct LedStripEncoder {
    rmt_encoder_t base;
    rmt_encoder_handle_t bytesEncoder;
    rmt_encoder_handle_t copyEncoder;
    int state;
    rmt_symbol_word_t resetCode;
};

struct RmtMap {
    int gpio;
    bool initialized;
    rmt_channel_handle_t channel;
    rmt_encoder_handle_t encoder;
};

#define BSP_RMT_MAP_ITEM(name, channel, has_pinmux) \
    { static_cast<int>(name##_GPIO_PIN), false, nullptr, nullptr },
RmtMap s_rmt_map[BSP_RMT_MAX] = {
    BSP_RMT_LIST(BSP_RMT_MAP_ITEM)
};
#undef BSP_RMT_MAP_ITEM

std::size_t encode_led_strip(rmt_encoder_t *encoder,
                             rmt_channel_handle_t channel,
                             const void *primaryData,
                             std::size_t dataSize,
                             rmt_encode_state_t *retState)
{
    auto *ledEncoder = __containerof(encoder, LedStripEncoder, base);
    rmt_encode_state_t sessionState = RMT_ENCODING_RESET;
    int state = static_cast<int>(RMT_ENCODING_RESET);
    std::size_t encodedSymbols = 0U;

    switch (ledEncoder->state) {
    case 0:
        encodedSymbols += ledEncoder->bytesEncoder->encode(ledEncoder->bytesEncoder,
                                                           channel,
                                                           primaryData,
                                                           dataSize,
                                                           &sessionState);
        if ((static_cast<int>(sessionState) & static_cast<int>(RMT_ENCODING_COMPLETE)) != 0) {
            ledEncoder->state = 1;
        }
        if ((static_cast<int>(sessionState) & static_cast<int>(RMT_ENCODING_MEM_FULL)) != 0) {
            state |= static_cast<int>(RMT_ENCODING_MEM_FULL);
            break;
        }
        [[fallthrough]];
    case 1:
        encodedSymbols += ledEncoder->copyEncoder->encode(ledEncoder->copyEncoder,
                                                          channel,
                                                          &ledEncoder->resetCode,
                                                          sizeof(ledEncoder->resetCode),
                                                          &sessionState);
        if ((static_cast<int>(sessionState) & static_cast<int>(RMT_ENCODING_COMPLETE)) != 0) {
            ledEncoder->state = RMT_ENCODING_RESET;
            state |= static_cast<int>(RMT_ENCODING_COMPLETE);
        }
        if ((static_cast<int>(sessionState) & static_cast<int>(RMT_ENCODING_MEM_FULL)) != 0) {
            state |= static_cast<int>(RMT_ENCODING_MEM_FULL);
        }
        break;
    default:
        ledEncoder->state = RMT_ENCODING_RESET;
        break;
    }

    *retState = static_cast<rmt_encode_state_t>(state);
    return encodedSymbols;
}

esp_err_t del_led_strip_encoder(rmt_encoder_t *encoder)
{
    auto *ledEncoder = __containerof(encoder, LedStripEncoder, base);
    if (ledEncoder->bytesEncoder != nullptr) {
        (void)rmt_del_encoder(ledEncoder->bytesEncoder);
    }
    if (ledEncoder->copyEncoder != nullptr) {
        (void)rmt_del_encoder(ledEncoder->copyEncoder);
    }
    std::free(ledEncoder);
    return ESP_OK;
}

esp_err_t reset_led_strip_encoder(rmt_encoder_t *encoder)
{
    auto *ledEncoder = __containerof(encoder, LedStripEncoder, base);
    (void)rmt_encoder_reset(ledEncoder->bytesEncoder);
    (void)rmt_encoder_reset(ledEncoder->copyEncoder);
    ledEncoder->state = RMT_ENCODING_RESET;
    return ESP_OK;
}

esp_err_t new_led_strip_encoder(rmt_encoder_handle_t *out)
{
    if (out == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }

    auto *ledEncoder = static_cast<LedStripEncoder *>(rmt_alloc_encoder_mem(sizeof(LedStripEncoder)));
    if (ledEncoder == nullptr) {
        return ESP_ERR_NO_MEM;
    }
    std::memset(ledEncoder, 0, sizeof(*ledEncoder));

    ledEncoder->base.encode = encode_led_strip;
    ledEncoder->base.del = del_led_strip_encoder;
    ledEncoder->base.reset = reset_led_strip_encoder;

    rmt_bytes_encoder_config_t bytesConfig = {};
    bytesConfig.bit0.duration0 = static_cast<std::uint16_t>(0.3 * kRmtResolutionHz / 1000000);
    bytesConfig.bit0.level0 = 1;
    bytesConfig.bit0.duration1 = static_cast<std::uint16_t>(0.9 * kRmtResolutionHz / 1000000);
    bytesConfig.bit0.level1 = 0;
    bytesConfig.bit1.duration0 = static_cast<std::uint16_t>(0.9 * kRmtResolutionHz / 1000000);
    bytesConfig.bit1.level0 = 1;
    bytesConfig.bit1.duration1 = static_cast<std::uint16_t>(0.3 * kRmtResolutionHz / 1000000);
    bytesConfig.bit1.level1 = 0;
    bytesConfig.flags.msb_first = 1;
    esp_err_t err = rmt_new_bytes_encoder(&bytesConfig, &ledEncoder->bytesEncoder);
    if (err != ESP_OK) {
        std::free(ledEncoder);
        return err;
    }

    rmt_copy_encoder_config_t copyConfig = {};
    err = rmt_new_copy_encoder(&copyConfig, &ledEncoder->copyEncoder);
    if (err != ESP_OK) {
        (void)rmt_del_encoder(ledEncoder->bytesEncoder);
        std::free(ledEncoder);
        return err;
    }

    const std::uint32_t resetTicks = kRmtResolutionHz / 1000000U * 50U / 2U;
    ledEncoder->resetCode.level0 = 0;
    ledEncoder->resetCode.duration0 = static_cast<std::uint16_t>(resetTicks);
    ledEncoder->resetCode.level1 = 0;
    ledEncoder->resetCode.duration1 = static_cast<std::uint16_t>(resetTicks);
    *out = &ledEncoder->base;
    return ESP_OK;
}

} // namespace

int32_t bsp_rmt_init(bsp_rmt_instance_t instance)
{
    if (instance >= BSP_RMT_MAX) {
        return BSP_ERROR_PARAM;
    }

    auto &map = s_rmt_map[instance];
    if (map.initialized) {
        return BSP_OK;
    }

    rmt_tx_channel_config_t txConfig = {};
    txConfig.gpio_num = static_cast<gpio_num_t>(map.gpio);
    txConfig.clk_src = RMT_CLK_SRC_DEFAULT;
    txConfig.resolution_hz = kRmtResolutionHz;
    txConfig.mem_block_symbols = 64;
    txConfig.trans_queue_depth = 4;
    txConfig.intr_priority = 0;
    txConfig.flags.invert_out = 0;
    txConfig.flags.with_dma = 0;
    txConfig.flags.allow_pd = 0;
    txConfig.flags.init_level = 0;

    if (rmt_new_tx_channel(&txConfig, &map.channel) != ESP_OK) {
        return BSP_ERROR;
    }
    if (new_led_strip_encoder(&map.encoder) != ESP_OK) {
        return BSP_ERROR;
    }
    if (rmt_enable(map.channel) != ESP_OK) {
        return BSP_ERROR;
    }

    map.initialized = true;
    return BSP_OK;
}

int32_t bsp_rmt_ws2812_write(bsp_rmt_instance_t instance, const uint8_t *grb_data, uint16_t len)
{
    if ((instance >= BSP_RMT_MAX) || (grb_data == nullptr) || (len == 0U)) {
        return BSP_ERROR_PARAM;
    }
    if (bsp_rmt_init(instance) != BSP_OK) {
        return BSP_ERROR;
    }

    rmt_transmit_config_t txConfig = {
        .loop_count = 0,
        .flags = {
            .eot_level = 0,
            .queue_nonblocking = 0,
        },
    };
    auto &map = s_rmt_map[instance];
    return (rmt_transmit(map.channel, map.encoder, grb_data, len, &txConfig) == ESP_OK) ? BSP_OK : BSP_ERROR;
}

int32_t bsp_rmt_wait_done(bsp_rmt_instance_t instance, uint32_t timeout_ms)
{
    if (instance >= BSP_RMT_MAX) {
        return BSP_ERROR_PARAM;
    }
    auto &map = s_rmt_map[instance];
    if (!map.initialized) {
        return BSP_ERROR_PARAM;
    }

    const TickType_t ticks = (timeout_ms == 0U) ? 0U : pdMS_TO_TICKS(timeout_ms);
    const esp_err_t err = rmt_tx_wait_all_done(map.channel, ticks);
    if (err == ESP_OK) {
        return BSP_OK;
    }
    if (err == ESP_ERR_TIMEOUT) {
        return BSP_ERROR_BUSY;
    }
    return BSP_ERROR;
}

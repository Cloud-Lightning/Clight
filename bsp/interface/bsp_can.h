/**
 * @file bsp_can.h
 * @brief Generic classic CAN / CAN FD BSP interface.
 */

#ifndef BSP_CAN_H
#define BSP_CAN_H

#include "bsp_common.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_CAN_FEATURE_CLASSIC           (1U << 0)
#define BSP_CAN_FEATURE_CAN_FD            (1U << 1)
#define BSP_CAN_FEATURE_BITRATE_SWITCH    (1U << 2)
#define BSP_CAN_FEATURE_STANDARD_ID       (1U << 3)
#define BSP_CAN_FEATURE_EXTENDED_ID       (1U << 4)
#define BSP_CAN_FEATURE_REMOTE_FRAME      (1U << 5)
#define BSP_CAN_FEATURE_NORMAL_MODE       (1U << 6)
#define BSP_CAN_FEATURE_LISTEN_ONLY       (1U << 7)
#define BSP_CAN_FEATURE_LOOPBACK          (1U << 8)
#define BSP_CAN_FEATURE_RX_POLLING        (1U << 9)
#define BSP_CAN_FEATURE_TX_BLOCKING       (1U << 10)

#include "board_config.h"

#ifndef BSP_CAN_LIST
#define BSP_CAN_LIST(X) \
    X(BSP_CAN_MAIN, 0, 0, 0, BSP_CAN_FEATURE_CLASSIC | BSP_CAN_FEATURE_STANDARD_ID | BSP_CAN_FEATURE_EXTENDED_ID)
#endif

typedef enum {
#define BSP_CAN_ENUM_ITEM(name, controller, tx_pin, rx_pin, features) name,
    BSP_CAN_LIST(BSP_CAN_ENUM_ITEM)
#undef BSP_CAN_ENUM_ITEM
    BSP_CAN_MAX
} bsp_can_instance_t;

typedef struct {
    uint32_t id;
    uint8_t dlc;
    bool extended_id;
    bool remote_frame;
    bool fd_frame;
    bool bitrate_switch;
    uint8_t data[64];
} bsp_can_frame_t;

typedef struct {
    uint32_t nominal_bitrate;
    uint32_t data_bitrate;
    bool enable_can_fd;
    bool bitrate_switch;
    bool internal_loopback;
    bool listen_only;
    uint8_t tx_queue_len;
    uint8_t rx_queue_len;
    bool filter_enabled;
    bool filter_ext;
    uint32_t filter_start;
    uint32_t filter_end;
} bsp_can_config_t;

typedef enum {
    BSP_CAN_BUS_ACTIVE = 0,
    BSP_CAN_BUS_WARNING = 1,
    BSP_CAN_BUS_PASSIVE = 2,
    BSP_CAN_BUS_OFF = 3,
} bsp_can_bus_state_t;

typedef struct {
    uint32_t tx_enqueued;
    uint32_t tx_hw_done;
    uint32_t tx_hw_errors;
    uint32_t bus_errors;
    uint32_t rx_overruns;
    bsp_can_bus_state_t bus_state;
} bsp_can_stats_t;

int32_t bsp_can_get_default_config(bsp_can_instance_t can_instance, bsp_can_config_t *config, bool enable_can_fd);
int32_t bsp_can_init(bsp_can_instance_t can_instance, bool internal_loopback);
int32_t bsp_can_init_ex(bsp_can_instance_t can_instance, const bsp_can_config_t *config);
int32_t bsp_can_deinit(bsp_can_instance_t can_instance);
int32_t bsp_can_transmit(bsp_can_instance_t can_instance, const bsp_can_frame_t *frame, uint32_t timeout_ms);
int32_t bsp_can_receive(bsp_can_instance_t can_instance, bsp_can_frame_t *frame, uint32_t timeout_ms);
uint32_t bsp_can_get_features(bsp_can_instance_t can_instance);
int32_t bsp_can_get_stats(bsp_can_instance_t can_instance, bsp_can_stats_t *stats);
int32_t bsp_can_recover(bsp_can_instance_t can_instance);

#ifdef __cplusplus
}
#endif

#endif /* BSP_CAN_H */

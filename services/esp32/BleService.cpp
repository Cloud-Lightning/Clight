#include "BleService.hpp"

#if defined(CONFIG_BT_ENABLED) && defined(CONFIG_BT_NIMBLE_ENABLED)

#include <cstring>

extern "C" {
#include "esp_log.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
}

extern "C" void ble_store_config_init(void);

namespace {

constexpr const char *kTag = "ClightBLE";
constexpr std::uint16_t kInvalidConnHandle = 0xFFFFU;

BleService::ReceiveCallback s_receive_callback = nullptr;
void *s_receive_arg = nullptr;
std::uint16_t s_conn_handle = kInvalidConnHandle;
std::uint16_t s_tx_value_handle = 0U;
std::uint8_t s_own_addr_type = 0U;
bool s_initialized = false;
bool s_started = false;
char s_device_name[32] = "Clight-C3";

// Nordic UART Service UUIDs, encoded little-endian for NimBLE.
const ble_uuid128_t kNusServiceUuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e);
const ble_uuid128_t kNusRxUuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x40, 0x6e);
const ble_uuid128_t kNusTxUuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x40, 0x6e);

int access_callback(std::uint16_t connHandle,
                    std::uint16_t attrHandle,
                    ble_gatt_access_ctxt *ctxt,
                    void *arg)
{
    (void)connHandle;
    (void)attrHandle;
    (void)arg;

    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        std::uint8_t buffer[128] = {};
        std::uint16_t len = 0U;
        const int rc = ble_hs_mbuf_to_flat(ctxt->om, buffer, sizeof(buffer), &len);
        if (rc != 0) {
            return BLE_ATT_ERR_UNLIKELY;
        }
        if (s_receive_callback != nullptr) {
            s_receive_callback(ByteView(buffer, len), s_receive_arg);
        }
        return 0;
    }

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        static constexpr char status[] = "Clight-C3";
        const int rc = os_mbuf_append(ctxt->om, status, sizeof(status) - 1U);
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    return BLE_ATT_ERR_UNLIKELY;
}

ble_gatt_chr_def s_nus_characteristics[3] = {};
ble_gatt_svc_def s_gatt_services[2] = {};

void advertise();

void init_gatt_defs()
{
    std::memset(s_nus_characteristics, 0, sizeof(s_nus_characteristics));
    std::memset(s_gatt_services, 0, sizeof(s_gatt_services));

    s_nus_characteristics[0].uuid = &kNusRxUuid.u;
    s_nus_characteristics[0].access_cb = access_callback;
    s_nus_characteristics[0].flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP;

    s_nus_characteristics[1].uuid = &kNusTxUuid.u;
    s_nus_characteristics[1].access_cb = access_callback;
    s_nus_characteristics[1].flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY;
    s_nus_characteristics[1].val_handle = &s_tx_value_handle;

    s_gatt_services[0].type = BLE_GATT_SVC_TYPE_PRIMARY;
    s_gatt_services[0].uuid = &kNusServiceUuid.u;
    s_gatt_services[0].characteristics = s_nus_characteristics;
}

int gap_event(ble_gap_event *event, void *)
{
    switch (event->type) {
    case BLE_GAP_EVENT_LINK_ESTAB:
        if (event->link_estab.status == 0) {
            s_conn_handle = event->link_estab.conn_handle;
        } else {
            advertise();
        }
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        s_conn_handle = kInvalidConnHandle;
        advertise();
        return 0;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        return 0;
    default:
        return 0;
    }
}

void advertise()
{
    ble_hs_adv_fields fields = {};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128 = const_cast<ble_uuid128_t *>(&kNusServiceUuid);
    fields.num_uuids128 = 1;
    fields.uuids128_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(kTag, "set adv fields failed rc=%d", rc);
        return;
    }

    ble_hs_adv_fields rspFields = {};
    rspFields.name = reinterpret_cast<std::uint8_t *>(s_device_name);
    rspFields.name_len = std::strlen(s_device_name);
    rspFields.name_is_complete = 1;
    rc = ble_gap_adv_rsp_set_fields(&rspFields);
    if (rc != 0) {
        ESP_LOGE(kTag, "set scan response failed rc=%d", rc);
        return;
    }

    ble_gap_adv_params params = {};
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    rc = ble_gap_adv_start(s_own_addr_type, nullptr, BLE_HS_FOREVER, &params, gap_event, nullptr);
    if (rc != 0) {
        ESP_LOGE(kTag, "start advertising failed rc=%d", rc);
        return;
    }
    ESP_LOGI(kTag, "advertising as %s", s_device_name);
}

void on_reset(int reason)
{
    ESP_LOGE(kTag, "reset reason=%d", reason);
}

void on_sync()
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(kTag, "ensure addr failed rc=%d", rc);
        return;
    }
    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(kTag, "infer addr failed rc=%d", rc);
        return;
    }
    advertise();
}

void host_task(void *)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

} // namespace

#endif

Status BleService::init(const char *deviceName)
{
#if defined(CONFIG_BT_ENABLED) && defined(CONFIG_BT_NIMBLE_ENABLED)
    if (s_initialized) {
        return Status::Ok;
    }
    if (deviceName != nullptr && deviceName[0] != '\0') {
        std::strncpy(s_device_name, deviceName, sizeof(s_device_name) - 1U);
        s_device_name[sizeof(s_device_name) - 1U] = '\0';
    }

    if (nimble_port_init() != ESP_OK) {
        return Status::Error;
    }

    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    init_gatt_defs();

    int rc = ble_gatts_count_cfg(s_gatt_services);
    if (rc != 0) {
        return Status::Error;
    }
    rc = ble_gatts_add_svcs(s_gatt_services);
    if (rc != 0) {
        return Status::Error;
    }

    rc = ble_svc_gap_device_name_set(s_device_name);
    if (rc != 0) {
        return Status::Error;
    }

    ble_store_config_init();
    nimble_port_freertos_init(host_task);
    s_initialized = true;
    return Status::Ok;
#else
    (void)deviceName;
    return Status::Unsupported;
#endif
}

Status BleService::startAdvertising(const BleAdvertisingConfig &config)
{
#if defined(CONFIG_BT_ENABLED) && defined(CONFIG_BT_NIMBLE_ENABLED)
    const auto status = init(config.deviceName);
    if (status != Status::Ok) {
        return status;
    }
    s_started = true;
    return Status::Ok;
#else
    (void)config;
    return Status::Unsupported;
#endif
}

Status BleService::addGattService(std::uint16_t)
{
    return Status::Unsupported;
}

Status BleService::onReceive(ReceiveCallback callback, void *arg)
{
#if defined(CONFIG_BT_ENABLED) && defined(CONFIG_BT_NIMBLE_ENABLED)
    s_receive_callback = callback;
    s_receive_arg = arg;
    return Status::Ok;
#else
    (void)callback;
    (void)arg;
    return Status::Unsupported;
#endif
}

Status BleService::notify(ByteView data)
{
#if defined(CONFIG_BT_ENABLED) && defined(CONFIG_BT_NIMBLE_ENABLED)
    if ((s_conn_handle == kInvalidConnHandle) || data.empty() || (s_tx_value_handle == 0U)) {
        return Status::Busy;
    }

    os_mbuf *om = ble_hs_mbuf_from_flat(data.data(), data.size());
    if (om == nullptr) {
        return Status::Error;
    }
    const int rc = ble_gatts_notify_custom(s_conn_handle, s_tx_value_handle, om);
    return (rc == 0) ? Status::Ok : Status::Error;
#else
    (void)data;
    return Status::Unsupported;
#endif
}

bool BleService::available() const
{
#if defined(CONFIG_BT_ENABLED) && defined(CONFIG_BT_NIMBLE_ENABLED)
    return s_initialized || !s_started;
#else
    return false;
#endif
}

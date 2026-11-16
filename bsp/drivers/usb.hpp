#pragma once

#include "bsp_usb.h"

namespace bsp {

class UsbCdc {
public:
    int Write(const uint8_t *data, uint16_t len) const { return bsp_usb_cdc_write(data, len); }
    uint32_t Read(uint8_t *data, uint32_t len) const { return bsp_usb_cdc_read(data, len); }
    uint32_t Available() const { return bsp_usb_cdc_available(); }
    bool IsConnected() const { return bsp_usb_cdc_is_connected(); }
};

} // namespace bsp

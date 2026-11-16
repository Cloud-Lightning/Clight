#include "bsp_usb.h"

/*
 * USB CDC is opt-in per project. The CubeMX "usb.h" and the TinyUSB middleware
 * only exist in projects that actually ran the TinyUSB port, so including them
 * unconditionally breaks every board without USB (e.g. g474_foc).
 *
 * clight_stm32.cmake sets BSP_USB_CDC_ENABLED=1 automatically when it detects
 * Core/Inc/usb.h + Middlewares/Third_Party/tinyusb/src in the project.
 */
#if defined(BSP_USB_CDC_ENABLED)

extern "C" {
#include "usb.h"
#include "tusb.h"
}

int32_t bsp_usb_cdc_init_stack(void)
{
    MX_USB_TinyUSB_Init();
    tusb_init();
    return BSP_OK;
}

void bsp_usb_cdc_poll(void)
{
    tud_task();
}

int32_t bsp_usb_cdc_write(const uint8_t *data, uint16_t len)
{
    if ((data == nullptr) || (len == 0U)) {
        return BSP_ERROR_PARAM;
    }

    if (!tud_cdc_connected()) {
        return BSP_ERROR_BUSY;
    }

    const auto available = tud_cdc_write_available();
    if (available < len) {
        return BSP_ERROR_BUSY;
    }

    const auto written = tud_cdc_write(data, len);
    if (written != len) {
        tud_cdc_write_clear();
        return BSP_ERROR_BUSY;
    }

    tud_cdc_write_flush();
    return BSP_OK;
}

uint32_t bsp_usb_cdc_read(uint8_t *data, uint32_t len)
{
    if ((data == nullptr) || (len == 0U)) {
        return 0U;
    }

    return tud_cdc_read(data, len);
}

uint32_t bsp_usb_cdc_available(void)
{
    return tud_cdc_available();
}

bool bsp_usb_cdc_is_connected(void)
{
    return tud_cdc_connected();
}

#else /* !BSP_USB_CDC_ENABLED -- this project has no TinyUSB port */

int32_t bsp_usb_cdc_init_stack(void)
{
    return BSP_ERROR_UNSUPPORTED;
}

void bsp_usb_cdc_poll(void)
{
}

int32_t bsp_usb_cdc_write(const uint8_t *data, uint16_t len)
{
    (void) data;
    (void) len;
    return BSP_ERROR_UNSUPPORTED;
}

uint32_t bsp_usb_cdc_read(uint8_t *data, uint32_t len)
{
    (void) data;
    (void) len;
    return 0U;
}

uint32_t bsp_usb_cdc_available(void)
{
    return 0U;
}

bool bsp_usb_cdc_is_connected(void)
{
    return false;
}

#endif /* BSP_USB_CDC_ENABLED */

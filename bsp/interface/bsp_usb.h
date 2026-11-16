#ifndef BSP_USB_H
#define BSP_USB_H

#include "bsp_common.h"

#ifdef __cplusplus
extern "C" {
#endif

int32_t bsp_usb_cdc_write(const uint8_t *data, uint16_t len);
uint32_t bsp_usb_cdc_read(uint8_t *data, uint32_t len);
uint32_t bsp_usb_cdc_available(void);
bool bsp_usb_cdc_is_connected(void);
int32_t bsp_usb_cdc_init_stack(void);
void bsp_usb_cdc_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_USB_H */

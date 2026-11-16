#ifndef BSP_FLASH_H
#define BSP_FLASH_H

#include "bsp_common.h"

#ifdef __cplusplus
extern "C" {
#endif

uint32_t bsp_flash_get_size(void);
uint32_t bsp_flash_get_page_size(void);
uint32_t bsp_flash_get_base_address(void);
int32_t bsp_flash_erase_page(uint32_t address);
int32_t bsp_flash_program_doubleword(uint32_t address, uint64_t data);

#ifdef __cplusplus
}
#endif

#endif /* BSP_FLASH_H */

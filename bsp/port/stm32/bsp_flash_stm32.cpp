#include "bsp_flash.h"

extern "C" {
#include "main.h"
}

namespace {

uint32_t flash_error_flags()
{
    return FLASH_FLAG_OPERR | FLASH_FLAG_PROGERR | FLASH_FLAG_WRPERR |
           FLASH_FLAG_PGAERR | FLASH_FLAG_SIZERR | FLASH_FLAG_PGSERR |
           FLASH_FLAG_MISERR | FLASH_FLAG_FASTERR | FLASH_FLAG_RDERR |
           FLASH_FLAG_OPTVERR;
}

void resolve_page(uint32_t address, uint32_t *bank, uint32_t *page)
{
    const uint32_t offset = address - FLASH_BASE;
    const uint32_t page_size = bsp_flash_get_page_size();
    *bank = FLASH_BANK_1;
    *page = offset / page_size;
}

} // namespace

uint32_t bsp_flash_get_size(void)
{
    return static_cast<uint32_t>(*reinterpret_cast<const uint16_t *>(FLASHSIZE_BASE)) * 1024UL;
}

uint32_t bsp_flash_get_page_size(void)
{
    return 2048UL;
}

uint32_t bsp_flash_get_base_address(void)
{
    return FLASH_BASE;
}

int32_t bsp_flash_erase_page(uint32_t address)
{
    uint32_t bank = 0U;
    uint32_t page = 0U;
    resolve_page(address, &bank, &page);

    FLASH_EraseInitTypeDef erase = {};
    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.Banks = bank;
    erase.Page = page;
    erase.NbPages = 1U;

    uint32_t page_error = 0U;
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(flash_error_flags());
    const auto status = HAL_FLASHEx_Erase(&erase, &page_error);
    HAL_FLASH_Lock();
    return (status == HAL_OK) ? BSP_OK : BSP_ERROR;
}

int32_t bsp_flash_program_doubleword(uint32_t address, uint64_t data)
{
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(flash_error_flags());
    const auto status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, address, data);
    HAL_FLASH_Lock();
    return (status == HAL_OK) ? BSP_OK : BSP_ERROR;
}

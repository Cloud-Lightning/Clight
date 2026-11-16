#pragma once

#include "bsp_flash.h"

namespace bsp {

class Flash {
public:
    static uint32_t Size() { return bsp_flash_get_size(); }
    static uint32_t PageSize() { return bsp_flash_get_page_size(); }
    static int ErasePage(uint32_t address) { return bsp_flash_erase_page(address); }
    static int ProgramDoubleword(uint32_t address, uint64_t data)
    {
        return bsp_flash_program_doubleword(address, data);
    }
};

} // namespace bsp

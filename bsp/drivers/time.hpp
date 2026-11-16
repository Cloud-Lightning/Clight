#pragma once

#include "bsp_time.h"

namespace bsp {

class Time {
public:
    static uint32_t Millis() { return bsp_time_millis(); }
    static void DelayMs(uint32_t delay_ms) { bsp_time_delay_ms(delay_ms); }
};

} // namespace bsp

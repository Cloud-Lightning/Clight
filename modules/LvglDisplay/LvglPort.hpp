#pragma once

#include "Common.hpp"
#include "LvglDisplay.hpp"
#include "LvglInput.hpp"

#include <cstdint>

#if __has_include("lvgl.h")
#include "lvgl.h"
#define CLIGHT_LVGL_PORT_AVAILABLE 1
#elif __has_include("lvgl/lvgl.h")
#include "lvgl/lvgl.h"
#define CLIGHT_LVGL_PORT_AVAILABLE 1
#else
#define CLIGHT_LVGL_PORT_AVAILABLE 0
#endif

class LvglPort {
public:
    Status init(LvglDisplay &display,
                std::uint16_t width,
                std::uint16_t height,
                LvglInput *input = nullptr,
                std::uint16_t bufferRows = 16U);
    void tick(std::uint32_t elapsedMs);
    void taskHandler();

#if CLIGHT_LVGL_PORT_AVAILABLE
    lv_display_t *display() const { return display_; }
#endif

private:
#if CLIGHT_LVGL_PORT_AVAILABLE
    lv_display_t *display_ = nullptr;
    LvglDisplay *driver_ = nullptr;
#endif
};

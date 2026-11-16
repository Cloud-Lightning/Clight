#pragma once

#include "Common.hpp"

#include <cstdint>

#if __has_include("lvgl.h")
#include "lvgl.h"
#define CLIGHT_LVGL_INPUT_AVAILABLE 1
#elif __has_include("lvgl/lvgl.h")
#include "lvgl/lvgl.h"
#define CLIGHT_LVGL_INPUT_AVAILABLE 1
#else
#define CLIGHT_LVGL_INPUT_AVAILABLE 0
#endif

enum class LvglButtonEvent : std::uint8_t {
    None,
    Next,
    Prev,
    Enter,
    Back,
    QuickNext,
    SystemMenu,
};

class LvglInput {
public:
    using EventCallback = LvglButtonEvent (*)();

    Status init(EventCallback callback);
    LvglButtonEvent popEvent();

#if CLIGHT_LVGL_INPUT_AVAILABLE
    lv_indev_t *device() const { return indev_; }
    static void readCallback(lv_indev_t *indev, lv_indev_data_t *data);
#endif

private:
    EventCallback callback_ = nullptr;
#if CLIGHT_LVGL_INPUT_AVAILABLE
    lv_indev_t *indev_ = nullptr;
#endif
};

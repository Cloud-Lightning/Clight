#pragma once

#include "Common.hpp"

#if __has_include("lvgl.h")
#include "lvgl.h"
#define CLIGHT_LVGL_THEME_AVAILABLE 1
#elif __has_include("lvgl/lvgl.h")
#include "lvgl/lvgl.h"
#define CLIGHT_LVGL_THEME_AVAILABLE 1
#else
#define CLIGHT_LVGL_THEME_AVAILABLE 0
#endif

class LvglTheme {
public:
    Status initDark();
};

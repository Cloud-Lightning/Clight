#include "LvglTheme.hpp"

Status LvglTheme::initDark()
{
#if CLIGHT_LVGL_THEME_AVAILABLE
    // This app uses explicit object styling. Skip default theme init because
    // LVGL's default theme currently faults on this target/configuration.
    return Status::Ok;
#else
    return Status::Unsupported;
#endif
}

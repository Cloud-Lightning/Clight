#include "LvglPort.hpp"

#if CLIGHT_LVGL_PORT_AVAILABLE
#include <cstdlib>
#include <cstring>

namespace {
constexpr std::size_t kBytesPerPixel = 2U;
}
#endif

Status LvglPort::init(LvglDisplay &display,
                      std::uint16_t width,
                      std::uint16_t height,
                      LvglInput *input,
                      std::uint16_t bufferRows)
{
#if CLIGHT_LVGL_PORT_AVAILABLE
    if ((width == 0U) || (height == 0U) || (bufferRows == 0U)) {
        return Status::Param;
    }
    lv_init();
    driver_ = &display;
    const auto initStatus = driver_->init();
    if (initStatus != Status::Ok) {
        return initStatus;
    }

    display_ = lv_display_create(width, height);
    if (display_ == nullptr) {
        return Status::Error;
    }
    driver_->bind(display_);

    const std::uint16_t rows = (bufferRows > height) ? height : bufferRows;
    const std::size_t bufferSize = static_cast<std::size_t>(width) * rows * kBytesPerPixel;
    void *buf1 = std::malloc(bufferSize);
    void *buf2 = std::malloc(bufferSize);
    if ((buf1 == nullptr) || (buf2 == nullptr)) {
        std::free(buf1);
        std::free(buf2);
        return Status::Error;
    }
    std::memset(buf1, 0, bufferSize);
    std::memset(buf2, 0, bufferSize);
    lv_display_set_buffers(display_, buf1, buf2, bufferSize, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_color_format(display_, LV_COLOR_FORMAT_RGB565);
    lv_display_set_default(display_);
    if ((input != nullptr) && (input->device() != nullptr)) {
        lv_indev_set_display(input->device(), display_);
    }
    return Status::Ok;
#else
    (void)display;
    (void)width;
    (void)height;
    (void)input;
    (void)bufferRows;
    return Status::Unsupported;
#endif
}

void LvglPort::tick(std::uint32_t elapsedMs)
{
#if CLIGHT_LVGL_PORT_AVAILABLE
    lv_tick_inc(elapsedMs);
#else
    (void)elapsedMs;
#endif
}

void LvglPort::taskHandler()
{
#if CLIGHT_LVGL_PORT_AVAILABLE
    lv_timer_handler();
#endif
}

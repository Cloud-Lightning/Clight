#pragma once

#include "bsp_gpio.h"

namespace bsp {

class Gpio {
public:
    explicit Gpio(bsp_gpio_pin_t pin) : pin_(pin) {}

    int InitInput() const { return bsp_gpio_init(pin_, BSP_GPIO_MODE_INPUT, BSP_GPIO_PULL_NONE, BSP_GPIO_OUTPUT_PUSH_PULL); }
    int InitOutput() const { return bsp_gpio_init(pin_, BSP_GPIO_MODE_OUTPUT, BSP_GPIO_PULL_NONE, BSP_GPIO_OUTPUT_PUSH_PULL); }
    int InitInterrupt(bsp_gpio_mode_t mode) const { return bsp_gpio_init(pin_, mode, BSP_GPIO_PULL_NONE, BSP_GPIO_OUTPUT_PUSH_PULL); }
    void Write(bool high) const { bsp_gpio_write(pin_, high ? BSP_LEVEL_HIGH : BSP_LEVEL_LOW); }
    bool Read() const { return bsp_gpio_read(pin_) == BSP_LEVEL_HIGH; }
    void Toggle() const { bsp_gpio_toggle(pin_); }
    int RegisterCallback(bsp_gpio_irq_callback_t callback, void *arg) const { return bsp_gpio_register_callback(pin_, callback, arg); }

private:
    bsp_gpio_pin_t pin_;
};

} // namespace bsp

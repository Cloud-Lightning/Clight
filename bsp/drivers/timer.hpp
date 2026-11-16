#pragma once

#include "bsp_tim.h"

namespace bsp {

class Timer {
public:
    explicit Timer(bsp_tim_instance_t instance) : instance_(instance) {}

    int Init(bsp_tim_mode_t mode, uint32_t period_ticks) const
    {
        return bsp_tim_init(instance_, mode, period_ticks);
    }

    int Start() const { return bsp_tim_start(instance_); }
    int Stop() const { return bsp_tim_stop(instance_); }

    int OnEvent(bsp_tim_event_callback_t callback, void *arg) const
    {
        return bsp_tim_register_event_callback(instance_, callback, arg);
    }

private:
    bsp_tim_instance_t instance_;
};

} // namespace bsp

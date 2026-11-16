#pragma once

#include "bsp_adc16.h"

namespace bsp {

class Adc {
public:
    explicit Adc(bsp_adc16_instance_t instance) : instance_(instance) {}

    int Init() const { return bsp_adc16_init(instance_); }

    int RouteInjectedTrigger(const bsp_adc16_trigger_route_t &route) const
    {
        return bsp_adc16_set_preemption_trigger_route(instance_, &route);
    }

    int ConfigureInjected(uint8_t trigger_channel,
                          const uint8_t *channels,
                          uint8_t count,
                          bool hardware_trigger) const
    {
        return bsp_adc16_configure_preemption(instance_,
                                             trigger_channel,
                                             channels,
                                             count,
                                             hardware_trigger ? BSP_ENABLE : BSP_DISABLE);
    }

    int StartInjected() const { return bsp_adc16_start_preemption(instance_); }

    int ReadInjected(uint8_t rank, uint16_t &value) const
    {
        return bsp_adc16_read_preemption(instance_, rank, &value);
    }

    int ReadInjected3(uint16_t &value0, uint16_t &value1, uint16_t &value2) const
    {
        return bsp_adc16_read_preemption3(instance_, &value0, &value1, &value2);
    }

    int OnInjected(bsp_adc16_preemption_callback_t callback, void *arg) const
    {
        return bsp_adc16_register_preemption_callback(instance_, callback, arg);
    }

private:
    bsp_adc16_instance_t instance_;
};

} // namespace bsp

#pragma once

#include "bsp_pwm.h"

namespace bsp {

class Pwm {
public:
    explicit Pwm(bsp_pwm_instance_t instance) : instance_(instance) {}

    int Init(uint32_t frequency_hz, bsp_pwm_align_t align = BSP_PWM_ALIGN_CENTER) const
    {
        return bsp_pwm_init(instance_, frequency_hz, align);
    }

    int SetDuty(uint8_t channel, float percent) const
    {
        return bsp_pwm_set_duty(instance_, channel, percent);
    }

    int SetDuty3Phase(float a_percent, float b_percent, float c_percent) const
    {
        return bsp_pwm_set_duty3(instance_, a_percent, b_percent, c_percent);
    }

    int SetCompareTrigger(uint8_t compare_index, uint32_t ticks) const
    {
        return bsp_pwm_set_compare_ticks(instance_, compare_index, ticks);
    }

    int StartComplementary() const
    {
        return bsp_pwm_enable_complementary_outputs(instance_, BSP_ENABLE);
    }

    int StopComplementary() const
    {
        return bsp_pwm_enable_complementary_outputs(instance_, BSP_DISABLE);
    }

    int Start() const { return bsp_pwm_start(instance_); }
    int Stop() const { return bsp_pwm_stop(instance_); }
    int ForceOff() const { return bsp_pwm_force_off(instance_); }

    bool IsRunning() const
    {
        bsp_state_t state = BSP_DISABLE;
        return (bsp_pwm_is_running(instance_, &state) == BSP_OK) && (state == BSP_ENABLE);
    }

private:
    bsp_pwm_instance_t instance_;
};

} // namespace bsp

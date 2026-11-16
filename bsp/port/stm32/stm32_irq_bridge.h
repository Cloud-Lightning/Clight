/**
 * @file stm32_irq_bridge.h
 * @brief Explicit CubeMX/HAL IRQ callback bridge for the STM32 Clight port.
 *
 * Product-owned CubeMX interrupt files should call these bridge functions from
 * USER CODE blocks when CubeMX owns the IRQ handlers. This avoids relying on
 * weak HAL callback symbols being selected by the linker.
 */

#ifndef CLIGHT_BSP_PORT_STM32_IRQ_BRIDGE_H
#define CLIGHT_BSP_PORT_STM32_IRQ_BRIDGE_H

#include "adc.h"
#include "tim.h"

#ifdef __cplusplus
extern "C" {
#endif

void bsp_stm32_tim_period_elapsed_bridge(TIM_HandleTypeDef *htim);
void bsp_stm32_adc_regular_conversion_bridge(ADC_HandleTypeDef *hadc);
void bsp_stm32_adc_injected_conversion_bridge(ADC_HandleTypeDef *hadc);

/* Backward-compatible alias for existing projects. */
void bsp_stm32_tim_handle_period_elapsed(TIM_HandleTypeDef *htim);
void bsp_stm32_adc16_handle_regular_callback(ADC_HandleTypeDef *hadc);
void bsp_stm32_adc16_handle_injected_callback(ADC_HandleTypeDef *hadc);

#ifdef __cplusplus
}
#endif

#endif /* CLIGHT_BSP_PORT_STM32_IRQ_BRIDGE_H */

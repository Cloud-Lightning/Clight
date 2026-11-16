#pragma once

#include <cstdint>

enum class Stm32SupportFeature : std::uint8_t {
    CubeMxDma,
};

enum class Stm32SupportSeverity : std::uint8_t {
    Info,
    Warning,
    Error,
};

using Stm32SupportLogCallback = void (*)(Stm32SupportSeverity severity,
                                         Stm32SupportFeature feature,
                                         const char *message,
                                         void *arg);

void stm32_support_set_log_callback(Stm32SupportLogCallback callback, void *arg);
bool stm32_support_has_feature(Stm32SupportFeature feature);
bool stm32_cubemx_dma_ensure_initialized();

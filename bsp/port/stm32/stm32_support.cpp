#include "stm32_support.hpp"

#if defined(CLIGHT_STM32_SUPPORT_PRINTF)
#include <cstdio>
#endif

#if __has_include("dma.h")
#define CLIGHT_STM32_HAS_CUBEMX_DMA 1
extern "C" {
#include "dma.h"
}
#else
#define CLIGHT_STM32_HAS_CUBEMX_DMA 0
#endif

#if defined(CLIGHT_STM32_REQUIRE_CUBEMX_DMA) && !CLIGHT_STM32_HAS_CUBEMX_DMA
#error "Clight STM32 DMA support requires CubeMX dma.h. Enable DMA in the .ioc file, regenerate CubeMX code, and add dma.c/HAL DMA sources to the build."
#endif

namespace {
Stm32SupportLogCallback s_log_callback = nullptr;
void *s_log_arg = nullptr;

const char *severity_name(Stm32SupportSeverity severity)
{
    switch (severity) {
    case Stm32SupportSeverity::Info:
        return "info";
    case Stm32SupportSeverity::Warning:
        return "warning";
    case Stm32SupportSeverity::Error:
    default:
        return "error";
    }
}

const char *feature_name(Stm32SupportFeature feature)
{
    switch (feature) {
    case Stm32SupportFeature::CubeMxDma:
    default:
        return "CubeMX DMA";
    }
}

void report(Stm32SupportSeverity severity, Stm32SupportFeature feature, const char *message)
{
    if (s_log_callback != nullptr) {
        s_log_callback(severity, feature, message, s_log_arg);
    }
#if defined(CLIGHT_STM32_SUPPORT_PRINTF)
    std::printf("[clight][stm32][%s] %s: %s\n", severity_name(severity), feature_name(feature), message);
#else
    (void) severity_name;
    (void) feature_name;
#endif
}
} // namespace

void stm32_support_set_log_callback(Stm32SupportLogCallback callback, void *arg)
{
    s_log_callback = callback;
    s_log_arg = arg;
}

bool stm32_support_has_feature(Stm32SupportFeature feature)
{
    switch (feature) {
    case Stm32SupportFeature::CubeMxDma:
        return CLIGHT_STM32_HAS_CUBEMX_DMA != 0;
    default:
        return false;
    }
}

bool stm32_cubemx_dma_ensure_initialized()
{
    static bool initialized = false;
    static bool reported_missing = false;

    if (initialized) {
        return true;
    }

#if CLIGHT_STM32_HAS_CUBEMX_DMA
    MX_DMA_Init();
    initialized = true;
    return true;
#else
    if (!reported_missing) {
        report(Stm32SupportSeverity::Warning,
               Stm32SupportFeature::CubeMxDma,
               "CubeMX DMA support is not generated; enable DMA in the .ioc file and regenerate when DMA transfer mode is required.");
        reported_missing = true;
    }
    return false;
#endif
}

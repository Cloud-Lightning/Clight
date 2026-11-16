include_guard(GLOBAL)

function(clight_add_stm32_library target)
    if(NOT CL_ROOT)
        set(CL_ROOT "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." CACHE PATH "Clight root")
    endif()
    if(NOT CL_API_CONFIG)
        set(CL_API_CONFIG "${CL_ROOT}/config/clight/stm32.yaml" CACHE FILEPATH "Clight API config")
    endif()
    if(NOT CL_API_OUT_ROOT)
        set(CL_API_OUT_ROOT "${CMAKE_BINARY_DIR}/clight_api" CACHE PATH
            "Root for Clight generated API headers/manifest. Defaults to this build tree so that several projects can share one Clight checkout without overwriting each other's generated headers.")
    endif()
    if(NOT CL_STM32_CHIP_CONFIG_DIR)
        set(CL_STM32_CHIP_CONFIG_DIR "${CL_ROOT}/bsp/chip/stm32" CACHE PATH "STM32 board_config.h directory")
    endif()

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        set(CL_PYTHON "${Python3_EXECUTABLE}")
    elseif(PYTHON)
        set(CL_PYTHON "${PYTHON}")
    else()
        set(CL_PYTHON python)
    endif()

    execute_process(
        COMMAND "${CL_PYTHON}" "${CL_ROOT}/tools/clight_codegen/generate_cpp_api.py"
                --config "${CL_API_CONFIG}"
                --out-root "${CL_API_OUT_ROOT}"
        RESULT_VARIABLE CL_CODEGEN_RESULT
    )
    if(NOT CL_CODEGEN_RESULT EQUAL 0)
        message(FATAL_ERROR "Failed to generate Clight C++ API headers")
    endif()

    set(CL_STM32_SOURCES
        "${CL_ROOT}/bsp/port/stm32/bsp_gpio_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_spi_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_tim_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_pwm_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_adc16_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_fdcan_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_ewdg_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_reset_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_flash_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_time_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/bsp_usb_cdc_stm32.cpp"
        "${CL_ROOT}/bsp/port/stm32/stm32_support.cpp"
    )

    add_library(${target} STATIC ${CL_STM32_SOURCES})
    set(CL_STM32_INCLUDE_DIRS
        "${CL_ROOT}"
        "${CL_ROOT}/bsp/interface"
        # Two spellings are in use by application code, so expose both roots:
        #   #include "bsp/api/Gpio.hpp"   -> needs ${CL_API_OUT_ROOT}
        #   #include "Gpio.hpp"           -> needs ${CL_API_OUT_ROOT}/bsp/api
        # Both must point at the OUT ROOT of this build tree, never at the
        # framework checkout, so that N projects can share one Clight clone.
        "${CL_API_OUT_ROOT}"
        "${CL_API_OUT_ROOT}/bsp/api"
        "${CL_STM32_CHIP_CONFIG_DIR}"
        "${CMAKE_SOURCE_DIR}/Core/Inc"
        "${CMAKE_SOURCE_DIR}/Drivers/STM32G4xx_HAL_Driver/Inc"
        "${CMAKE_SOURCE_DIR}/Drivers/STM32G4xx_HAL_Driver/Inc/Legacy"
        "${CMAKE_SOURCE_DIR}/Drivers/CMSIS/Device/ST/STM32G4xx/Include"
        "${CMAKE_SOURCE_DIR}/Drivers/CMSIS/Include"
    )
    set(CL_STM32_SYSTEM_INCLUDE_DIRS)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Core/Src/tinyusb")
        list(APPEND CL_STM32_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/Core/Src/tinyusb")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/Middlewares/Third_Party/tinyusb/src")
        list(APPEND CL_STM32_SYSTEM_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/Middlewares/Third_Party/tinyusb/src")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/USB_Device/App")
        list(APPEND CL_STM32_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/USB_Device/App")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/USB_Device/Target")
        list(APPEND CL_STM32_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/USB_Device/Target")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/Middlewares/ST/STM32_USB_Device_Library/Core/Inc")
        list(APPEND CL_STM32_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/Middlewares/ST/STM32_USB_Device_Library/Core/Inc")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/Middlewares/ST/STM32_USB_Device_Library/Class/CDC/Inc")
        list(APPEND CL_STM32_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/Middlewares/ST/STM32_USB_Device_Library/Class/CDC/Inc")
    endif()
    target_include_directories(${target} PUBLIC ${CL_STM32_INCLUDE_DIRS})
    if(CL_STM32_SYSTEM_INCLUDE_DIRS)
        target_include_directories(${target} SYSTEM PUBLIC ${CL_STM32_SYSTEM_INCLUDE_DIRS})
    endif()
    target_compile_features(${target} PUBLIC cxx_std_20)
    target_compile_definitions(${target} PUBLIC CLIGHT_STM32=1)

    # USB CDC is opt-in per project: bsp_usb_cdc_stm32.cpp needs the CubeMX
    # "usb.h" plus the TinyUSB middleware, which only exist in projects where
    # the TinyUSB port was applied. Detect it here instead of asking every board
    # to declare it, so adding/removing USB never breaks the other boards.
    if(EXISTS "${CMAKE_SOURCE_DIR}/Core/Inc/usb.h"
       AND EXISTS "${CMAKE_SOURCE_DIR}/Middlewares/Third_Party/tinyusb/src")
        target_compile_definitions(${target} PUBLIC BSP_USB_CDC_ENABLED=1)
        message(STATUS "Clight: TinyUSB detected -> USB CDC port enabled")
    else()
        message(STATUS "Clight: no TinyUSB in this project -> USB CDC compiled as stubs")
    endif()

    if(TARGET stm32cubemx)
        target_link_libraries(${target} PUBLIC stm32cubemx)
    endif()
endfunction()

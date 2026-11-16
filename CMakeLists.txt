set(CL_ROOT ${CMAKE_CURRENT_LIST_DIR})

# -----------------------------------------------------------------------------
# Board selection -- "one framework, N boards"
# -----------------------------------------------------------------------------
# A project declares WHICH board it is, in its own top-level CMakeLists.txt:
#
#     set(CL_BOARD "esp32c3_clight_gateway" CACHE STRING "Clight board")
#
# Everything board-specific is then derived from that single name, exactly the
# way the STM32 side derives its board from CL_STM32_CHIP_CONFIG_DIR:
#
#   config/clight/boards/<board>.yaml                    -> C++ API list to generate
#   config/clight/boards/<board>.cmake   (optional)      -> which ports/services/modules to build
#   bsp/chip/esp32/boards/<board>/board_config.h (optional) -> this board's pin map
#
# Every one of them falls back to the generic esp32 defaults, so a project that
# declares nothing keeps building as before and adding a board never breaks the
# other boards.
if(NOT CL_BOARD)
    set(CL_BOARD "esp32_generic")
endif()

if(NOT CL_API_OUT_ROOT)
    set(CL_API_OUT_ROOT "${CMAKE_BINARY_DIR}/clight_api"
        CACHE PATH "Root for Clight generated API headers/manifest. Defaults to this build tree so that several projects can share one Clight checkout without overwriting each other's generated headers.")
endif()
if(NOT CL_API_INCLUDE_DIR)
    set(CL_API_INCLUDE_DIR ${CL_API_OUT_ROOT}/bsp/api)
endif()

if(NOT CL_API_CONFIG)
    if(EXISTS "${CL_ROOT}/config/clight/boards/${CL_BOARD}.yaml")
        set(CL_API_CONFIG "${CL_ROOT}/config/clight/boards/${CL_BOARD}.yaml")
    else()
        set(CL_API_CONFIG "${CL_ROOT}/config/clight/esp32.yaml")
    endif()
endif()

if(NOT CL_ESP32_CHIP_CONFIG_DIR)
    if(EXISTS "${CL_ROOT}/bsp/chip/esp32/boards/${CL_BOARD}/board_config.h")
        set(CL_ESP32_CHIP_CONFIG_DIR "${CL_ROOT}/bsp/chip/esp32/boards/${CL_BOARD}")
    else()
        set(CL_ESP32_CHIP_CONFIG_DIR "${CL_ROOT}/bsp/chip/esp32")
    endif()
endif()

# Optional board profile. Unset lists mean "everything", so only boards that
# genuinely need a subset have to write one.
set(CL_BOARD_PORTS)
set(CL_BOARD_SERVICES)
set(CL_BOARD_MODULES)
if(EXISTS "${CL_ROOT}/config/clight/boards/${CL_BOARD}.cmake")
    include("${CL_ROOT}/config/clight/boards/${CL_BOARD}.cmake")
endif()

set(CL_ESP_CHIP_PROFILE esp32)
set(CL_MODULE_ROOT ${CL_ROOT}/modules)
set(CL_SERVICE_ROOT ${CL_ROOT}/services/esp32)
set(CL_TINYUSB_VENDOR_ROOT ${CL_ROOT}/vendor/tinyusb)
message(STATUS "Clight: board='${CL_BOARD}' api_config='${CL_API_CONFIG}'")

set(ESP32_ENABLE_TINYUSB_DEVICE OFF CACHE BOOL "Enable Clight TinyUSB device classes on ESP32")
set(ESP32_ENABLE_TINYUSB_HOST OFF CACHE BOOL "Enable Clight TinyUSB host classes on ESP32")

set(CL_ESP32_REQUIRES
    driver
    app_update
    esp_adc
    esp_app_format
    esp_event
    esp_http_server
    esp_netif
    esp_partition
    esp_psram
    esp_system
    esp_timer
    esp_wifi
    lvgl
    nvs_flash
    bt
)

set(CL_ESP32_OPTIONAL_DRIVER_REQUIRES
    esp_driver_ana_cmpr
    esp_driver_cam
    esp_driver_dac
    esp_driver_gpio
    esp_driver_gptimer
    esp_driver_i2c
    esp_driver_i2s
    esp_driver_jpeg
    esp_driver_ledc
    esp_driver_mcpwm
    esp_driver_parlio
    esp_driver_pcnt
    esp_driver_ppa
    esp_driver_rmt
    esp_driver_sdio
    esp_driver_sdm
    esp_driver_sdmmc
    esp_driver_sdspi
    esp_driver_spi
    esp_driver_touch_sens
    esp_driver_tsens
    esp_driver_twai
    esp_driver_uart
    esp_driver_usb_serial_jtag
    esp_lcd
)

foreach(CL_ESP32_OPTIONAL_REQUIRE ${CL_ESP32_OPTIONAL_DRIVER_REQUIRES})
    if(EXISTS "$ENV{IDF_PATH}/components/${CL_ESP32_OPTIONAL_REQUIRE}/CMakeLists.txt")
        list(APPEND CL_ESP32_REQUIRES ${CL_ESP32_OPTIONAL_REQUIRE})
    endif()
endforeach()

if(ESP32_ENABLE_TINYUSB_HOST)
    list(APPEND CL_ESP32_REQUIRES usb)
endif()

file(GLOB CL_MODULE_DIR_CANDIDATES ${CL_MODULE_ROOT}/*)
set(CL_MODULE_INCLUDE_DIRS)
foreach(CL_MODULE_DIR ${CL_MODULE_DIR_CANDIDATES})
    if(IS_DIRECTORY ${CL_MODULE_DIR})
        list(APPEND CL_MODULE_INCLUDE_DIRS ${CL_MODULE_DIR})
    endif()
endforeach()

# ESP-IDF also parses this file in `cmake -P` script mode (the component
# requirements-expansion pass). That pass has no CMake cache, so it cannot see
# the board the project declared and would generate the wrong headers and then
# delete the right ones. Generating is a configure-time side effect, so skip it
# in script mode: only the real configure pass owns the API output directory.
if(CMAKE_SCRIPT_MODE_FILE)
    set(CL_CODEGEN_RESULT 0)
else()
    execute_process(
        COMMAND ${PYTHON} ${CL_ROOT}/tools/clight_codegen/generate_cpp_api.py
                --config ${CL_API_CONFIG}
                --out-root ${CL_API_OUT_ROOT}
        RESULT_VARIABLE CL_CODEGEN_RESULT
    )
endif()

if(NOT CL_CODEGEN_RESULT EQUAL 0)
    message(FATAL_ERROR "Failed to generate ESP32 C++ API headers")
endif()
set(CL_ESP32_TINYUSB_SOURCES)
if(ESP32_ENABLE_TINYUSB_DEVICE)
    if(NOT EXISTS ${CL_TINYUSB_VENDOR_ROOT}/src/tusb.c)
        message(FATAL_ERROR "missing TinyUSB vendor source: ${CL_TINYUSB_VENDOR_ROOT}")
    endif()
    list(APPEND CL_ESP32_TINYUSB_SOURCES
        "${CL_ROOT}/bsp/port/esp32/bsp_tinyusb_esp32.c"
        "${CL_MODULE_ROOT}/TinyUsbDevice/TinyUsbDeviceCore.cpp"
        "${CL_MODULE_ROOT}/TinyUsbDevice/TinyUsbCdc.cpp"
        "${CL_MODULE_ROOT}/TinyUsbDevice/TinyUsbMscDevice.cpp"
        "${CL_MODULE_ROOT}/TinyUsbDevice/TinyUsbHidDevice.cpp"
        "${CL_MODULE_ROOT}/TinyUsbDevice/TinyUsbVendorDevice.cpp"
        "${CL_MODULE_ROOT}/TinyUsbDevice/usb_descriptors.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/tusb.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/common/tusb_fifo.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/device/usbd.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/class/cdc/cdc_device.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/class/msc/msc_device.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/class/hid/hid_device.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/class/vendor/vendor_device.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/portable/synopsys/dwc2/dcd_dwc2.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/portable/synopsys/dwc2/dwc2_common.c"
    )
endif()

if(ESP32_ENABLE_TINYUSB_HOST)
    if(NOT ESP32_ENABLE_TINYUSB_DEVICE)
        list(APPEND CL_ESP32_TINYUSB_SOURCES
            "${CL_ROOT}/bsp/port/esp32/bsp_tinyusb_esp32.c"
            "${CL_TINYUSB_VENDOR_ROOT}/src/tusb.c"
            "${CL_TINYUSB_VENDOR_ROOT}/src/common/tusb_fifo.c"
            "${CL_TINYUSB_VENDOR_ROOT}/src/portable/synopsys/dwc2/dwc2_common.c"
        )
    endif()
    list(APPEND CL_ESP32_TINYUSB_SOURCES
        "${CL_MODULE_ROOT}/TinyUsbHost/TinyUsbHost.cpp"
        "${CL_TINYUSB_VENDOR_ROOT}/src/host/usbh.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/class/msc/msc_host.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/class/hid/hid_host.c"
        "${CL_TINYUSB_VENDOR_ROOT}/src/portable/synopsys/dwc2/hcd_dwc2.c"
    )
endif()

# -----------------------------------------------------------------------------
# Source lists -- narrowed by the board profile when it names one
# -----------------------------------------------------------------------------
# Default is "everything", so a board that needs the whole framework writes no
# profile at all. A board that only has, say, gpio + uart + rmt + wifi lists
# exactly those, and the rest is simply not compiled -- which is what keeps a
# small chip like the ESP32-C3 from being dragged down by modules whose C++ API
# headers were never generated for it (config/clight/boards/<board>.yaml).
file(GLOB CL_ESP32_ALL_PORT_SOURCES "${CL_ROOT}/bsp/port/esp32/bsp_*_esp32.cpp")
if(CL_BOARD_PORTS)
    set(CL_ESP32_PORT_SOURCES)
    foreach(CL_P ${CL_BOARD_PORTS})
        list(APPEND CL_ESP32_PORT_SOURCES "${CL_ROOT}/bsp/port/esp32/bsp_${CL_P}_esp32.cpp")
    endforeach()
else()
    set(CL_ESP32_PORT_SOURCES ${CL_ESP32_ALL_PORT_SOURCES})
endif()

file(GLOB CL_ESP32_ALL_SERVICE_SOURCES "${CL_SERVICE_ROOT}/*.cpp")
if(CL_BOARD_SERVICES)
    set(CL_ESP32_SERVICE_SOURCES)
    foreach(CL_S ${CL_BOARD_SERVICES})
        list(APPEND CL_ESP32_SERVICE_SOURCES "${CL_SERVICE_ROOT}/${CL_S}.cpp")
    endforeach()
else()
    set(CL_ESP32_SERVICE_SOURCES ${CL_ESP32_ALL_SERVICE_SOURCES})
endif()

# Modules every ESP32 board gets unless its profile narrows the list. This is
# deliberately an explicit list rather than a glob of modules/*: a module that
# has never been registered for these boards must not silently start compiling
# for them just because its .cpp appeared on disk. TinyUSB sources are added
# conditionally further up, never here.
set(CL_ESP32_DEFAULT_MODULES
    Bmi088 Mpu6050 Ssd1306 St7789 Ec11 Mfrc522 Ws2812 SdCard
    LvglDisplay St7735 UdpSocket)

set(CL_ESP32_MODULE_SOURCES)
foreach(CL_M ${CL_ESP32_DEFAULT_MODULES})
    file(GLOB CL_M_SOURCES "${CL_MODULE_ROOT}/${CL_M}/*.cpp")
    list(APPEND CL_ESP32_MODULE_SOURCES ${CL_M_SOURCES})
endforeach()
if(CL_BOARD_MODULES)
    set(CL_ESP32_MODULE_SOURCES)
    foreach(CL_M ${CL_BOARD_MODULES})
        file(GLOB CL_M_SOURCES "${CL_MODULE_ROOT}/${CL_M}/*.cpp")
        list(APPEND CL_ESP32_MODULE_SOURCES ${CL_M_SOURCES})
    endforeach()
endif()

idf_component_register(
    SRCS
        ${CL_ESP32_PORT_SOURCES}
        ${CL_ESP32_SERVICE_SOURCES}
        ${CL_ESP32_TINYUSB_SOURCES}
        ${CL_ESP32_MODULE_SOURCES}
    INCLUDE_DIRS
        # Application code uses both spellings, so expose both roots. Both point
        # at THIS build tree (CL_API_OUT_ROOT), never at the framework checkout,
        # so several projects can share one Clight clone.
        "${CL_API_OUT_ROOT}"
        "${CL_API_INCLUDE_DIR}"
        "${CL_ROOT}"
        "${CL_ROOT}/bsp/interface"
        "${CL_ESP32_CHIP_CONFIG_DIR}"
        "${CL_SERVICE_ROOT}"
        ${CL_MODULE_INCLUDE_DIRS}
    REQUIRES
        ${CL_ESP32_REQUIRES}
)

if(ESP32_ENABLE_TINYUSB_DEVICE OR ESP32_ENABLE_TINYUSB_HOST)
    target_include_directories(${COMPONENT_LIB} PRIVATE
        "${CL_TINYUSB_VENDOR_ROOT}/src"
        "${CL_TINYUSB_VENDOR_ROOT}/src/portable/synopsys/dwc2"
    )
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        CFG_TUSB_MCU=OPT_MCU_ESP32S3
        BOARD_TUD_RHPORT=0
        BOARD_TUD_MAX_SPEED=OPT_MODE_FULL_SPEED
    )
endif()

if(ESP32_ENABLE_TINYUSB_HOST)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        CFG_TUH_ENABLED=1
        BOARD_TUH_RHPORT=0
        BOARD_TUH_MAX_SPEED=OPT_MODE_FULL_SPEED
        CLIGHT_TINYUSB_HOST_ENABLE=1
    )
    if(NOT ESP32_ENABLE_TINYUSB_DEVICE)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE CFG_TUD_ENABLED=0)
    endif()
endif()

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++20 -fno-exceptions -fno-rtti)

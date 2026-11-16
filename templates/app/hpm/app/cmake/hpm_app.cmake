cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED CLIGHT_HPM_ROOT)
    set(CLIGHT_HPM_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
endif()
if(NOT DEFINED CLIGHT_HPM_PROJECT_ROOT)
    set(CLIGHT_HPM_PROJECT_ROOT "${CLIGHT_HPM_ROOT}/..")
endif()
if(NOT DEFINED CLIGHT_HPM_APP_ROOT)
    set(CLIGHT_HPM_APP_ROOT "${CLIGHT_HPM_PROJECT_ROOT}/app")
endif()
if(NOT DEFINED CLIGHT_HPM_BOARD_ROOT)
    set(CLIGHT_HPM_BOARD_ROOT "${CLIGHT_HPM_APP_ROOT}/boards")
endif()
if(NOT DEFINED BOARD_TYPE)
    set(BOARD_TYPE "hpm5e31_lqfp")
endif()

message(STATUS "Building Clight HPM app")
message(STATUS "BOARD_TYPE: ${BOARD_TYPE}")
message(STATUS "HPM_BUILD_TYPE: ${HPM_BUILD_TYPE}")

if(NOT CLIGHT_HPM_PROJECT_ALREADY_CONFIGURED)
    set(BOARD_SEARCH_PATH "${CLIGHT_HPM_BOARD_ROOT}")
    find_package(hpm-sdk REQUIRED HINTS $ENV{HPM_SDK_BASE})
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    project(${PROJECT_NAME})
endif()

set(CLIGHT_ROOT "${CLIGHT_HPM_ROOT}")
set(APP_ROOT "${CLIGHT_HPM_APP_ROOT}")
if(NOT CLIGHT_API_OUT_ROOT)
    set(CLIGHT_API_OUT_ROOT "${CMAKE_BINARY_DIR}/clight_api"
        CACHE PATH "Root for Clight generated API headers/manifest. Defaults to this build tree so that several projects can share one Clight checkout without overwriting each other's generated headers.")
endif()
set(BSP_IF_DIR "${CLIGHT_ROOT}/bsp/interface")
set(BSP_CONFIG_DIR "${CLIGHT_ROOT}/bsp/chip/hpm")
set(BSP_PORT_DIR "${CLIGHT_ROOT}/bsp/port/hpm")
set(MODULE_ROOT "${CLIGHT_ROOT}/modules")
set(CLIGHT_CODEGEN_DIR "${CLIGHT_ROOT}/tools/clight_codegen")
set(CLIGHT_CONFIG "${CLIGHT_ROOT}/config/clight/hpm.yaml")
set(CLIGHT_API_INCLUDE_DIR "${CLIGHT_API_OUT_ROOT}/bsp/api")
set(CLIGHT_API_HEADER "${CLIGHT_API_INCLUDE_DIR}/Common.hpp")
set(CLIGHT_MANIFEST "${CLIGHT_API_OUT_ROOT}/manifest/hpm.json")
set(BOARD_DIR "${CLIGHT_HPM_BOARD_ROOT}/${BOARD_TYPE}")

if(NOT EXISTS "${BOARD_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Missing HPM board package: ${BOARD_DIR}")
endif()
if(NOT EXISTS "${APP_ROOT}/src/main.cpp")
    message(FATAL_ERROR "Missing HPM platform entry: ${APP_ROOT}/src/main.cpp")
endif()
if(NOT EXISTS "${APP_ROOT}/src/AppMain.cpp")
    message(FATAL_ERROR "Missing HPM app entry: ${APP_ROOT}/src/AppMain.cpp")
endif()

file(GLOB MODULE_DIR_CANDIDATES CONFIGURE_DEPENDS "${MODULE_ROOT}/*")
set(MODULE_INCLUDE_DIRS)
foreach(MODULE_DIR ${MODULE_DIR_CANDIDATES})
    if(IS_DIRECTORY "${MODULE_DIR}")
        list(APPEND MODULE_INCLUDE_DIRS "${MODULE_DIR}")
    endif()
endforeach()

add_custom_target(clight_codegen ALL
    COMMAND ${Python3_EXECUTABLE}
            "${CLIGHT_CODEGEN_DIR}/generate_cpp_api.py"
            --config "${CLIGHT_CONFIG}"
            --out-root "${CLIGHT_API_OUT_ROOT}"
    BYPRODUCTS "${CLIGHT_API_HEADER}" "${CLIGHT_MANIFEST}"
    DEPENDS
        "${CLIGHT_CONFIG}"
        "${CLIGHT_CODEGEN_DIR}/generate_cpp_api.py"
    COMMENT "Generating Clight HPM C++ API"
    VERBATIM
)

file(GLOB HPM_BSP_CPP_SOURCES CONFIGURE_DEPENDS "${BSP_PORT_DIR}/bsp_*_hpm.cpp")
list(FILTER HPM_BSP_CPP_SOURCES EXCLUDE REGEX "bsp_tinyusb_hpm\\.cpp$")

set(APP_SOURCES
    "${APP_ROOT}/src/main.cpp"
    "${APP_ROOT}/src/AppMain.cpp"
    ${HPM_BSP_CPP_SOURCES}
    "${BSP_PORT_DIR}/bsp_irq_hpm.c"
)

sdk_app_src(${APP_SOURCES})
add_dependencies(app clight_codegen)

sdk_compile_options("-mext-dsp")
sdk_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-std=gnu++20>")
sdk_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>")
sdk_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>")

sdk_inc("${CLIGHT_HPM_PROJECT_ROOT}")
sdk_inc("${CLIGHT_ROOT}")
sdk_inc("${BSP_IF_DIR}")
sdk_inc("${BSP_CONFIG_DIR}")
# Both spellings: #include "bsp/api/Gpio.hpp" via the out root, and
# #include "Gpio.hpp" via the api dir itself.
sdk_inc("${CLIGHT_API_OUT_ROOT}")
sdk_inc("${CLIGHT_API_INCLUDE_DIR}")
sdk_inc("${APP_ROOT}/src")
sdk_inc("${BOARD_DIR}")
foreach(MODULE_INCLUDE_DIR ${MODULE_INCLUDE_DIRS})
    sdk_inc("${MODULE_INCLUDE_DIR}")
endforeach()

generate_ses_project()

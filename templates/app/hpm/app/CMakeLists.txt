cmake_minimum_required(VERSION 3.20)

set(PROJECT_NAME {{PROJECT_NAME}})
set(APP_NAME {{PROJECT_NAME}})

set(CLIGHT_HPM_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(CLIGHT_HPM_ROOT "${CLIGHT_HPM_PROJECT_ROOT}/{{CLIGHT_DIR}}")
set(CLIGHT_HPM_APP_ROOT "${CMAKE_CURRENT_LIST_DIR}")
set(CLIGHT_HPM_BOARD_ROOT "${CLIGHT_HPM_APP_ROOT}/boards")

if("${HPM_BUILD_TYPE}" STREQUAL "")
    set(HPM_BUILD_TYPE flash_xip)
endif()

if(NOT DEFINED BOARD_TYPE)
    set(BOARD_TYPE "hpm5e31_lqfp")
endif()

if(NOT DEFINED BOARD)
    set(BOARD ${BOARD_TYPE})
endif()
set(BOARD ${BOARD_TYPE} CACHE STRING "Active HPM board name" FORCE)

if(DEFINED CMAKE_BUILD_TYPE)
    string(TOLOWER "${CMAKE_BUILD_TYPE}" CLIGHT_CMAKE_BUILD_TYPE_LOWER)
    if(NOT "${CLIGHT_CMAKE_BUILD_TYPE_LOWER}" MATCHES "^(debug|release)$")
        if(DEFINED HPM_BUILD_TYPE AND NOT "${HPM_BUILD_TYPE}" STREQUAL "")
            message(WARNING
                "Normalize CMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE} to debug; "
                "HPM_BUILD_TYPE=${HPM_BUILD_TYPE} selects the image layout.")
            set(CMAKE_BUILD_TYPE "debug" CACHE STRING "CMake build type" FORCE)
        endif()
    endif()
endif()

set(BOARD_SEARCH_PATH "${CLIGHT_HPM_BOARD_ROOT}")
set(RV_ARCH "rv32imafdc_zicsr_zifencei")
set(RV_ABI "ilp32d")
set(CUSTOM_TARGET_TRIPLET "riscv32-elf")
set(HPM_SDK_LD_NO_NANO_SPECS 1)

find_package(hpm-sdk REQUIRED HINTS $ENV{HPM_SDK_BASE})
find_package(Python3 COMPONENTS Interpreter REQUIRED)

project(${PROJECT_NAME})

set(CLIGHT_HPM_PROJECT_ALREADY_CONFIGURED TRUE)
include("${CLIGHT_HPM_APP_ROOT}/cmake/hpm_app.cmake")

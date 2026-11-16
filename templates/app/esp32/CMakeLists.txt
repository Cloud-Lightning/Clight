# ESP-IDF project entry for a Clight-based application.
cmake_minimum_required(VERSION 3.16)

set(SDKCONFIG_DEFAULTS
    "${CMAKE_CURRENT_LIST_DIR}/app/sdkconfig.defaults"
)

set(EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/{{CLIGHT_DIR}}"
)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project({{PROJECT_NAME}})

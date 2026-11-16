set(APP_ROOT "${CMAKE_CURRENT_LIST_DIR}/../app")

idf_component_register(
    SRCS
        "main.cpp"
        "${APP_ROOT}/AppMain.cpp"
    INCLUDE_DIRS
        "."
        "${APP_ROOT}"
    REQUIRES
        Clight
)

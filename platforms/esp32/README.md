# ESP32 platform notes

ESP-IDF projects should keep their application entry in the project root
`main/` and business logic in the project root `app/`.

Add Clight as an ESP-IDF extra component with:

```cmake
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/Clight")
```

Use project-owned `app/sdkconfig.defaults` for default ESP-IDF config.
ESP32 services live under `Clight/services/esp32`.

Do not add `app_main()` under `Clight/platforms/esp32`.

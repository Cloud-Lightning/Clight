# Clight platform notes

This directory is documentation-only. Real project integration belongs to the
project-owned `app/` directory and root build files.

- HPM: `app/CMakeLists.txt`, `app/cmake/hpm_app.cmake`, `app/boards/<board>`, `app/src/main.cpp`
- ESP-IDF: root `CMakeLists.txt`, root `main/main.cpp`, `app/sdkconfig.defaults`
- STM32: project CubeMX `Core/Drivers` plus a project `app/` adapter

Keep Clight focused on framework code: `bsp`, `modules`, `services`, `vendor`,
`tools`, and `docs`.

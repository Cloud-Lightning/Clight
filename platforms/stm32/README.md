# STM32 platform notes

STM32 CubeMX generated files are project-owned. Keep `Core/`, `Drivers/`,
linker scripts, startup files, and `.ioc` in the STM32 project, not inside
the Clight framework.

Use a project `app/` adapter to call `AppMain()`.

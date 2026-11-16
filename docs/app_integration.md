# Clight App Integration

Clight is embedded as a framework directory. Project business code stays outside
the framework so SDK-generated files and application code can be updated
independently.

## Layout

```text
project/
  Clight/        framework, BSP interfaces, platform ports, modules
  app/           business code owned by the product
  main/          ESP-IDF entry only, when the platform requires it
```

## Entry Rule

Application logic is exposed as:

```cpp
void AppMain();
```

The platform entry file initializes the board or runtime, then calls `AppMain`.
Do not put business code under `Clight/platforms/*/main`; those directories are
template placeholders only.

## Generate The App Layer

From a project root that already contains `Clight/`, run one of:

```powershell
python Clight\tools\clight_app_init.py --platform esp32
python Clight\tools\clight_app_init.py --platform hpm
python Clight\tools\clight_app_init.py --platform stm32
```

The generator copies files from `Clight/templates/app/<platform>` and does not
overwrite existing files unless `--force` is passed. If Clight is not located at
`project/Clight`, pass the project-relative path:

```powershell
python path\to\Clight\tools\clight_app_init.py --platform esp32 --clight-root framework/clight
```

## Platform Mapping

- ESP-IDF: root `CMakeLists.txt` adds `Clight` through `EXTRA_COMPONENT_DIRS`;
  `main/main.cpp` owns the ESP-IDF entry and calls `AppMain()`.
- HPM: `app/CMakeLists.txt` includes project-owned `app/cmake/hpm_app.cmake`;
  `app/src/main.cpp` owns board initialization and calls `AppMain()`.
- STM32: CubeMX generated files stay in the board package; only USER CODE or a
  project-owned adapter should call `ClightAppMain()`, which forwards to
  `AppMain()`.

## STM32 CubeMX Hook

The STM32 template provides a C-callable wrapper:

```c
#include "ClightAppEntry.h"

/* USER CODE BEGIN 2 */
ClightAppMain();
/* USER CODE END 2 */
```

Add `app/AppMain.cpp` and `app/ClightAppEntry.h` to the STM32 build include and
source list. Keep CubeMX generated `Core/` and `Drivers/` in the product
project, not in Clight.

For projects that use Clight `Timer::onEvent()` or `Pwm::onEvent()`, add an
explicit HAL timer bridge in a project-owned CubeMX user-code block. Do this
instead of relying on weak callback symbols, because CubeMX/HAL weak callbacks
and linker garbage collection can otherwise drop the Clight dispatcher:

```c
#include "bsp/port/stm32/stm32_irq_bridge.h"

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  bsp_stm32_tim_period_elapsed_bridge(htim);
}
```

CubeMX IRQ handlers should still call `HAL_TIM_IRQHandler(&htimX)`. The bridge
above is the HAL period callback that fans out to Clight timer callbacks and PWM
reload callbacks.

## Tooling Rule

Scripts or VSCode extensions may create missing `app/AppMain.*` files and thin
platform entry files. They must not overwrite an existing user `main` file unless
the user explicitly approves the migration.

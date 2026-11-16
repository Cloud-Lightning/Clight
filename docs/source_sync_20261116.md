# Local framework source sync — 2026-11-16

This update imports the maintained local framework changes based on commit
`2486b2d501acf15d0a8bb0670cc06c6d909961df`. The original local checkout was left
unchanged. Publication was prepared in a separate checkout; trailing blank
lines were normalized and the README was aligned with the new layout.

## Included changes

- G431/G474 FOC board definitions, manifests and API configuration.
- STM32 BSP updates and project-level CMake integration, including explicit
  timer callback bridging and optional USB CDC support.
- ESP32/HPM port and generator updates, optional ESP32 services, ST7735 and
  other reusable module updates.
- Project-owned `AppMain()` templates and the VS Code helper source.
- Per-build API generation: a shared Clight checkout no longer contains a
  generated API for whichever board happened to build last.

## Migration

1. Keep CubeMX/HPM/ESP-IDF generated product files outside the framework.
2. Generate the selected board's API into `<build>/clight_api`, then include
   that root and `<build>/clight_api/bsp/api`. Do not regenerate wrappers into
   the shared `Clight/bsp/api` source directory.
3. Use `tools/clight_app_init.py` for an application entry template. Existing
   application files are preserved unless `--force` is explicitly passed.
4. STM32 products must wire their HAL callbacks according to
   `docs/app_integration.md`; framework compilation alone cannot validate a
   product's interrupt routing.
5. Configure product-specific wireless settings locally. The generic example
   AP password in `WifiApConfig` is a demonstration default, not a private
   deployed credential or a production security configuration.

## Validation performed for this sync

| Check | Result |
| --- | --- |
| API generation for all seven checked-in YAML configurations | Passed |
| Regenerate G431 output without changing other board outputs | Passed |
| Repeat generation gives identical output | Passed |
| ESP32, HPM, STM32 application templates render | Passed |
| Re-running the initializer preserves edited application files | Passed |
| VS Code helper TypeScript strict type check | Passed |
| G431 CMake configuration and compilation of all 12 selected framework translation units into `libclight.a` | Passed |

The G431 compile used Cortex-M4 hard-float settings, the product's frozen
STM32G431 HAL/CMSIS headers and the G431 board profile. USB CDC was compiled
with its no-TinyUSB stub configuration. This is a framework static-library
compile, not a full product link, a USB hardware test or a new motor firmware
qualification. ESP32/HPM/G474 hardware operation was not exercised by this sync.

All 18 framework headers captured by the released wheel-leg G431 build match
the maintained local framework after line-ending normalization. This is
header provenance evidence; it does not establish binary identity of a newly
rebuilt complete product.

The robot's qualified H7/ESP32/G431 releases and operator handover remain in
[WheelLeg_SoftWare](https://github.com/Cloud-Lightning/WheelLeg_SoftWare).
No MCU was flashed and no motor control command was issued for this sync.
Build outputs, test logs, private settings and toolchain installations are not
included in this framework repository.

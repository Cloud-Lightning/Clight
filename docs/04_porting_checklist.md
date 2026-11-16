# Porting Checklist

Use this checklist when adding a new board or chip.

1. Generate the vendor board package locally.
2. Add or update `bsp/chip/<platform>/board_config.h`.
3. Declare every resource capability explicitly.
4. Implement missing behavior in `bsp/port/<platform>`.
5. Return `Unsupported` for absent pinmux, absent DMA, absent PHY, or unavailable protocol stacks.
6. Return `Param` for invalid arguments.
7. Add API compile coverage through `modules/ClightSelfTest`.
8. Add direct BSP return-value coverage for new C interfaces.
9. Keep product credentials and generated build output out of Git.
10. Build the target firmware and run the self-test on hardware.

## Two rules that keep one framework working for N boards

Violating either one produces a board that only builds on *its own* machine.
See `docs/06_multi_board_contract.md` for the full contract.

11. **Balance the binding switches.** For every peripheral that appears in a
    `BSP_*_LIST`, also define the matching `BSP_STM32_ENABLE_<PERIPH>_BINDING` in
    the same `board_config.h`. A chip-level `#if defined(TIM3)` is *not* a
    substitute: CMSIS defines `TIM3` for the whole die, while `htim3` only exists
    if this project generated it.

12. **Never write generated headers or an API include root into the framework
    checkout.** Generated C++ API headers go to the project's own build tree
    (`CL_API_OUT_ROOT`, default `${CMAKE_BINARY_DIR}/clight_api`). Do not add
    `${CL_ROOT}/bsp/api` to a project's include path -- the build system already
    contributes both `${CL_API_OUT_ROOT}` and `${CL_API_OUT_ROOT}/bsp/api`.

13. **Optional peripherals must be able to not exist.** A port file must not
    `#include` a project-generated header unconditionally (check
    `bsp_usb_cdc_stm32.cpp` for the pattern: detect in CMake, guard with a
    `BSP_*_ENABLED` macro, provide `Unsupported` stubs in the `#else` branch).
    An interface header's `#ifndef BSP_*_LIST` fallback must be an **empty
    list** (see `bsp_trgm.h`), never a default that references an undefined
    `BSP_*_MAIN_BASE`.

## Board Capability Examples

Declare real hardware facts in the board config:

- `SPI2` supports full duplex, blocking, interrupt, and DMA.
- `SPI6` supports TX-only WS2812 output and must reject RX or full-duplex transfers.
- `I2C1` may support fixed timing only, or configurable timing if the port implements timing calculation.
- `ENET` must return `Unsupported` when no PHY and pinmux are configured.

The board config is the contract. The BSP should not guess.

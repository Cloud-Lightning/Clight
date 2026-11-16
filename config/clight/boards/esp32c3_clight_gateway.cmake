# Board profile: esp32c3_clight_gateway
#
# The CMake half of a board. It names what this board actually has, and the
# ESP32 component compiles exactly that -- nothing more.
#
# Three files describe one board, and they must agree with each other:
#
#   config/clight/boards/<board>.cmake             <- this file: which sources
#   config/clight/boards/<board>.yaml                   which C++ API headers
#   bsp/chip/esp32/boards/<board>/board_config.h        which pins / instances
#
# Rule of thumb for every entry below: list it only if the board really has it.
# Anything left out is not compiled, so a module that would need an API header
# this board never generates can no longer break the build. That is what makes
# a small chip like the ESP32-C3 workable inside the same framework as a board
# that carries the whole feature set.
#
# Unset lists mean "everything", so a board that needs the full framework
# writes no profile at all. See docs/06_multi_board_contract.md.

set(CL_BOARD_PORTS    gpio spi uart rmt wifi)
set(CL_BOARD_SERVICES NvsService WifiService HttpServerService BleService)
set(CL_BOARD_MODULES  Ws2812 UdpSocket)

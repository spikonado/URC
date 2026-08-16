cmake_minimum_required(VERSION 3.20.0)

# Discover the URC board definition under boards/urc/.
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_SOURCE_DIR})

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(urc_stm32_firmware)

target_sources(app PRIVATE
  src/bridge.c
  src/encoder.c
  src/main.c
  src/motor.c
  src/protocol.c
)

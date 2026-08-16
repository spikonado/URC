# SPDX-License-Identifier: Apache-2.0

# OpenOCD: connect with SRST asserted and use a plain `halt` for the
# reset-halt step. On this board the default `reset init` releases the core
# before OpenOCD can halt it, so flashing otherwise fails with "timed out
# while waiting for target halted". The support/openocd.cfg carries the
# reset_config that makes this work.
board_runner_args(openocd "--cmd-reset-halt" "halt")
board_runner_args(pyocd "--target=stm32g431kbtx")

include(${ZEPHYR_BASE}/boards/common/openocd-stm32.board.cmake)
include(${ZEPHYR_BASE}/boards/common/pyocd.board.cmake)

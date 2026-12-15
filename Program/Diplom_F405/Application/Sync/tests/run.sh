#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
exe=$(mktemp)
trap 'rm -f "$exe"' EXIT
g++ -DSTM32F405xx -DUSE_HAL_DRIVER -std=c++98 -O1 -Wall -Wextra -Werror \
    -IInc -isystem Drivers/CMSIS/Include -IDrivers/CMSIS/Device/ST/STM32F4xx/Include \
    -IDrivers/STM32F4xx_HAL_Driver/Inc \
    Application/Sync/*.cpp Application/Sync/tests/test_master.cpp -o "$exe"
"$exe"

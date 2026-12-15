#!/bin/sh
# Host syntax check only; CMSIS contains 32-bit memory-mapped addresses.
set -eu
cd "$(dirname "$0")/.."
includes="-IInc -IApplication -IDrivers/CMSIS/Include -IDrivers/CMSIS/Device/ST/STM32F4xx/Include -IDrivers/STM32F4xx_HAL_Driver/Inc -IDrivers/STM32F4xx_HAL_Driver/Inc/Legacy"
defines="-DSTM32F405xx -DUSE_HAL_DRIVER -DDIPLOM_BOARD_MARKERS"
for f in Src/main.c Src/stm32f4xx_it.c Application/board.c Application/Benchmark/cycle_clock.c; do
    cc -std=c99 -fsyntax-only -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast $includes $defines "$f"
done
find Application -type f -name '*.cpp' ! -path '*/tests/*' | sort | while read -r f; do
    c++ -std=c++98 -fno-rtti -fno-exceptions -fsyntax-only -Wno-int-to-pointer-cast $includes $defines "$f"
done
echo "Application syntax and STM32 HAL headers OK"

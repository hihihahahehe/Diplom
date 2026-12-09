#!/bin/sh
set -eu
cd "$(dirname "$0")"
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
flags="-std=c++98 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -no-pie"
export ASAN_OPTIONS=detect_leaks=0
g++ $flags ../framing.cpp test_framing.cpp -o "$dir/framing"
"$dir/framing"
g++ $flags -Imock ../framing.cpp ../serial_io.cpp test_serial.cpp -o "$dir/serial"
"$dir/serial"
echo "PASS COBS, ring, serial state and IRQ fixtures"

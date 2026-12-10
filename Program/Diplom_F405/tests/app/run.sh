#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT HUP INT TERM
flags="-g -O1 -fno-omit-frame-pointer -fsanitize=undefined,address -fno-pie"
for c in Application/Crypto/crypto.c Application/Crypto/sha/sha256.c Application/Crypto/ascon/aead.c; do
    cc -std=c99 $flags -c "$c" -o "$d/$(basename "$c").o"
done
c++ -std=c++98 -pedantic -Wall -Wextra -Werror $flags -no-pie Application/app.cpp \
    Application/Protocol/protocol.cpp Application/Benchmark/benchmark.cpp \
    tests/app/test_app.cpp "$d"/*.o -o "$d/test"
ASAN_OPTIONS=detect_leaks=0 "$d/test"

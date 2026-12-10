#!/bin/sh
set -eu
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
export ASAN_OPTIONS
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
flags="-g -O1 -fno-omit-frame-pointer -fsanitize=undefined,address -fno-pie"
for c in ../Crypto/crypto.c ../Crypto/sha/sha256.c ../Crypto/ascon/aead.c; do
    cc -std=c99 $flags -c "$c" -o "$tmp/$(basename "$c").o"
done
for profile in ALL DIPLOM_BASE_ONLY DIPLOM_NO_ASCON DIPLOM_ASCON_ONLY; do
    objects="$tmp/*.o"
    if [ "$profile" = DIPLOM_BASE_ONLY ]; then objects=""; fi
    c++ -std=c++98 -pedantic -Wall -Wextra -Werror $flags -no-pie -D"$profile" \
        protocol.cpp tests/protocol_test.cpp $objects -o "$tmp/protocol_test"
    "$tmp/protocol_test"
done

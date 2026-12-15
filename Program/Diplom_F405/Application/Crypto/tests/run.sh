#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
bin=$(mktemp)
trap 'rm -f "$bin"' EXIT
cc -std=c99 -O1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-sanitize-recover=all -fno-pie -no-pie \
   tests/check.c crypto.c selftest.c sha/sha256.c ascon/aead.c -o "$bin"
ASAN_OPTIONS=detect_leaks=0 "$bin"

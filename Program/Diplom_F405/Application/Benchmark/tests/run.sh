#!/bin/sh
set -eu
cd "$(dirname "$0")"
bin=$(mktemp)
trap 'rm -f "$bin"' EXIT
"${CXX:-c++}" -std=c++98 -Wall -Wextra -Werror -pedantic -fsanitize=undefined \
    ../benchmark.cpp test_series.cpp -o "$bin"
"$bin"

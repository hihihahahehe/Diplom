#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
export ASAN_OPTIONS=detect_leaks=0
for mod in Serial Sync Crypto Protocol Benchmark; do
    sh "Application/$mod/tests/run.sh"
done
c++ -std=c++98 -Wall -Wextra -Werror -pedantic -fsanitize=undefined,address -no-pie \
    Application/Can/fragments.cpp Application/Can/tests/fragments_test.cpp -o "$tmp/can"
"$tmp/can"
c++ -std=c++98 -Wall -Wextra -Werror -pedantic -fsanitize=undefined,address -no-pie tests/cli_test.cpp -o "$tmp/cli"
"$tmp/cli"
sh tests/app/run.sh
sh tests/check_headers.sh
python3 tests/check_project.py

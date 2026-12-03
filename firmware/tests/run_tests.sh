#!/bin/sh
# SPDX-License-Identifier: MIT
# Build and run every test_*.c with gcc (use when `make` is unavailable).
cd "$(dirname "$0")" || exit 1
rc=0
mkdir -p build
for t in test_*.c; do
  name="${t%.c}"
  extra=""
  [ -f fake_flash.c ] && extra="fake_flash.c"
  if gcc -std=c11 -Wall -Wextra -Werror -I. -I../app -I../drivers "$t" ../app/*.c ../drivers/w25q.c $extra -o "build/$name" 2>build/err.txt; then
    "./build/$name" || rc=1
  else
    echo "BUILD FAIL: $t"; head -5 build/err.txt; rc=1
  fi
done
exit $rc

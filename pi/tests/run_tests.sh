#!/bin/sh
# SPDX-License-Identifier: MIT
# Build and run every pi/tests/test_*.c on the host with gcc. Shares frame.c with the firmware.
cd "$(dirname "$0")" || exit 1
rc=0
mkdir -p build
SRCS=$(ls ../src/*.c | grep -v run_all.c)
for t in test_*.c; do
  name="${t%.c}"
  if gcc -std=c11 -Wall -Wextra -Werror -I. -I../src -I../../firmware/app -I../../firmware/tests \
       "$t" $SRCS ../../firmware/app/frame.c -lm -o "build/$name" 2>build/err.txt; then
    "./build/$name" || rc=1
  else
    echo "BUILD FAIL: $t"; head -8 build/err.txt; rc=1
  fi
done
exit $rc

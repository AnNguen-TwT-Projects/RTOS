# SPDX-License-Identifier: MIT
# Build the HIL runner on the Raspberry Pi:   make   ->   ./hil
# Host tests (any machine with gcc):          make test
CC ?= gcc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra
CPPFLAGS += -D_GNU_SOURCE -Isrc -Iplatform -I../firmware/app
SRCS := $(wildcard src/*.c) $(wildcard platform/*.c) ../firmware/app/frame.c

hil: $(SRCS)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $^ -lm

test:
	sh tests/run_tests.sh

clean:
	rm -f hil
	rm -rf tests/build

.PHONY: test clean

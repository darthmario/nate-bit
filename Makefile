# Nate-bit desktop build
# SPDX-License-Identifier: GPL-3.0-or-later

CC      ?= cc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -Wall -Wextra -Wno-unused-parameter
LDLIBS  += -lm

BASIC_SRC := $(wildcard firmware/main/basic/*.c)
VIDEO_SRC := firmware/video/vchip.c
TERM_SRC  := emulator/term_main.c

SRC := $(BASIC_SRC) $(VIDEO_SRC) $(TERM_SRC)
OBJ := $(patsubst %.c,build/%.o,$(SRC))
HDR := $(wildcard firmware/main/basic/*.h) firmware/video/vchip.h

.PHONY: all test clean asan

all: build/natebit

build/natebit: $(OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

build/%.o: %.c $(HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

test: build/natebit
	sh tests/run_tests.sh build/natebit

# build with AddressSanitizer and run the tests, to catch memory mistakes
asan:
	$(MAKE) clean
	$(MAKE) CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined" test

clean:
	rm -rf build

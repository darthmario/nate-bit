# Nate-bit desktop build
# SPDX-License-Identifier: GPL-3.0-or-later

CC      ?= cc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -Wall -Wextra -Wno-unused-parameter
LDLIBS  += -lm

BASIC_SRC := $(wildcard firmware/main/basic/*.c)
VIDEO_SRC := firmware/video/vchip.c firmware/video/vsound.c
TERM_SRC  := emulator/term_main.c emulator/host.c

SRC := $(BASIC_SRC) $(VIDEO_SRC) $(TERM_SRC)
OBJ := $(patsubst %.c,build/%.o,$(SRC))
HDR := $(wildcard firmware/main/basic/*.h) $(wildcard firmware/video/*.h)

.PHONY: all test clean asan sdl

SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null || pkg-config --cflags sdl2 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null || pkg-config --libs sdl2 2>/dev/null)
SDL_OBJ    := $(patsubst %.c,build/%.o,$(BASIC_SRC) $(VIDEO_SRC) emulator/host.c) build/emulator/sdl_main.o

# the terminal build always; the window build too when SDL2 is installed
ifneq ($(SDL_LIBS),)
all: build/natebit build/natebit-sdl
else
all: build/natebit
	@echo "SDL2 not found: built the terminal version only (install libsdl2-dev or brew install sdl2)"
endif

sdl: build/natebit-sdl

build/natebit-sdl: $(SDL_OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(SDL_LIBS) $(LDLIBS)

build/emulator/sdl_main.o: emulator/sdl_main.c $(HDR) emulator/host.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -c -o $@ $<

build/natebit: $(OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

build/%.o: %.c $(HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

build/vchip_test: tests/unit/vchip_test.c $(VIDEO_SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ tests/unit/vchip_test.c $(VIDEO_SRC) $(LDLIBS)

build/link_test: tests/unit/link_test.c firmware/link/nblink.c firmware/link/nblink.h $(VIDEO_SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ tests/unit/link_test.c firmware/link/nblink.c $(VIDEO_SRC) $(LDLIBS)

test: build/natebit build/vchip_test build/link_test
	build/vchip_test
	build/link_test
	sh tests/run_tests.sh build/natebit
	@if [ -x build/natebit-sdl ]; then sh tests/sdl_smoke.sh build/natebit-sdl; fi

# build with AddressSanitizer and run the tests, to catch memory mistakes
asan:
	$(MAKE) clean
	$(MAKE) CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined" test

clean:
	rm -rf build

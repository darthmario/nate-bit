# Nate-bit desktop build
# SPDX-License-Identifier: GPL-3.0-or-later

CC      ?= cc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -Wall -Wextra -Wno-unused-parameter
LDLIBS  += -lm

BASIC_SRC := $(wildcard firmware/main/basic/*.c) firmware/main/drive/drive.c
VIDEO_SRC := firmware/video/vchip.c firmware/video/vsound.c
TERM_SRC  := emulator/term_main.c emulator/host.c
ROM_FILES := $(wildcard rom-drive/demos/*.bas)
ROMFS_OBJ := build/romfs.o

SRC := $(BASIC_SRC) $(VIDEO_SRC) $(TERM_SRC)
OBJ := $(patsubst %.c,build/%.o,$(SRC)) $(ROMFS_OBJ)
HDR := $(wildcard firmware/main/basic/*.h) $(wildcard firmware/main/drive/*.h) $(wildcard firmware/main/keyboard/*.h) $(wildcard firmware/video/*.h)

# FatFs, for the SD card test (the Pico build uses the same files)
FATFS_DIR := firmware/main/third_party/fatfs
FATFS_SRC := $(FATFS_DIR)/ff.c $(FATFS_DIR)/ffunicode.c firmware/main/drive/sdfs.c

.PHONY: all test clean asan sdl

SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null || pkg-config --cflags sdl2 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null || pkg-config --libs sdl2 2>/dev/null)
SDL_OBJ    := $(patsubst %.c,build/%.o,$(BASIC_SRC) $(VIDEO_SRC) emulator/host.c) $(ROMFS_OBJ) build/emulator/sdl_main.o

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

# the programs in rom-drive/demos, built in as the ROM: drive
build/romfs.c: $(ROM_FILES) tools/mkromfs.sh
	@mkdir -p build
	sh tools/mkromfs.sh $@ $(ROM_FILES)

build/romfs.o: build/romfs.c firmware/main/drive/romfs.h
	$(CC) $(CFLAGS) -Ifirmware/main/drive -c -o $@ $<

build/sd_test: tests/unit/sd_test.c tests/unit/ramdisk.c firmware/main/drive/drive.c $(FATFS_SRC) $(HDR) $(wildcard $(FATFS_DIR)/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) -I$(FATFS_DIR) -DNATEBIT_FATFS_MKFS=1 -o $@ tests/unit/sd_test.c tests/unit/ramdisk.c \
		firmware/main/drive/drive.c $(FATFS_SRC) $(LDLIBS)

build/vchip_test: tests/unit/vchip_test.c $(VIDEO_SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ tests/unit/vchip_test.c $(VIDEO_SRC) $(LDLIBS)

build/link_test: tests/unit/link_test.c firmware/link/nblink.c firmware/link/nblink.h $(VIDEO_SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ tests/unit/link_test.c firmware/link/nblink.c $(VIDEO_SRC) $(LDLIBS)

build/keyboard_test: tests/unit/keyboard_test.c firmware/main/keyboard/keyboard.c $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ tests/unit/keyboard_test.c firmware/main/keyboard/keyboard.c $(LDLIBS)

test: build/natebit build/vchip_test build/link_test build/sd_test build/keyboard_test
	build/vchip_test
	build/link_test
	build/sd_test
	build/keyboard_test
	sh tests/run_tests.sh build/natebit
	@if [ -x build/natebit-sdl ]; then sh tests/sdl_smoke.sh build/natebit-sdl; fi

# build with AddressSanitizer and run the tests, to catch memory mistakes
asan:
	$(MAKE) clean
	$(MAKE) CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined" test

clean:
	rm -rf build

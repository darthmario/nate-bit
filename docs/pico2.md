# Nate-bit BASIC on a Raspberry Pi Pico 2

This is step 3 of the plan in [design.md](design.md): the same interpreter as the
desktop build, running on the RP2350 that will be the main chip. Until the second
RP2350 (video and sound) exists, the Pico 2 makes the HDMI picture itself with its
HSTX peripheral.

**Status: builds, not yet tried on real hardware.** The HDMI code follows the
Raspberry Pi `dvi_out_hstx_encoder` example closely, and the line renderer is checked
against the desktop renderer by `make test`, but the first power-on may still need fixes.

## What you need

- A Raspberry Pi Pico 2 (RP2350). A Pico 2 W also works.
- An HDMI connector on GPIO 12 to 19. The easiest is the
  [Pico DVI Sock](https://github.com/Wren6991/Pico-DVI-Sock), soldered onto the back of the
  Pico 2. Any HDMI breakout wired the same way works, with about 270 ohm resistors in
  series on each of the 8 lines:

  | GPIO | Signal | GPIO | Signal |
  | --- | --- | --- | --- |
  | 12 | D0+ | 13 | D0- |
  | 14 | Clock+ | 15 | Clock- |
  | 16 | D2+ | 17 | D2- |
  | 18 | D1+ | 19 | D1- |

- A monitor or TV that takes 640x480 at 60 Hz over HDMI (almost all do).
- A USB cable to a computer. For now the computer is the keyboard.

## Getting the firmware

Every commit's CI run keeps `natebit.uf2` as a download (the `natebit-pico2-uf2`
artifact on the Actions tab). To build it yourself you need the ARM compiler, CMake and
the Pico SDK:

```sh
# macOS: brew install --cask gcc-arm-embedded && brew install cmake
# Debian/Ubuntu: sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi cmake
git clone -b 2.3.1 https://github.com/raspberrypi/pico-sdk.git ~/pico-sdk
git -C ~/pico-sdk submodule update --init lib/tinyusb
cmake -S firmware/main -B build/pico -DPICO_SDK_PATH=~/pico-sdk
cmake --build build/pico
```

## Flashing and using it

1. Hold the **BOOTSEL** button on the Pico 2 while plugging it in. It shows up as a
   drive called `RP2350`.
2. Drag `natebit.uf2` onto it. The Pico restarts into Nate-bit BASIC and the monitor
   shows the blue READY screen.
3. Open a serial terminal to the Pico's USB port, for example
   `screen /dev/tty.usbmodem* 115200` on a Mac or `minicom -D /dev/ttyACM0` on Linux.
   Whatever you type appears on the HDMI screen and in the terminal.
4. Try `DIR`, then `RUN "catch"` or `RUN "hello"`. **ESC** or **Ctrl-C** stops a program.

## What works and what doesn't yet

- The whole language, the READY prompt, graphics, sprites and the text layer, at
  320x240 doubled to 640x480.
- `FRAME` and `WAIT` keep time with the screen's 60 Hz.
- The demos in `rom-drive/demos` are built in as the read-only `ROM:` drive.
- Not yet: a real keyboard (USB host or the custom keyboard), the SD card (so `SAVE`
  doesn't work), sound (the second chip's job), and controller ports (`JOY` reads 0).

## How it is laid out

| File | What it does |
| --- | --- |
| `firmware/main/CMakeLists.txt` | The Pico SDK build |
| `firmware/main/pico/main.c` | Platform hooks: USB text, the ROM: drive, timing |
| `firmware/main/pico/dvi.c` | HDMI out through HSTX, drawing one line at a time |
| `firmware/main/pico/romfs.cmake` | Builds `rom-drive/demos` into the firmware |

Core 1 runs BASIC on a 32 KB stack. Core 0 runs the HDMI scanline interrupt (top
priority) and USB. The full 320x240 bitmap stays in memory (75 KB); each output line
is drawn just before it is sent, with sprites and text added on top, so no second
frame buffer is needed. About 120 KB of RAM is used, which leaves around 390 KB for
programs.

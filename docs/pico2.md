# Nate-bit BASIC on a Raspberry Pi Pico 2

Steps 3 and 4 of the plan in [design.md](design.md): the same interpreter as the
desktop build, running on the RP2350 that is the main chip, and a second RP2350 as the
video and sound chip.

You can build it two ways:

- **One Pico 2.** The main chip makes the HDMI picture itself. No sound.
- **Two Pico 2s.** The main chip runs BASIC and sends drawing, text and sound to the
  video chip over SPI. The video chip makes the HDMI picture and drives an I2S sound
  DAC. See [Two boards](#two-boards-the-video-chip) below.

The main chip checks for the video chip at power-on, so the same `natebit.uf2` works
either way.

**Status: builds, not yet tried on real hardware.** The HDMI code follows the
Raspberry Pi `dvi_out_hstx_encoder` example closely, the line renderer is checked
against the desktop renderer, and the link between the chips is checked by `make test`
(the desktop tests run the same packet code the chips do). The first power-on may still
need fixes.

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

Every commit's CI run keeps `natebit.uf2` (main chip) and `natebit-video.uf2` (video
chip) as a download (the `natebit-pico2-uf2` artifact on the Actions tab). To build it yourself you need the ARM compiler, CMake and
the Pico SDK:

```sh
# macOS: brew install --cask gcc-arm-embedded && brew install cmake
# Debian/Ubuntu: sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi cmake
git clone -b 2.3.1 https://github.com/raspberrypi/pico-sdk.git ~/pico-sdk
git -C ~/pico-sdk submodule update --init lib/tinyusb
cmake -S firmware/main -B build/pico -DPICO_SDK_PATH=~/pico-sdk
cmake --build build/pico
# and for the video chip
cmake -S firmware/video -B build/pico-video -DPICO_SDK_PATH=~/pico-sdk
cmake --build build/pico-video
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
- With the video chip: `SOUND`, `PLAY`, `PLAY SOUND` and `VOLUME`. Music keeps playing
  while BASIC does other things.
- Not yet: a real keyboard (USB host or the custom keyboard), the SD card (so `SAVE`
  doesn't work), and controller ports (`JOY` reads 0).

## Two boards: the video chip

The second Pico 2 gets the Pico DVI Sock (HDMI) and the sound DAC. The main Pico 2
needs neither. Flash `natebit-video.uf2` onto the video chip the same way as above.
On its own it shows "NATE-BIT VIDEO CHIP / Waiting for the main chip...", which is a
handy first check of the HDMI.

Wire the two boards like this, with short wires (under 15 cm):

| Main chip | | Video chip | What it is |
| --- | --- | --- | --- |
| GP1 | -> | GP1 | SPI chip select |
| GP2 | -> | GP2 | SPI clock (8 MHz) |
| GP3 | -> | GP0 | SPI data |
| GP4 | <- | GP4 | VSYNC: changes at the start of each frame |
| GP5 | <- | GP5 | BUSY: "wait, I'm catching up" |
| GND | -- | GND | |

Power both from the same supply, or join their VSYS pins and power through one USB
port. The data only goes one way. The main chip keeps its own copy of the screen, so
`SPRITEX`, `HIT` and `POINT` don't need an answer from the video chip, and VSYNC keeps
`FRAME` and `WAIT` in step with the picture.

For sound, connect an I2S DAC board with a PCM5102A (cheap, no setup needed, has a
headphone or line out) to the video chip:

| Video chip | DAC pin |
| --- | --- |
| GP20 | DIN |
| GP21 | BCK |
| GP22 | LCK (LRCK) |
| 3V3 | VIN |
| GND | GND, and SCK to GND |

Both chips also print a line on their USB serial port: the main chip says whether it
found the video chip, and the video chip counts the packets it got and any bad ones
every five seconds. Bad packets usually mean a loose or long wire.

The packets themselves are described in `firmware/link/nblink.h`.

## How it is laid out

| File | What it does |
| --- | --- |
| `firmware/main/CMakeLists.txt` | The Pico SDK build |
| `firmware/main/pico/main.c` | Platform hooks: USB text, the ROM: drive, timing |
| `firmware/main/pico/link.c` | Main chip side of the SPI link |
| `firmware/main/pico/romfs.cmake` | Builds `rom-drive/demos` into the firmware |
| `firmware/link/nblink.c` | Link packets: the encoder and decoder, shared by both chips |
| `firmware/video/CMakeLists.txt` | The video chip's Pico SDK build |
| `firmware/video/pico/main.c` | Video chip: SPI receive, drawing, sound out |
| `firmware/video/pico/dvi.c` | HDMI out through HSTX, drawing one line at a time |
| `firmware/video/pico/i2s.pio` | I2S sound out with a PIO state machine |

On the main chip, core 1 runs BASIC on a 32 KB stack. Core 0 runs the HDMI scanline
interrupt (top priority, one board only) and USB. On the video chip, core 0 runs HDMI and
core 1 unpacks commands, draws and keeps the sound buffer full; commands arrive by DMA
into a 32 KB ring buffer. The full 320x240 bitmap stays in memory (75 KB); each output line
is drawn just before it is sent, with sprites and text added on top, so no second
frame buffer is needed. About 120 KB of RAM is used, which leaves around 390 KB for
programs.

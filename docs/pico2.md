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

**Status: BASIC runs on a real Pico 2 W, typing over USB and saving to an
SD card.** The HDMI picture, video chip, sound and keyboard have not been tried on real hardware yet. The HDMI code follows the
Raspberry Pi `dvi_out_hstx_encoder` example closely, the line renderer is checked
against the desktop renderer, and the link between the chips is checked by `make test`
(the desktop tests run the same packet code the chips do). The first power-on may still
need fixes.

## What you need

- A Raspberry Pi Pico 2 (RP2350). A Pico 2 W works too, with the same
  firmware: none of our pins are the ones its wireless chip uses, and the wireless stays off.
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
- A USB cable to a computer. Until the [keyboard](#the-keyboard) is built, you type there.
- For `SAVE`: a microSD card breakout and a card. See [The SD card](#the-sd-card) below.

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
3. [Open a serial terminal](#opening-a-serial-terminal) to the Pico's USB port. It greets you with
   `READY.` Whatever you type appears on the HDMI screen and in the terminal.
4. Try `DIR`, then `RUN "catch"` or `RUN "hello"`. **ESC** or **Ctrl-C** stops a program.
5. With an SD card in: type a program, `SAVE "rocket"`, then `NEW` and `LOAD "rocket"`.

### Opening a serial terminal

**Windows 10 or 11** (no driver needed):

1. Install [PuTTY](https://www.chiark.greenend.org.uk/~sgtatham/putty/latest.html).
2. With the Pico plugged in and running BASIC, open Device Manager and expand **Ports (COM & LPT)**. The Pico is the
   **USB Serial Device (COM*n*)** that goes away when you unplug it.
3. In PuTTY, stay on the **Session** page it opens with. Under **Connection type** choose **Serial**, put that name
   (such as `COM3`) in **Serial line** and 115200 in **Speed**, and click **Open**. If **Open** does nothing, the
   connection type is still SSH: the separate **Serial** page further down the list doesn't change it.

**Mac:** `screen /dev/tty.usbmodem* 115200`

**Linux:** `minicom -D /dev/ttyACM0`

If the window stays blank, type `PRINT 2 + 2` and press Enter. Enter on its own only moves down a line. Unplugging the
Pico closes the connection, so open the terminal again afterwards.

## What works and what doesn't yet

- The whole language, the READY prompt, graphics, sprites and the text layer, at
  320x240 doubled to 640x480.
- `FRAME` and `WAIT` keep time with the screen's 60 Hz.
- The demos in `rom-drive/demos` are built in as the read-only `ROM:` drive.
- `SAVE`, `LOAD`, `RUN "name"` and `DIR` on an SD card, if one is wired up.
- With the video chip: `SOUND`, `PLAY`, `PLAY SOUND` and `VOLUME`. Music keeps playing
  while BASIC does other things.
- The Nate-bit keyboard, if it's wired up. Its arrows and Space (or Z) are joystick 1.
- Not yet: USB keyboards and controller ports.

## The SD card

Programs are saved on a microSD card as plain text `.bas` files, so you can also open
and edit them on a computer. The card goes on the **main chip**, on SPI1:

| Main chip | Card breakout pin | What it is |
| --- | --- | --- |
| GP8 | DO (also called MISO or DAT0) | data from the card |
| GP9 | CS (also called DAT3) | chip select |
| GP10 | CLK (or SCK) | clock |
| GP11 | DI (also called MOSI or CMD) | data to the card |
| 3V3 | 3V or VCC | power |
| GND | GND | |

Use a breakout that runs at 3.3 V, such as the Adafruit microSD breakout "3V only"
(product 4682) or the SparkFun microSD Transflash breakout (BOB-00544). The cheap
blue modules with a 5 V regulator on board work too, but only with VCC on VBUS (5 V,
pin 40). On 3V3 the card isn't found. Keep the wires short; the card
runs at 12.5 MHz.

The card has to be formatted as **FAT32**. Cards up to 32 GB come that way. Bigger
cards come as exFAT, which isn't supported, so format them as FAT32 on a computer
first (on a Mac, Disk Utility calls it "MS-DOS (FAT)").

How it behaves:

- `SAVE "rocket"` writes `rocket.bas` on the card, replacing any old one. It writes a
  new file first and then swaps it in, so pulling the card out halfway leaves the old
  program safe.
- `LOAD "rocket"` and `RUN "rocket"` look on the card first and then in `ROM:`. So if
  you save your own `catch.bas`, yours is the one that loads. `LOAD "ROM:catch"`
  always gets the built-in one, and `SD:` in front means only the card.
- `DIR` lists the programs on both drives; `DIR "SD:"` or `DIR "ROM:"` just one.
- Names can be long and have spaces (`SAVE "my space game"`), but not
  `/ \ : * ? " < > |`. Upper and lower case count as the same name, as on FAT.
- The card can be taken out and swapped at the READY prompt: it's checked again on
  every `LOAD`, `SAVE` and `DIR`. Without a card you get "There's no SD card in the
  slot." and `ROM:` still works.
- Files are dated 1 January 2026 for now, since the board has no clock yet.

The code is `firmware/main/pico/sdcard.c` (talking to the card over SPI),
`firmware/main/drive/sdfs.c` (files, through [FatFs](https://elm-chan.org/fsw/ff/) R0.15a in
`firmware/main/third_party/fatfs`) and `firmware/main/drive/drive.c` (drive names,
`DIR` and the messages, shared with the emulator). `make test` checks the last two
against a FAT32 disk in memory, including a full card, a locked card and swapping
cards. The SPI part can only be
checked on real hardware, and it works there.

## The keyboard

The 68-key Nate-bit keyboard board ([`hardware/keyboard`](../hardware/keyboard)) plugs into the **main chip**.
**Not yet tried on a real keyboard:** `make test` runs the code against a simulated one.

| Main chip | Keyboard J1 pin | What it is |
| --- | --- | --- |
| 3V3 | 1 | power, 3.3 V only |
| GND | 2 | |
| GP20 | 3 | SCK, clock |
| GP21 | 4 | MOSI, columns and lights |
| GP22 | 5 | LATCH |
| GP26 | 6 | MISO, the keys |

It's found by itself, at power-on or if you plug it in later. Typing over USB keeps
working with or without it, and you can use both at once.

- **ESC**, **BRK** or **CTRL+C** stops a program. **CAPS** switches capitals on and off.
- `` ` `` is FN+ESC, `~` is FN+SHIFT+ESC, `\` is FN+/ and `|` is FN+SHIFT+/.
- Holding a key types it again after 0.4 seconds, except ENTER, ESC, BRK and the top row.
- Any number of keys can be held at once. `KEY(code)` sees them all; the codes are in
  [basic-prototype.md](basic-prototype.md).
- START, SELECT, OPTION, HELP, INS, DEL and END don't do anything at READY yet, but
  programs can read them.
- `LIGHTS 170` sets the eight program lights, one bit each. They start off.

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

For testing, plug each board into its own USB port on the same computer or hub, and don't join their VSYS pins. With only
one USB cable, join the VSYS pins and power both boards through it. The data only goes one way. The main chip keeps its own copy of the screen, so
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
| `firmware/main/pico/main.c` | Platform hooks: USB text, the drives, timing |
| `firmware/main/pico/link.c` | Main chip side of the SPI link |
| `firmware/main/pico/sdcard.c` | The SD card over SPI1 (FatFs `disk_*` functions) |
| `firmware/main/pico/kbdpins.c` | The four wires to the keyboard |
| `firmware/main/pico/usbtext.c` | Text to and from a terminal over USB. Only core 0 may use the USB port |
| `firmware/main/keyboard/keyboard.c` | Keyboard scanning, debouncing and what each key types |
| `firmware/main/drive/drive.c` | `ROM:` and `SD:` names, `LOAD`/`SAVE`/`DIR`, messages |
| `firmware/main/drive/sdfs.c` | Files on the card through FatFs |
| `firmware/main/third_party/fatfs` | FatFs by ChaN (BSD-style licence), our `ffconf.h` |
| `firmware/main/pico/romfs.cmake` | Builds `rom-drive/demos` into the firmware |
| `firmware/link/nblink.c` | Link packets: the encoder and decoder, shared by both chips |
| `firmware/video/CMakeLists.txt` | The video chip's Pico SDK build |
| `firmware/video/pico/main.c` | Video chip: SPI receive, drawing, sound out |
| `firmware/video/pico/dvi.c` | HDMI out through HSTX, drawing one line at a time |
| `firmware/video/pico/i2s.pio` | I2S sound out with a PIO state machine |

On the main chip, core 1 runs BASIC on a 32 KB stack. Core 0 runs the HDMI scanline
interrupt (top priority, one board only) and USB, and reads the keyboard 500 times a
second in between. On the video chip, core 0 runs HDMI and
core 1 unpacks commands, draws and keeps the sound buffer full; commands arrive by DMA
into a 32 KB ring buffer. The full 320x240 bitmap stays in memory (75 KB); each output line
is drawn just before it is sent, with sprites and text added on top, so no second
frame buffer is needed. About 120 KB of RAM is used, which leaves around 390 KB for
programs.

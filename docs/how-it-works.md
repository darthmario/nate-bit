# How it works

The Nate-bit is two small computers on one board. The **main chip** runs BASIC. The **video chip** makes the picture and
the sound. Both are Raspberry Pi RP2350 chips, the kind on a Pico 2.

```mermaid
flowchart LR
  KB[Keyboard] --> MAIN
  SD[SD card] <--> MAIN
  USB[USB serial] <--> MAIN
  MAIN[Main chip<br>BASIC] -->|drawing, text and sound commands| VIDEO[Video chip<br>picture and sound]
  VIDEO -->|VSYNC and BUSY| MAIN
  VIDEO --> HDMI[HDMI screen]
  VIDEO --> DAC[I2S sound DAC]
```

This is the same split as a Commodore 64, where separate chips handled video and sound. Music and sprites keep going
while BASIC is busy.

One board works too. If the main chip finds no video chip at power-on, it makes the HDMI picture itself, without sound.
Controller ports and USB gamepads aren't built yet, so they aren't in the picture.

## What happens when you type RUN

1. **Lexer** (`nb_lexer.c`) splits each line into words, numbers and symbols.
2. **Compiler** (`nb_compile.c`) checks them and turns the program into bytecode, a compact list of instructions. Most
   typing mistakes are caught here, before anything runs.
3. **Virtual machine** (`nb_vm.c`) carries out the bytecode.
4. Game commands such as `SHOW CAT AT 100, 50` leave BASIC through **NbHal**, a list of functions each platform fills in.
   In the emulator they go straight to the video model. On the real machine they become small packets sent to the video
   chip.

Because of `NbHal`, the same BASIC runs in the terminal, in the emulator window and on the chips. The video and sound
code is shared as well, so a game in the emulator uses the same drawing and music code as the hardware will.

## The screen

It is 320 x 240 pixels in 256 colours, drawn in three layers:

1. **Bitmap** at the back: `PLOT`, `LINE`, `BOX` and `CIRCLE`
2. **Sprites** in the middle: 64 of them, 16 x 16 pixels, with lower numbers on top
3. **Text** in front: 40 columns by 30 rows

## The sound

Sound is made in software at 44,100 samples a second. There are four music parts, two voices for sound effects and one
for `SOUND` and `BEEP`.

## The link between the chips

Packets go one way, from main to video, over SPI at 8 MHz. Each has a checksum, so a damaged one is thrown away. The main
chip keeps its own copy of the screen, which lets `HIT`, `SPRITEX`, `SPRITEY` and `POINT` answer without waiting. Two
wires come back: VSYNC, which changes at the start of every frame, and BUSY, which means "wait". The packet format is
described in [`nblink.h`](../firmware/link/nblink.h).

## Where files live

`ROM:` holds the programs built into the firmware. `SD:` is the card, where programs are saved as plain text `.bas` files.
[BASIC on a Pico 2](pico2.md) explains how they work together.

## See also

- [Pins](pins.md) for the wiring
- [BASIC on a Pico 2](pico2.md) for what each processor core does and how memory is used
- [Working on the code](working-on-the-code.md) for where everything is
- [Keyboard](../hardware/keyboard/README.md) for how the key scanning works

Back to [Nate-bit notes](home.md)

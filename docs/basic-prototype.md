# Nate-bit BASIC: desktop prototype and emulator

These are steps 1 and 2 of the plan in [design.md](design.md): the tokenizer,
compiler and virtual machine, running in a terminal and in a window with live
graphics, sound and controllers. They prove the dialect before any hardware exists.

![Screenshot of the hello demo](images/hello-demo.png)

## Building and running

You need a C11 compiler and `make` (Linux or macOS; Windows through WSL or MSYS2).
For the window you also need SDL2: `sudo apt install libsdl2-dev` on Debian or
Ubuntu, `brew install sdl2` on a Mac. Without it, only the terminal version is built.

```sh
make                 # builds build/natebit, and build/natebit-sdl if SDL2 is there
make test            # runs the test battery in tests/
build/natebit-sdl    # the emulator window at the READY prompt
build/natebit-sdl rom-drive/demos/catch.bas
build/natebit        # the same BASIC in a terminal
build/natebit rom-drive/demos/guess.bas
```

### The emulator window

The window shows the 320x240 screen at 3x, with the text layer on top of sprites
and graphics, 40 columns by 30 rows. BASIC runs on its own thread, as it will on
its own chip; the window thread plays the part of the video chip.

- **ESC** stops a running program. **F11** or **Alt+Enter** switches to full screen.
- **F1** to **F4** are the START, SELECT, OPTION and HELP keys.
- **Arrow keys** and **Space** (or **Z**) work as joystick 1, so games work
  without a controller. Game controllers are picked up when plugged in; the first
  one is also joystick 1, the next ones are 2 to 4.
- Sound plays through the computer's speakers.

### Files: the ROM: drive and the SD card

Both builds have the same two drives as the real machine. `ROM:` holds the demos in
`rom-drive/demos`, built in. A folder on your computer stands in for the SD card: the
folder you start in, or the one given with `--sd folder` (on both `natebit` and
`natebit-sdl`). So `SAVE "rocket"` writes `rocket.bas` there as plain text, and
`LOAD`, `RUN "rocket"` and `DIR` read it back, with the same names and messages as on
the Pico 2 (see [pico2.md](pico2.md#the-sd-card)).

```sh
mkdir -p ~/natebit-sd
build/natebit-sdl --sd ~/natebit-sd
```

### Terminal options

- `--screenshot shot.ppm` saves the screen when the program ends (also on `natebit-sdl`).
- `--wav out.wav` records the program's sound and music, letting a tune finish.
- `--trace` logs every command sent to the video and sound chip.

![Catch the stars demo](images/catch-demo.png)

## How it is built

| File | What it does |
| --- | --- |
| `firmware/main/basic/nb.h` | Public interface, including `NbHal`, the hooks a platform provides |
| `nb_lexer.c` | Turns each line into tokens |
| `nb_keywords.c` | Every reserved word; simple statements and functions are one table line each |
| `nb_compile.c` | One-pass compiler from tokens to bytecode, with type checking and friendly errors |
| `nb_vm.c` | The stack machine that runs the bytecode |
| `nb_program.c` | The program as typed, with or without line numbers |
| `nb_repl.c` | The READY prompt: RUN, LIST, NEW, LOAD, SAVE, DIR and direct mode |
| `firmware/video/vchip.c` | A model of the video chip: 320x240 in 256 colours, 64 sprites, 40x30 text layer |
| `firmware/video/vsound.c` | The sound side: synth voices, sound effects and the MML music player |
| `firmware/video/font8x8.h` | The 8x8 font (public domain, from font8x8 by Daniel Hepper) |
| `emulator/sdl_main.c` | The emulator window: screen, keyboard, controllers, sound |
| `emulator/term_main.c` | The terminal front end |

There is no global state, so a later GUI can run more than one program at once.
Game statements turn into a single call on `NbHal`, which is where the SPI link
to the video chip will plug in on hardware.

## What works

- Line numbers are optional. Numbered lines typed at READY are stored in order;
  files can mix both. `GOTO`, `GOSUB`, `RESTORE` and `ON ... GOTO/GOSUB` take line
  numbers or labels (`start:` on its own line).
- `PRINT` (`?`) with `;`, `,`, `TAB()` and `SPC()`, `INPUT`, `LINE INPUT`, `LET`,
  `DIM`, `DATA`/`READ`/`RESTORE`, `CONST`, `SWAP`, `CLEAR`, `END`, `STOP`, `REM` and `'`.
- `IF ... THEN ... ELSE` on one line, and block `IF`/`ELSEIF`/`ELSE`/`END IF`
  (`ELSE IF` works too).
- `FOR ... NEXT` with `STEP`, `WHILE ... WEND`, `DO ... LOOP` with `WHILE`/`UNTIL` at
  either end, `SELECT CASE` with lists, ranges and `IS`, and `EXIT` for each.
- Plain-English loops: `REPEAT 3 TIMES ... END REPEAT`, `REPEAT FOREVER ... END REPEAT`
  and `REPEAT ... UNTIL`.
- `SUB` and `FUNCTION` with parameters, `LOCAL` variables, recursion and
  `RETURN value`; classic `DEF FN`. They can be called before they are defined.
- Numbers are whole 32-bit integers when they can be and single-precision floats
  otherwise; `%` forces whole numbers, `$` holds text. Most type mistakes are
  caught before the program runs.
- Math and text functions: `ABS INT FIX SGN SQR SIN COS TAN ATN LOG EXP RND MIN MAX
  LEFT$ RIGHT$ MID$ LEN STR$ VAL CHR$ ASC INSTR UCASE$ LCASE$ SPACE$ STRING$ LTRIM$
  RTRIM$ TRIM$ HEX$`, plus `TIMER`, `INKEY$`, `PI`, `TRUE` and `FALSE`.
  `RND(1)` is classic; `RND(6)` rolls a die (a whole number from 1 to 6).
- Screen and graphics: `CLS` (`HOME`), `LOCATE`, `COLOR`, `PLOT`, `LINE`, `BOX`, `CIRCLE`,
  `PALETTE`, `POINT()`.
- Sprites, both styles: `SPRITE 1, 100, 50, CAT` or `SHOW CAT AT 100, 50`;
  `MOVE CAT TO x, y` or `MOVE 1, x, y`; `HIDE`, `SPRITEX()`, `SPRITEY()`, `HIT()`.
  The plain-English form numbers sprites for you in the order they are first named.
  Built-in pictures: `CAT DOG STAR HEART BALL`.
- Sound: `PLAY "mml" [, ...]` plays up to 4 parts in the background (melody, bass,
  drums by default), `PLAY SOUND COIN` or `SFX COIN`, `SOUND freq, frames`, `VOLUME 0-15`,
  `STOPMUSIC`, `BEEP`. Built-in sounds: `BOING JUMP COIN ZAP CRASH`.
  MML: notes `C D E F G A B` with `#`/`+`/`-`, lengths and dots, `R` rest, `O` octave,
  `<` `>`, `L` length, `T` tempo, `V` volume, `@0`-`@4` square, triangle, saw, noise, sine.
- Input: `JOY(port)` gives 1 up, 2 down, 4 left, 8 right, 16 fire, added together;
  `BUTTON(port)` is -1 while fire is held; `KEY(code)` is -1 while a key is held
  (letters by their capital, `KEY(32)` space, 13 Enter, 128-131 the arrows up, down,
  left, right). `INKEY$` returns the arrows as `CHR$(128)` to `CHR$(131)`.
  More codes for both: 8 BACK, 9 TAB, 132 END, 133 INS, 134 DEL, 135 START, 136 SELECT,
  137 OPTION, 138 HELP. For `KEY` only: 139 SHIFT, 140 CTRL, 141 ALT, 142 FN, 143 CAPS.
- `LIGHTS n` sets the eight program lights, one bit each: 128 is the leftmost and 1 the
  rightmost, so `LIGHTS 170` lights every other one, `LIGHTS 255` all and `LIGHTS 0`
  none. They stay as they are until the next `LIGHTS`. The emulator shows them under
  the screen.
- `WAIT seconds` and `FRAME` (one 60 Hz frame). ESC/Ctrl-C stops a running program.
- Friendly errors: `Oops! I don't know the word PRIMT on line 4. Did you mean PRINT?`

## Choices made here

- `PRINT` puts a space before positive numbers and after every number, and zones are
  10 columns wide, as on the Commodore 64, so old listings line up.
- `FOR` loops check before the first pass (QBasic style), so `FOR I = 1 TO 0` runs zero times.
- `FOR`/`NEXT` and the other blocks are paired when the program is compiled, so a
  `NEXT` has to follow its `FOR` in the listing. Most old programs are fine with this.
- Classic keywords need spaces around them (`FOR I=1 TO 10`, not `FORI=1TO10`).
  Squashed C64 listings will need the compatibility modes.
- Variables in a `SUB` are shared with the main program unless named in its
  parameters or a `LOCAL` line, like BBC BASIC.

## Not built yet

The full-screen editor (`EDIT`), `RENUM`, `CONT`, file `OPEN`/`PRINT #`, tiles and
scrolling, `TEXT`, `PAINT`, mouse input, the built-in instruments (`PIANO`, `FLUTE`...),
loading sprite sheets and `.MML` files, and the C64 and Apple II modes.

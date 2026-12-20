# Nate-bit BASIC: desktop prototype

This is step 1 of the plan in [design.md](design.md): the tokenizer, compiler and
virtual machine running in a terminal on a laptop. It proves the dialect before
any hardware exists.

![Screenshot of the hello demo](images/hello-demo.png)

## Building and running

You need a C11 compiler and `make` (Linux or macOS; Windows through WSL or MSYS2).

```sh
make                 # builds build/natebit
make test            # runs the test battery in tests/
build/natebit        # the READY prompt
build/natebit rom-drive/demos/guess.bas
build/natebit --screenshot shot.ppm rom-drive/demos/hello.bas
```

`--screenshot` saves the 320x240 screen (bitmap and sprites) as an image when the
program ends. `--trace` logs every command sent to the video and sound chip.
The SDL window with live graphics, sound and controllers is the next step.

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
| `firmware/video/vchip.c` | A model of the video chip: 320x240 in 256 colours, 64 sprites |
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
- Sound commands are parsed and sent to the sound chip hook: `PLAY "mml" [, ...]`
  (up to 4 parts), `PLAY SOUND COIN` or `SFX COIN`, `SOUND freq, frames`, `VOLUME`,
  `STOPMUSIC`, `BEEP`. Built-in sounds: `BOING JUMP COIN ZAP CRASH`. The terminal
  build is silent.
- `JOY()`, `BUTTON()` and `KEY()` exist and read 0 until the SDL build has controllers.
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
scrolling, `TEXT`, `PAINT`, mouse input, the MML music player, and the C64 and
Apple II modes. The SDL emulator comes next.

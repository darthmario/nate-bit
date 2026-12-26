# Working on the code

How to find your way around, test a change and add to BASIC. Read [How it works](how-it-works.md) first for the big
picture.

## Where things are

| Folder | What's in it |
| --- | --- |
| `firmware/main/basic` | The BASIC language. Plain C, with nothing about the hardware in it |
| `firmware/main/drive` | `ROM:` and `SD:` files |
| `firmware/main/keyboard` | Turning key presses into characters |
| `firmware/main/pico` | The parts that touch the main chip's pins |
| `firmware/video` | Screen and sound, shared by the emulator and the video chip |
| `firmware/link` | The packets between the two chips |
| `emulator` | The terminal and window versions |
| `rom-drive/demos` | Programs built in as `ROM:` |
| `tests` | Test programs and what they should print |
| `hardware` | [Case, keyboard, keycaps and parts storage](../hardware/README.md) |

[Desktop prototype](basic-prototype.md) and [BASIC on a Pico 2](pico2.md) describe the individual files.

## Build and test

```sh
make          # the emulator
make test     # every test
make asan     # rebuilds and tests with memory checks
```

GitHub runs the same tests on Linux and macOS for every push. It also builds the firmware for both chips and keeps the
`.uf2` files on the Actions tab.

## Add a test

Put a program in `tests/basic/name.bas` and what it should print in `tests/basic/name.out`. If it uses `INPUT`, put the
typed answers in `tests/basic/name.in`. `make test` finds it by itself.

For old programs from books and magazines, read the [compatibility test rules](../tests/compat/README.md) first. The
license has to allow it.

## Add a demo or a game

Put the `.bas` file in `rom-drive/demos`. The next build includes it in the emulator and the firmware, and it shows up in
`DIR`. Its first lines should say what it is and how to play. Tests in `tests/repl` that print `DIR` will need their
expected output updated.

## Add a BASIC keyword

For a simple statement or function:

1. Add its id to the list in `firmware/main/basic/nb_internal.h` (`ST_` for a statement, `BI_` for a function).
2. Add one line to the table in `firmware/main/basic/nb_keywords.c`: its name, its id, and how many values it takes and
   of what type.
3. Make it do something in `firmware/main/basic/nb_vm.c`.
4. If it needs the screen or sound, add a command in `nb.h` and handle it in `firmware/video/vchip.c` or `vsound.c`.
5. Add a test, and a row in the [BASIC reference](basic-reference.md).

`LIGHTS` is a small example to copy. Statements with their own grammar, such as `SHOW ... AT`, are handled in
`nb_compile.c`.

## House rules

- **Friendly errors.** Say what went wrong and what to try, in words a child could read:
  `Oops! I don't know the word PRIMT on line 4. Did you mean PRINT?`
- **Both keyword styles.** A new game keyword should have a plain-English form where it makes sense.
- **No global state in BASIC**, so a later desktop can run more than one program at once.
- **Keep hardware code apart.** Anything that touches pins goes in a `pico` folder, so the rest can be tested on a
  computer.
- **Say what's untested.** If it hasn't run on real hardware, write that down.
- **Free licenses only.** The project is GPL-3.0, and anything added has to be compatible.

## Keep the notes current

| When you change... | Update |
| --- | --- |
| A pin | [Pins](pins.md) and [BASIC on a Pico 2](pico2.md) |
| A BASIC keyword | [BASIC reference](basic-reference.md) and [Desktop prototype](basic-prototype.md) |
| What's finished or tested | [Roadmap](roadmap.md) |
| A choice about the design | [Decisions](decisions.md) |

Back to [Nate-bit notes](home.md)

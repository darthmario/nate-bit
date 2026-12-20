# Nate-bit

A homebrew home computer in the spirit of the Commodore 64, Atari 800 and Apple II, built from modern parts.
It boots straight into **Nate-bit BASIC**, a modern BASIC with sprites, music and controllers built in, and it is
designed first for a young kid to play games on and, later, to learn to program with.

## Hardware at a glance

- Main RP2350: runs Nate-bit BASIC, the editor and the kernel
- Second RP2350: video (HDMI, 320x240 in 256 colours) and sound (I2S DAC, optional YM2151 clone)
- SD card for programs, full-size keyboard, controller ports and USB

## Repository layout

| Folder | Contents |
| --- | --- |
| `firmware/main` | Nate-bit BASIC interpreter and kernel for the main RP2350 (C, Pico SDK) |
| `firmware/video` | Video and sound firmware for the second RP2350 |
| `emulator` | Desktop build of the same code using SDL, for testing without hardware |
| `rom-drive` | Programs and games that ship on the built-in `ROM:` drive |
| `tests` | `.BAS` test programs with expected output |
| `hardware` | Schematics, PCB and case files |
| `docs` | Design documents |

## Status

The desktop prototype of Nate-bit BASIC runs in a terminal. See
[docs/basic-prototype.md](docs/basic-prototype.md) for what works, and
[docs/design.md](docs/design.md) for the overall design.

```sh
make && make test
build/natebit                              # READY prompt
build/natebit rom-drive/demos/hello.bas    # run a program
```

## License

GPL-3.0. See [LICENSE](LICENSE).

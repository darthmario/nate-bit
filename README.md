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
| `firmware/video` | Video and sound firmware for the second RP2350, shared with the emulator |
| `firmware/link` | The SPI packets the main chip sends to the video chip |
| `emulator` | Desktop build of the same code using SDL, for testing without hardware |
| `rom-drive` | Programs and games that ship on the built-in `ROM:` drive |
| `tests` | `.BAS` test programs with expected output |
| [`hardware`](hardware) | Case, keyboard circuit board, keycaps and parts storage |
| [`docs`](docs/home.md) | Notes and guides. Start at [docs/home.md](docs/home.md) |

## Documentation

Start at **[docs/home.md](docs/home.md)**. To make a game, go straight to [docs/making-games.md](docs/making-games.md).
The notes also open as an [Obsidian](https://obsidian.md) vault: choose **Open folder as vault** and pick this folder.

## Status

Nate-bit BASIC runs on a computer today, in an emulator window with graphics, sound and
controllers, or in a terminal. It also builds for the real chips: one Raspberry Pi Pico 2 with HDMI out, or two
Pico 2s with the second one as the video and sound chip
([docs/pico2.md](docs/pico2.md)). BASIC runs on a real Pico 2 W over USB and
saves to an SD card. The picture, sound and keyboard haven't been tried on hardware yet. See
[docs/basic-prototype.md](docs/basic-prototype.md) for what works, and
[docs/design.md](docs/design.md) for the overall design.

```sh
make && make test
build/natebit-sdl                          # emulator window (needs SDL2)
build/natebit-sdl rom-drive/demos/catch.bas
build/natebit rom-drive/demos/hello.bas    # terminal version
```

## Credits

The built-in sprites (cat, dog, star, heart and ball) were drawn by Casey.

## License

GPL-3.0. See [LICENSE](LICENSE).

# Decisions

What was decided, when and why. Add a row when something is settled. If a decision changes, add a new row and say what it
replaces, so the history stays readable.

## The machine

| Date | Decision | Why |
| --- | --- | --- |
| 2026-12-10 | Use Raspberry Pi RP2350 chips, not a real 6502 or an FPGA | Cheapest, easiest for others to build and hard to break. A 6502 could join a later version |
| 2026-12-10 | Two chips: one for BASIC, one for video and sound | Leaves the main chip's memory for programs, and music never stutters |
| 2026-12-10 | HDMI output | Works with any TV or monitor, so the screen can be replaced |
| 2026-12-10 | Built-in controller ports and USB | Two people can play together, and ordinary gamepads work |
| 2026-12-10 | Our own full-size keyboard | It should be a real computer to type on, in one unit |
| 2026-12-10 | Open source | Other people should be able to build one |
| 2026-12-20 | Room for optional extra memory (PSRAM) on the first main board | Adding it later would need a new board. Builders can leave it off |
| 2026-12-27 | If we support the [custom controller](controller.md), use its 9-pin plug for Intellivision mode and USB for overlays | It can only send through the 9-pin plug, and it already has USB |
| 2026-12-27 | Leave the custom controller for someday | The general computer comes first |
| 2026-12-29 | The main board will have wireless, even though that makes it more complex. [Wi-Fi](wifi.md) has the plans | Loading games, Home Assistant and filtered internet are part of the fun |

## BASIC

| Date | Decision | Why |
| --- | --- | --- |
| 2026-12-20 | Write our own BASIC. This replaces the plan to use MMBasic | Sprites, music and controllers can be part of the language, and we choose the license |
| 2026-12-20 | Call it Nate-bit BASIC | |
| 2026-12-20 | Line numbers are optional | Modern programs read better without them, and old listings still work |
| 2026-12-20 | Classic and plain-English keywords both work | Start with `SHOW CAT AT 100, 50`, move to `SPRITE 1, 100, 50, CAT` later |
| 2026-12-20 | 320 x 240 in 256 colours | |
| 2026-12-20 | Commodore 64 and Apple II modes are a stretch goal | Nice to have, not needed for the first version |
| 2026-12-20 | Start-up screen can be the game menu or READY | A young child wants pictures. A programmer wants the prompt |
| 2026-12-20 | GPL-3.0 license | |
| 2026-12-26 | `LIGHTS n` sets the eight program lights, one bit each | One command for all eight |

[Desktop prototype](basic-prototype.md) lists the smaller choices, such as how `PRINT` spaces numbers.

## Case and keyboard

| Date | Decision | Why |
| --- | --- | --- |
| 2026-12-23 | Style: Intellivision II and early 1980s electronics, with a blue terminal keyboard | Replaces an earlier Atari-style colour scheme |
| 2026-12-23 | Eight red lights beside the power light | Blinking lights are always cool |
| 2026-12-26 | MX-style switches on our own circuit board | No hand-wired prototype first |
| 2026-12-26 | The 68-key layout is final | Keycaps and the board both depend on it |
| 2026-12-26 | `` ` ``, `~`, `\` and the vertical bar are typed with FN | They have no key of their own |

## Screens and menus

| Date | Direction | Notes |
| --- | --- | --- |
| 2026-12-26 | Take ideas from GEOS, early Mac OS and Amiga Workbench 2.0, and use all 256 colours | A direction, not a finished design |

Back to [Nate-bit notes](home.md)

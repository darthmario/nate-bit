# Controller USB messages

A draft of what the [custom controller](controller.md) and a computer say to each other over USB. This is version 1, written
2026-12-27.

> [!IMPORTANT]
> This is a proposal for a someday idea, parked on 2026-12-27. No code uses it yet and nothing has been tested. Change it here first, so both sides stay the same.

## The basics

- The controller is a USB HID device, the same kind as a gamepad. Macs, Windows and Linux need no driver.
- Every message is a HID report. The first byte is the report's ID, and a report is 64 bytes at most.
- Numbers bigger than one byte are sent low byte first. Text is plain ASCII.
- **Before HELLO** the controller is an ordinary gamepad with extra bytes that other computers ignore.
- **After HELLO** it's in Nate-bit mode: it takes overlay commands and releases every wire on its 9-pin plug.

| Report | Direction | What it is |
| --- | --- | --- |
| 1 | Controller to computer | What's being pressed |
| 2 | Computer to controller | A command |
| 3 | Controller to computer | The answer to HELLO |

## Report 1: what's being pressed

13 bytes, sent when anything changes and at least every 100 ms. Ask for a 4 ms polling interval.

| Byte | What | Values |
| --- | --- | --- |
| 0 | Report ID | 1 |
| 1 | Stick left and right | -127 to 127, right is positive |
| 2 | Stick up and down | -127 to 127, down is positive |
| 3, 4 | Buttons, one bit each | See below |
| 5 | Disc direction | 0 none, 1 up, then clockwise to 16 |
| 6, 7 | Touch, across | 0 at the left. 65535 when not touched |
| 8, 9 | Touch, down | 0 at the top. 65535 when not touched |
| 10 | Battery | 0 to 100 percent, 255 if not known |
| 11 | Last command finished | Its number, 0 for none yet |
| 12 | How that command went | 0 fine, 1 unknown command, 2 not found, 3 bad data, 4 card problem |

The button bits, counting from 0 as the lowest bit of byte 3:

| Bits | Button |
| --- | --- |
| 0, 1, 2 | Side buttons A, B, C. In Intellivision mode these are pins 6 and 8, 7 and 8, 6 and 7 |
| 3 to 11 | Keypad 1 to 9 |
| 12 | Clear |
| 13 | 0 |
| 14 | Enter |
| 15 | Always 0 |

Disc numbers match the [Intellivision signal table](controller.md#intellivision-signals). Touch positions are screen pixels
with the controller held upright. If the computer hears nothing for half a second, it treats everything as released.

## Report 2: commands

64 bytes. Unused bytes are 0.

| Byte | What |
| --- | --- |
| 0 | Report ID, 2 |
| 1 | Command number, 1 to 255, then back to 1 |
| 2 | Which command |
| 3 to 63 | Its data |

| Command | Name | Data | What the controller does |
| --- | --- | --- | --- |
| 1 | HELLO | `N`, `B`, then the version, 1 | Switches to Nate-bit mode and sends report 3 |
| 2 | OVERLAY | A name of up to 40 characters, then a 0 | Shows that overlay from its own card |
| 3 | LABEL | Key, background red, green, blue, text red, green, blue, up to 20 characters, then a 0 | Stores a label, but doesn't show it yet |
| 4 | SHOW | None | Shows all the stored labels at once, so the screen doesn't flicker |
| 5 | CLEAR | None | Forgets the labels and shows a plain keypad |
| 6 | BYE | None | Leaves Nate-bit mode |

- **Keys** are numbered 0 to 11: keypad 1 to 9 are 0 to 8, Clear is 9, 0 is 10 and Enter is 11.
- **Colours** are 0 to 255 for each part. The computer turns its own colour numbers into these.
- **Overlay names** have no folder or file ending. Only letters, digits, spaces, `-` and `_` are allowed.

Send one command at a time, and wait until its number appears in byte 11 of report 1. If that takes over half a second, or 3 seconds for
OVERLAY, give up and carry on with the game. The controller keeps sending report 1 while it works on a command.

If USB is unplugged, the controller leaves Nate-bit mode by itself.

## Report 3: the answer to HELLO

25 bytes.

| Byte | What |
| --- | --- |
| 0 | Report ID, 3 |
| 1, 2 | `N`, `B` |
| 3 | The version it speaks |
| 4, 5 | Screen width, 320 |
| 6, 7 | Screen height, 480 |
| 8 | What it can do: bit 0 stored overlays, bit 1 labels |
| 9 to 24 | Its name, filled up with zeros |

The computer recognizes the controller by this answer, not by its USB ID numbers. It sends HELLO only to a device that has reports 2 and 3.

## An example

A game wants key 1 to say JUMP in white on red. In hexadecimal, without the zeros at the end:

```text
02 01 01  4E 42 01                                  HELLO, version 1
02 02 03  00  FF 00 00  FF FF FF  4A 55 4D 50 00    LABEL key 1
02 03 04                                            SHOW
```

## Left out for now

- **Whole pictures.** One 64-byte report every millisecond is at most 64,000 bytes a second, so a full 480x320 picture
  in 16-bit colour would take about 5 seconds. A different kind of USB transfer could be faster.
- **Copying overlay files onto the controller's card**, and the format of those files.
- **Sounds** from the controller's own beeper.

## See also

[Custom controller](controller.md) · [Pins](pins.md) · [Nate-bit notes](home.md)

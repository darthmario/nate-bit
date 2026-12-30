# Pins

Every pin the firmware uses, on both Pico 2 boards. Check here before you connect anything new. GP numbers are the ones
printed on the Pico's pinout, not the physical pin numbers.

> [!NOTE]
> This wiring comes from the firmware and hasn't been tried on real hardware yet. The full tables, with what connects to
> each pin at the other end, are in [BASIC on a Pico 2](pico2.md).

## Main chip

| Pins | Used for | Set in |
| --- | --- | --- |
| GP1, GP2, GP3 | Video link: chip select, clock, data out | `firmware/main/pico/link.c` |
| GP4, GP5 | Video link: VSYNC in, BUSY in | `firmware/main/pico/link.c` |
| GP8, GP9, GP10, GP11 | SD card: data in, chip select, clock, data out | `firmware/main/pico/sdcard.h` |
| GP12 to GP19 | HDMI, only when there is no video chip | `firmware/video/pico/dvi.c` |
| GP20, GP21, GP22, GP26 | Keyboard: clock, data out, latch, data in | `firmware/main/pico/kbdpins.c` |

**Free on a Pico 2:** GP0, GP6, GP7, GP27 and GP28. With a separate video chip, the main chip doesn't use GP12 to GP19
either, but keep them free if the one-board setup should still work.

**Keep for wireless:** GP23, GP24, GP25 and GP29. The Pico 2 W's wireless chip uses them. See [Wi-Fi](wifi.md).

GP27 and GP28 can also read analog voltages.

## Video chip

| Pins | Used for |
| --- | --- |
| GP0, GP1, GP2 | Link from the main chip: data in, chip select, clock |
| GP4, GP5 | Link back to the main chip: VSYNC out, BUSY out |
| GP12 to GP19 | HDMI |
| GP20, GP21, GP22 | I2S sound: data, bit clock, left/right clock |

These are set in `firmware/video/pico/main.c`, with HDMI in `firmware/video/pico/dvi.c`.

**Free on a Pico 2:** GP3, GP6 to GP11, and GP26 to GP28.

## Easy mistakes

- The data wire crosses over: **GP3** on the main chip goes to **GP0** on the video chip.
- Everything here is 3.3 V. The keyboard board must have 3.3 V, never 5 V.
- The keyboard can't share wires with the SD card, because it always drives its data line.

## Not decided

The controller ports have no pins yet. When they get some, add them here. The case leaves room for one DE-9 socket on each
side. [Custom controller](controller.md) has a proposal, not yet
agreed: GP6 and GP7 for the ports, sharing the keyboard's clock and latch, and maybe GP27 and GP28 for USB.

## See also

[How it works](how-it-works.md) · [First power-on](first-power-on.md) · [Keyboard](../hardware/keyboard/README.md) ·
[Nate-bit notes](home.md)

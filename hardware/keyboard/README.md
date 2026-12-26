# Keyboard

A 68-key keyboard board for the Nate-bit computer: MX-style switches, eight program lights, a power light, and four signal wires to the main chip. Every part is through-hole, so it can be soldered by hand.

![The board from above](preview.png)

**Status: designed and checked on the computer, not built yet.** No board, plate or case part has been made. Test the case fit before ordering more than the minimum quantity.

## What to order

| File | What it is | Settings at the board maker |
| --- | --- | --- |
| [`order/nate-bit-keyboard-rev-a.zip`](order/nate-bit-keyboard-rev-a.zip) | The board | 289 x 148 mm, 2 layers, 1.6 mm, 1 oz copper |
| [`order/nate-bit-plate-rev-a.zip`](order/nate-bit-plate-rev-a.zip) | The plate the switches clip into | 287 x 127.6 mm, 1.6 mm FR4, no copper |
| [`order/parts.csv`](order/parts.csv) | Everything to solder on | |

The cable is a 6-wire JST XH lead with a plug on each end, wired straight through (pin 1 to pin 1).

The switches must be the 5-pin kind (also called PCB mount). The stabilizers must be the screw-in PCB-mount kind: three 2u and one 6.25u. The 2.25u ENTER key uses a 2u stabilizer.

## Building it

Everything goes on the printed side of the board. Only the stabilizer screws are on the back.

1. Diodes first, flat against the board. The stripe matches the stripe on the board and the square pad marked K.
2. Resistors, then the four chips. Match the notch. Solder the chips straight to the board, because a socket makes them too tall for the case.
3. Capacitors and the 6-pin connector.
4. Test the matrix through the connector now, by touching two switch pads together with tweezers. It's much harder to fix things after the next steps.
5. Screw in the four stabilizers. They can't go in once the switches are soldered.
6. Clip the switches into the plate, press the whole plate onto the board, and check that every pin came through before soldering.
7. Lights last, on 5 mm spacers so they reach the holes in the bezel. The short leg goes in the square pad.
8. Trim every lead under the board to 2 mm or less. The case leaves about 4 mm there.

`J2` is the same six connections on ordinary 2.54 mm holes, for trying the keyboard on a breadboard. Leave it empty in the finished computer.

## How it works

Three 74HC595 chips drive the 14 columns and the eight lights. One 74HC165 reads the 6 rows. A diode at each key lets any number of keys be held at once, which matters for games.

| J1 pin | Name | Direction | Main chip pin |
| --- | --- | --- | --- |
| 1 | 3V3 | power, 3.3 V only | 3V3 |
| 2 | GND | | GND |
| 3 | SCK | to the keyboard | GP20 |
| 4 | MOSI | to the keyboard | GP21 |
| 5 | LATCH | to the keyboard | GP22 |
| 6 | MISO | from the keyboard | GP26 |

These are the pins the firmware uses (`firmware/main/pico/kbdpins.c`). They are free in both the one-board and two-board wiring in [`docs/pico2.md`](../../docs/pico2.md). They aren't the chip's fixed SPI pins, so the firmware moves the bits itself. Don't share these wires with the SD card, because the keyboard always drives MISO.

One transfer is 24 bits, most significant bit first, with LATCH high. Data changes while SCK is low and is read on the rising edge. 1 MHz is plenty. After the 24 bits, pulse LATCH low and high again.

| Bits | Sent to the keyboard | Read back |
| --- | --- | --- |
| 23-16 | lights, 1 = on, bit 23 is the leftmost | bit 23 = 1 and bit 22 = 0 when a keyboard is connected, then rows 5 to 0, 0 = pressed |
| 15-14 | unused, send 1 | ignore |
| 13-0 | columns 13 to 0, 0 = selected | ignore |

The LATCH pulse stores the rows just before it switches to the new column. So the answer for a column comes back **two transfers later**: send columns 0, 1, 2 and the third transfer returns column 0. The first full scan takes 16 transfers and each later one takes 14, about 0.4 ms at 1 MHz.

[`matrix.csv`](matrix.csv) gives the row and column of every key. The lights show a random pattern until the main chip sends its first transfer.

There is no key for four symbols, so the firmware makes them from FN combinations: `` ` `` is FN+ESC, `~` is FN+SHIFT+ESC, `\` is FN+/ and `|` is FN+SHIFT+/. The key map is in `firmware/main/keyboard/keyboard.c`.

## Changing it

Open `nate-bit-keyboard.kicad_pro` in KiCad 7 or later. The [schematic](schematic.pdf) is also here as a PDF.

The scripts need KiCad 7's Python module. `scripts/design.py` holds the parts, wiring and positions, and reads the case's [key positions](../keycaps/key-positions.json).

| Script | What it does |
| --- | --- |
| `check_board.py` | Checks positions and case clearances, then presses every key and lights every light in a simulation of the chips, using the finished board's own connections |
| `export.py` | Rebuilds `order/`, `matrix.csv` and the PDF |
| `make_schematic.py` | Writes the schematic |
| `make_plate.py` | Writes the plate |
| `make_board.py` | Writes the board **without traces**. It replaces the routed board, so give it another file name to write to |

The traces were routed with [Freerouting](https://github.com/freerouting/freerouting) 2.0.1.

# Case

A 3D-printable case for the whole computer: pale gray shell, red pinstripe, navy keyboard surround and a black
nameplate. It measures 316 x 208 x 57 mm without its feet. The large parts are split in half to fit a 225 x 225 mm bed (Elegoo
Neptune 4 Pro).

![The case from four sides](preview.png)

> **Untested.** Nothing here has been printed. Fit, strength, heat and drops are unproven, and the strength figures
> below are simulations only. Have someone qualified check the design before a child uses it.
>
> **Choking hazard.** Ordinary keycaps pull off, so glue them down. See [the keycap notes](../keycaps/README.md).

## Files

| Path | Contents |
| --- | --- |
| `print/` | Print files, one per plate, with walls and infill set. No part should need supports |
| `nate-bit-case.step` | The whole assembly for any CAD program, including stand-ins for the boards, keys and speaker |
| `source/` | The editable design, written in Partdown, the text format of Claude's 3D Builds |

| Plate | Parts | Material |
| --- | --- | --- |
| 1 | Back panel, and the nameplate with its lettering (three colors) | PETG |
| 2, 3 | The two tray halves | PETG |
| 4 | Both hood halves | PETG |
| 5, 6 | The two keyboard bezel halves | PETG |
| 7 | Dial for the nameplate | PETG |
| 8 | Four feet | TPU |

It uses M3 screws and heat-set inserts. There is no assembly guide yet. Before the big plates, print a small test of a
switch opening, a screw insert and a seam. That test piece has not been designed yet.

## Suggested filament

These are suggestions, not a tested list. One 1 kg spool of each is plenty.

| Part | Filament | Case uses |
| --- | --- | --- |
| Shell, dial and silver lettering | Overture PETG Light Gray | about 520 g |
| Keyboard surround | Overture PETG Starry Blue | about 55 g |
| Nameplate and back panel | Overture PETG Black | about 40 g |
| Pinstripe and small lettering | Overture PETG Red | a small amount |
| Feet | Black TPU 95A | about 10 g |

For the pinstripe, swap filament at 5 mm and back at 7.4 mm while printing the tray, or lay red tape in the groove.
Swapping leaves nothing to peel off.

## Sizes the electronics must match

| Item | Size |
| --- | --- |
| Keyboard board | 289 x 148 mm, 1.6 mm thick |
| Keyboard cable | 6-pin JST XH connector on the keyboard board's back edge, 33 mm left of center |
| Support posts | Eight under the keyboard board, 14 x 5 mm, so keep parts and solder joints clear of them |
| Main board | 236 x 43.5 mm, at the back |
| Lights | 8 red 5 mm program LEDs in a row, and a power LED |
| Controller ports | One DE-9 on each side |

Key, screw and light positions are in [`key-positions.json`](../keycaps/key-positions.json). Neither board is final. The
back panel openings are a guess, but it is a separate part, so only that panel needs reprinting when connectors move.

## Simulated strength

The target was 2 times the strength needed, in PETG.

| Test | Load | Result |
| --- | --- | --- |
| Child leans on the hood | 20 kg | about 2.4 times, an estimated pass |
| Hard slaps on the keys | two at 150 N | about 2.2 times, an estimated pass with little to spare |

A poor print could still break under either load. The simulations leave out heat, drops, repeated loads and the screws.

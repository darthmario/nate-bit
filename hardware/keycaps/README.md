# Keycaps

The keyboard uses 68 MX-size keycaps: 45 blue letter and number keys, 21 teal keys, a blue space bar and a red START.
The layout is final, so the key sizes should not change.

![Keycap layout in the Yuzu editor, legends not shown](preview.png)

The preview shows sizes and colors only. The editor's legend font did not load when it was taken, so most caps look blank.

| File | Contents |
| --- | --- |
| `nate-bit-yuzu-kam.json` | The whole set as a [Yuzu Keycaps](https://yuzukeycaps.com/playground) design in the KAM profile |
| `key-positions.json` | Center and width of every key, plus the case screws and lights, in mm. The case and the keyboard board share these positions |

> **Choking hazard:** loose keycaps are small enough for a young child to choke on. Glue each one down, tug-test it
> before a child uses the keyboard, and keep spares out of reach.

## Import the design

1. Open the [Yuzu Playground](https://yuzukeycaps.com/playground), pick **65%** and click **Start designing**. The import replaces this layout.
2. Click the gear icon, then **Export/Import JSON**, then **Import JSON**, and choose `nate-bit-yuzu-kam.json`.

The import was tested on 2026-12-26: all 68 caps, their sizes and their colors came through. No caps have been ordered
or fitted yet.

## Before you order

- [ ] Check every legend after importing. Only the arrows could be seen in the test.
- [ ] Ask whether the space bar is a standard 6.25u with Cherry-style stabilizer spacing.
- [ ] Compare color samples with the navy filament before choosing shades.

## Symbols without their own key

Four symbols are typed with FN. These combinations are the current proposal. They live in the keyboard firmware, which
is not written yet, and they don't affect the caps.

| Symbol | Keys |
| --- | --- |
| `` ` `` | FN + ESC |
| `~` | FN + SHIFT + ESC |
| `\` | FN + / |
| <code>&#124;</code> | FN + SHIFT + / |

## Colors and style

The hex values come from the 3D case design. The closest Yuzu shades by listed screen color are 315U for blue, 7710U for teal and 1805C for red, with White legends. Check them against samples.

| Group | Cap color | Target hex | Legend color |
| --- | --- | --- | --- |
| Letters, numbers, punctuation, space bar | Blue | #1C6A94 | White, #EEF3F2 |
| Modifiers, arrows, ENTER, SELECT, OPTION, HELP | Teal | #2FA3B3 | White, #EEF3F2 |
| START | Red | #D23A2E | White, #EEF3F2 |

Choose the KAM profile if you like its feel. [KAM caps are the same shape in every row](https://hirosarts.com/kat-profile-keycaps-explained/), so the extra console row needs no special shapes. In a sculpted profile such as Cherry, ask Yuzu which row shape to use for those four keys.

## Key by key

Rows run from the back of the keyboard to the front, and keys run left to right. One “u” is the width of a letter key. Where two symbols share a cap, the shifted one is printed above.

### Console row

| Legend | Size | Color | Caps |
| --- | --- | --- | --- |
| START | 1.5u | Red | 1 |
| SELECT | 1.5u | Teal | 1 |
| OPTION | 1.5u | Teal | 1 |
| HELP | 1.5u | Teal | 1 |

### Number row

| Legend | Size | Color | Caps |
| --- | --- | --- | --- |
| ESC | 1u | Teal | 1 |
| 1 and !, 2 and @, 3 and #, 4 and $, 5 and % | 1u | Blue | 5 |
| 6 and ^, 7 and &, 8 and \*, 9 and (, 0 and ) | 1u | Blue | 5 |
| - and \_, = and + | 1u | Blue | 2 |
| BACK | 2u | Teal | 1 |

### Q row

| Legend | Size | Color | Caps |
| --- | --- | --- | --- |
| TAB | 1.5u | Teal | 1 |
| Q, W, E, R, T, Y, U, I, O, P | 1u | Blue | 10 |
| \[ and {, \] and } | 1u | Blue | 2 |
| BRK | 1.5u | Teal | 1 |

### A row

| Legend | Size | Color | Caps |
| --- | --- | --- | --- |
| CAPS | 1.75u | Teal | 1 |
| A, S, D, F, G, H, J, K, L | 1u | Blue | 9 |
| ; and :, apostrophe and double quote | 1u | Blue | 2 |
| ENTER | 2.25u | Teal | 1 |

### Z row

| Legend | Size | Color | Caps |
| --- | --- | --- | --- |
| SHIFT | 2u | Teal | 1 |
| Z, X, C, V, B, N, M | 1u | Blue | 7 |
| Comma and <, period and >, / and ? | 1u | Blue | 3 |
| SHF | 1u | Teal | 1 |
| Up arrow | 1u | Teal | 1 |
| END | 1u | Teal | 1 |

### Space row

| Legend | Size | Color | Caps |
| --- | --- | --- | --- |
| CTRL | 1.25u | Teal | 1 |
| ALT | 1.25u | Teal | 1 |
| FN | 1.25u | Teal | 1 |
| Blank space bar | 6.25u | Blue | 1 |
| INS | 1u | Teal | 1 |
| DEL | 1u | Teal | 1 |
| Left arrow, down arrow, right arrow | 1u | Teal | 3 |

## Count check

The cart should show 68 caps with a total width of 81u.

| Size | Blue | Teal | Red | Total |
| --- | --- | --- | --- | --- |
| 1u | 45 | 9 | 0 | 54 |
| 1.25u | 0 | 3 | 0 | 3 |
| 1.5u | 0 | 5 | 1 | 6 |
| 1.75u | 0 | 1 | 0 | 1 |
| 2u | 0 | 2 | 0 | 2 |
| 2.25u | 0 | 1 | 0 | 1 |
| 6.25u | 1 | 0 | 0 | 1 |
| All sizes | 46 | 21 | 1 | 68 |

That was about $65 in December 2026, at [Yuzu’s rate of $0.80 per u](https://yuzukeycaps.com/custom-keycaps) for orders of 80u or more. [US shipping adds $20 to $30](https://yuzukeycaps.com/guides/orders/shipping), with duties included.

The four caps that are 2u or wider (BACK, SHIFT, ENTER and the space bar) each need a stabilizer on the keyboard board.
